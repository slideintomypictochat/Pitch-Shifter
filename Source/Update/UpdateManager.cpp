#include "UpdateManager.h"
#include "SemVer.h"

#ifndef PITCHSHIFTER_VERSION_STRING
 #define PITCHSHIFTER_VERSION_STRING "0.0.0-dev"
#endif
#ifndef PITCHSHIFTER_BUILD_CHANNEL
 #define PITCHSHIFTER_BUILD_CHANNEL "dev"
#endif
#ifndef PITCHSHIFTER_UPDATE_REPO
 #define PITCHSHIFTER_UPDATE_REPO "slideintomypictochat/Pitch-Shifter"
#endif

#if JUCE_WINDOWS
 // ElevatedInstall_Windows.cpp: 0 = success, -2 = user declined the admin prompt, other = failure
 int pitchShifterRunElevatedPowerShell (const wchar_t* scriptPath);
#endif

using namespace juce;

namespace
{
    constexpr int64 checkIntervalMs = 24 * 60 * 60 * 1000;

   #if ! JUCE_WINDOWS
    bool isNativeBinary (const File& f)
    {
        FileInputStream in (f);
        if (! in.openedOk()) return false;
        uint8 magic[4] {};
        if (in.read (magic, 4) != 4) return false;

        const uint32 be = ((uint32) magic[0] << 24) | ((uint32) magic[1] << 16) | ((uint32) magic[2] << 8) | magic[3];
        return be == 0x7f454c46                     // ELF
            || be == 0xfeedface || be == 0xfeedfacf // Mach-O
            || be == 0xcefaedfe || be == 0xcffaedfe
            || be == 0xcafebabe;                    // universal (fat) Mach-O
    }
   #endif

    /** Zip extraction (and copying on Linux) loses the executable bit; put it back on binaries. */
    void restoreExecutablePermissions (const File& root)
    {
       #if ! JUCE_WINDOWS
        if (root.existsAsFile())
        {
            if (isNativeBinary (root)) root.setExecutePermission (true);
            return;
        }
        for (const auto& entry : RangedDirectoryIterator (root, true, "*", File::findFiles))
            if (isNativeBinary (entry.getFile()))
                entry.getFile().setExecutePermission (true);
       #else
        ignoreUnused (root);
       #endif
    }

   #if JUCE_WINDOWS
    String quotePowerShell (const String& s)
    {
        return "'" + s.replace ("'", "''") + "'";
    }
   #endif
}

//==============================================================================
UpdateManager::UpdateManager() : Thread ("Pitch Shifter updater")
{
    PropertiesFile::Options options;
    options.applicationName     = "Pitch Shifter";
    options.filenameSuffix      = ".settings";
    options.folderName          = "PitchShifter";
    options.osxLibrarySubFolder = "Application Support";
    // Tests point this at a temporary file so they never touch the user's real settings.
    const auto overrideFile = SystemStats::getEnvironmentVariable ("PITCHSHIFTER_SETTINGS_FILE", {});
    settings = overrideFile.isNotEmpty() ? std::make_unique<PropertiesFile> (File (overrideFile), options)
                                         : std::make_unique<PropertiesFile> (options);
}

UpdateManager::~UpdateManager()
{
    signalThreadShouldExit();
    notify();
    stopThread (15000);
}

String UpdateManager::getCurrentVersion()      { return PITCHSHIFTER_VERSION_STRING; }
String UpdateManager::getBuildChannel()        { return PITCHSHIFTER_BUILD_CHANNEL; }

String UpdateManager::getPlatformAssetName()
{
   #if JUCE_WINDOWS
    return "PitchShifter-Windows.zip";
   #elif JUCE_MAC
    return "PitchShifter-macOS.zip";
   #else
    return "PitchShifter-Linux.zip";
   #endif
}

UpdateManager::State UpdateManager::getState() const
{
    const ScopedLock sl (lock);
    return state;
}

//==============================================================================
bool UpdateManager::isTestChannel() const
{
    const String fallback = getBuildChannel() == "test" ? "test" : "recommended";
    return settings->getValue ("channel", fallback) == "test";
}

void UpdateManager::setTestChannel (bool shouldUseTestBuilds)
{
    settings->setValue ("channel", shouldUseTestBuilds ? "test" : "recommended");
    settings->saveIfNeeded();
    checkNow();
}

bool UpdateManager::isAutoCheckEnabled() const        { return settings->getBoolValue ("autoCheck", true); }

void UpdateManager::setAutoCheckEnabled (bool enabled)
{
    settings->setValue ("autoCheck", enabled);
    settings->saveIfNeeded();
}

void UpdateManager::setPluginFormat (AudioProcessor::WrapperType type)
{
    if (type != AudioProcessor::wrapperType_Undefined)
        format = (int) type;
}

void UpdateManager::setInstallTargetForTesting (const File& item)        { testInstallTarget = item; }
void UpdateManager::setCurrentVersionForTesting (const String& version)  { testCurrentVersion = version; }

//==============================================================================
void UpdateManager::checkNow()
{
    {
        const ScopedLock sl (lock);
        if (state.status == Status::Downloading || state.status == Status::Installing)
            return;
        state.status = Status::Checking;
        state.message = "Checking for updates...";
    }
    wantCheck = true;
    if (! isThreadRunning()) startThread (Thread::Priority::low);
    notify();
}

void UpdateManager::checkIfDue()
{
    if (! isAutoCheckEnabled() || getState().status != Status::Idle)
        return;

    const auto last = settings->getValue ("lastCheck", "0").getLargeIntValue();
    if (Time::currentTimeMillis() - last >= checkIntervalMs)
        checkNow();
}

void UpdateManager::installLatest()
{
    {
        const ScopedLock sl (lock);
        if (latest.version.isEmpty()
            || state.status == Status::Checking || state.status == Status::Downloading
            || state.status == Status::Installing || state.status == Status::Installed)
            return;
        state.status = Status::Downloading;
        state.message = "Starting download...";
        state.progress = 0.0f;
    }
    wantInstall = true;
    if (! isThreadRunning()) startThread (Thread::Priority::low);
    notify();
}

bool UpdateManager::waitUntilIdle (int timeoutMs) const
{
    const auto end = Time::getMillisecondCounter() + (uint32) timeoutMs;
    while (Time::getMillisecondCounter() < end)
    {
        const auto s = getState().status;
        if (! wantCheck && ! wantInstall
            && s != Status::Checking && s != Status::Downloading && s != Status::Installing)
            return true;
        Thread::sleep (20);
    }
    return false;
}

void UpdateManager::setStatus (Status s, const String& message, float progress)
{
    const ScopedLock sl (lock);
    state.status = s;
    state.message = message;
    state.progress = progress;
}

void UpdateManager::fail (const String& message)
{
    setStatus (Status::Failed, message);
}

//==============================================================================
void UpdateManager::run()
{
    while (! threadShouldExit())
    {
        if (! cleanedUp.exchange (true))
            removeLeftoversFromPreviousUpdate();

        if (wantInstall.exchange (false))
            performInstall();
        else if (wantCheck.exchange (false))
            performCheck();
        else
            wait (-1);
    }
}

URL UpdateManager::getReleasesFeed() const
{
    // An override makes it possible to test the updater against a local or staging feed.
    const auto overrideFeed = SystemStats::getEnvironmentVariable ("PITCHSHIFTER_UPDATE_FEED", {});
    if (overrideFeed.isNotEmpty())
        return URL (overrideFeed);

    return URL ("https://api.github.com/repos/" + String (PITCHSHIFTER_UPDATE_REPO) + "/releases?per_page=50");
}

String UpdateManager::readText (const URL& url, int& statusCode)
{
    statusCode = 0;
    if (url.isLocalFile())
    {
        const auto f = url.getLocalFile();
        statusCode = f.existsAsFile() ? 200 : 404;
        return f.loadFileAsString();
    }

    auto stream = url.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                             .withExtraHeaders ("Accept: application/vnd.github+json\r\n"
                                                                "User-Agent: PitchShifter-Updater")
                                             .withConnectionTimeoutMs (15000)
                                             .withNumRedirectsToFollow (5)
                                             .withStatusCode (&statusCode));
    return stream != nullptr ? stream->readEntireStreamAsString() : String();
}

bool UpdateManager::download (const URL& url, const File& destination, int64 expectedSize, bool reportProgress)
{
    destination.deleteFile();

    std::unique_ptr<InputStream> stream;
    int statusCode = 200;
    if (url.isLocalFile())
        stream = url.getLocalFile().createInputStream();
    else
        stream = url.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                            .withExtraHeaders ("Accept: application/octet-stream\r\nUser-Agent: PitchShifter-Updater")
                                            .withConnectionTimeoutMs (20000)
                                            .withNumRedirectsToFollow (8)
                                            .withStatusCode (&statusCode));

    if (stream == nullptr || statusCode >= 400)
        return false;

    FileOutputStream out (destination);
    if (! out.openedOk())
        return false;

    const int64 total = expectedSize > 0 ? expectedSize : stream->getTotalLength();
    HeapBlock<char> buffer (65536);
    int64 done = 0;

    for (;;)
    {
        if (threadShouldExit())
            return false;

        const auto n = stream->read (buffer, 65536);
        if (n < 0) return false;
        if (n == 0) break;

        if (! out.write (buffer, (size_t) n))
            return false;
        done += n;

        if (reportProgress && total > 0)
            setStatus (Status::Downloading, "Downloading " + getState().latestVersion + "...",
                       (float) jlimit (0.0, 1.0, (double) done / (double) total));
    }

    out.flush();
    return done > 0 && (expectedSize <= 0 || done == expectedSize);
}

//==============================================================================
void UpdateManager::performCheck()
{
    setStatus (Status::Checking, "Checking for updates...");

    int code = 0;
    const auto text = readText (getReleasesFeed(), code);
    if (threadShouldExit()) return;

    if (code == 0 && text.isEmpty()) { fail ("Couldn't reach GitHub. Check your internet connection."); return; }
    if (code == 404)                 { fail ("No update feed found. The releases may be private (see the README)."); return; }
    if (code == 403 || code == 429)  { fail ("GitHub's rate limit was reached. Try again in an hour."); return; }
    if (code >= 400)                 { fail ("GitHub returned error " + String (code) + "."); return; }

    const auto json = JSON::parse (text);
    const auto* releases = json.getArray();
    if (releases == nullptr) { fail ("Unexpected reply from GitHub."); return; }

    std::vector<semver::Candidate> candidates;
    for (const auto& r : *releases)
        candidates.push_back ({ r["tag_name"].toString().toStdString(), (bool) r["prerelease"], (bool) r["draft"] });

    const bool testChannel = isTestChannel();
    const int index = semver::chooseLatest (candidates, testChannel);

    settings->setValue ("lastCheck", String (Time::currentTimeMillis()));
    settings->saveIfNeeded();

    const auto current = semver::parse ((testCurrentVersion.isNotEmpty() ? testCurrentVersion : getCurrentVersion()).toStdString());
    const String channelName = testChannel ? "test" : "recommended";

    if (index < 0)
    {
        { const ScopedLock sl (lock); latest = {}; state.latestVersion = {}; state.releaseUrl = {}; }
        setStatus (Status::UpToDate, "No " + channelName + " builds have been published yet.");
        return;
    }

    const auto& r = releases->getReference (index);
    Release rel;
    rel.version = r["tag_name"].toString().trimCharactersAtStart ("vV");
    rel.url = r["html_url"].toString();
    rel.isTestBuild = (bool) r["prerelease"] || semver::parse (rel.version.toStdString()).isPrerelease();

    if (const auto* assets = r["assets"].getArray())
    {
        for (const auto& a : *assets)
        {
            const auto name = a["name"].toString();
            if (name == getPlatformAssetName())
            {
                rel.assetUrl = a["browser_download_url"].toString();
                rel.assetSize = (int64) a["size"];
            }
            else if (name == "SHA256SUMS.txt")
            {
                rel.sumsUrl = a["browser_download_url"].toString();
            }
        }
    }

    const auto latestVersion = semver::parse (rel.version.toStdString());
    const bool offer = semver::shouldOffer (current, latestVersion, testChannel);
    const bool downgrade = offer && current.valid && semver::compare (latestVersion, current) < 0;

    {
        const ScopedLock sl (lock);
        latest = offer ? rel : Release();
        state.latestVersion = rel.version;
        state.releaseUrl = rel.url;
        state.latestIsTestBuild = rel.isTestBuild;
        state.isDowngrade = downgrade;
    }

    if (! offer)
        setStatus (Status::UpToDate, "You have the newest " + channelName + " build.");
    else if (rel.assetUrl.isEmpty())
        setStatus (Status::Available, "Version " + rel.version + " is out, but has no download for this computer yet.");
    else if (downgrade)
        setStatus (Status::Available, "Switch back to the recommended build " + rel.version + ".");
    else
        setStatus (Status::Available, "Version " + rel.version + (rel.isTestBuild ? " (test build)" : "") + " is ready to install.");
}

//==============================================================================
File UpdateManager::findInstalledItem() const
{
    if (testInstallTarget != File())
        return testInstallTarget;

    const auto self = File::getSpecialLocation (File::currentExecutableFile);
    const auto type = (AudioProcessor::WrapperType) format.load();
    String extension = ".vst3";
    if (type == AudioProcessor::wrapperType_AudioUnit) extension = ".component";
    if (type == AudioProcessor::wrapperType_LV2)       extension = ".lv2";
    if (type == AudioProcessor::wrapperType_Standalone)
    {
       #if JUCE_MAC
        extension = ".app";
       #else
        return self;
       #endif
    }

    // The outermost folder with the bundle extension (on Windows the DLL inside a .vst3
    // bundle is itself called *.vst3, so keep walking up).
    File found;
    for (auto f = self; f.getParentDirectory() != f; f = f.getParentDirectory())
        if (f.hasFileExtension (extension))
            found = f;

    return found;
}

String UpdateManager::formatFolderName() const
{
    const auto type = (AudioProcessor::WrapperType) format.load();
    if (type == AudioProcessor::wrapperType_AudioUnit)  return "AU";
    if (type == AudioProcessor::wrapperType_LV2)        return "LV2";
    if (type == AudioProcessor::wrapperType_Standalone) return "Standalone";
    return "VST3";
}

void UpdateManager::removeLeftoversFromPreviousUpdate()
{
    const auto installed = findInstalledItem();
    if (installed == File()) return;

    installed.getSiblingFile (installed.getFileName() + ".old").deleteRecursively();
    installed.getSiblingFile (installed.getFileName() + ".new").deleteRecursively();

    // Windows renames in-use files to *.old inside the bundle; they can go once unloaded.
    if (installed.isDirectory())
        for (const auto& entry : RangedDirectoryIterator (installed, true, "*.old", File::findFiles))
            entry.getFile().deleteFile();
}

//==============================================================================
namespace
{
   #if JUCE_WINDOWS
    /** Windows can't overwrite a DLL that is loaded, but it can rename it. */
    bool replaceFileWindows (const File& source, const File& target)
    {
        target.getParentDirectory().createDirectory();
        if (target.existsAsFile())
        {
            auto old = target.getSiblingFile (target.getFileName() + ".old");
            if (old.exists() && ! old.deleteFile())
                old = target.getSiblingFile (target.getFileName() + "." + String (Time::currentTimeMillis()) + ".old");
            if (! target.moveFileTo (old))
                return false;
        }
        return source.copyFileTo (target);
    }

    bool installInPlaceWindows (const File& source, const File& target)
    {
        // Can we write there at all? (Program Files needs admin rights.)
        const auto probe = (target.isDirectory() ? target : target.getParentDirectory()).getChildFile (".pitchshifter-write-test");
        if (! probe.replaceWithText ("x"))
            return false;
        probe.deleteFile();

        if (source.existsAsFile())
            return replaceFileWindows (source, target);

        for (const auto& entry : RangedDirectoryIterator (source, true, "*", File::findFiles))
            if (! replaceFileWindows (entry.getFile(), target.getChildFile (entry.getFile().getRelativePathFrom (source))))
                return false;
        return true;
    }

    String makeElevatedScript (const File& source, const File& target)
    {
        return "$ErrorActionPreference = 'Stop'\r\n"
               "$src = " + quotePowerShell (source.getFullPathName()) + "\r\n"
               "$dst = " + quotePowerShell (target.getFullPathName()) + "\r\n"
               "function Replace-One($from, $to) {\r\n"
               "  New-Item -ItemType Directory -Force -Path (Split-Path -LiteralPath $to) | Out-Null\r\n"
               "  if (Test-Path -LiteralPath $to) {\r\n"
               "    $old = \"$to.old\"\r\n"
               "    if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Force -ErrorAction SilentlyContinue }\r\n"
               "    if (Test-Path -LiteralPath $old) { $old = \"$to.$([DateTime]::Now.Ticks).old\" }\r\n"
               "    Move-Item -LiteralPath $to -Destination $old -Force\r\n"
               "  }\r\n"
               "  Copy-Item -LiteralPath $from -Destination $to -Force\r\n"
               "}\r\n"
               "try {\r\n"
               "  if (Test-Path -LiteralPath $src -PathType Leaf) { Replace-One $src $dst }\r\n"
               "  else {\r\n"
               "    Get-ChildItem -LiteralPath $src -Recurse -File | ForEach-Object {\r\n"
               "      Replace-One $_.FullName (Join-Path $dst $_.FullName.Substring($src.Length).TrimStart('\\'))\r\n"
               "    }\r\n"
               "  }\r\n"
               "  exit 0\r\n"
               "} catch { exit 1 }\r\n";
    }
   #else
    /** Unix: copy next to the old one, then swap. A running host keeps its mapped copy. */
    bool installUnix (const File& source, const File& target, String& error)
    {
        const auto staging = target.getSiblingFile (target.getFileName() + ".new");
        const auto backup  = target.getSiblingFile (target.getFileName() + ".old");
        staging.deleteRecursively();
        backup.deleteRecursively();

        const bool copied = source.isDirectory() ? source.copyDirectoryTo (staging) : source.copyFileTo (staging);
        if (! copied)
        {
            staging.deleteRecursively();
            error = "No permission to write to " + target.getParentDirectory().getFullPathName()
                  + ". Use \"Show Download\" to install it by hand.";
            return false;
        }
        restoreExecutablePermissions (staging);

        if (target.exists() && ! target.moveFileTo (backup))
        {
            staging.deleteRecursively();
            error = "Couldn't replace " + target.getFullPathName() + ".";
            return false;
        }
        if (! staging.moveFileTo (target))
        {
            backup.moveFileTo (target);
            error = "Couldn't move the new version into place.";
            return false;
        }
        backup.deleteRecursively();
        return true;
    }
   #endif
}

void UpdateManager::performInstall()
{
    Release rel;
    { const ScopedLock sl (lock); rel = latest; }

    if (rel.version.isEmpty())  { fail ("Check for updates first."); return; }
    if (rel.assetUrl.isEmpty()) { fail ("Version " + rel.version + " has no download for this computer yet."); return; }

    const auto installed = findInstalledItem();
    if (installed == File() || ! installed.exists())
    {
        fail ("Couldn't find where the plugin is installed.");
        return;
    }

    const auto work = File::getSpecialLocation (File::tempDirectory).getChildFile ("PitchShifterUpdate").getChildFile (rel.version);
    work.deleteRecursively();
    work.createDirectory();
    const auto zip = work.getChildFile (getPlatformAssetName());

    // ---- download and verify
    setStatus (Status::Downloading, "Downloading " + rel.version + "...", 0.0f);
    if (! download (URL (rel.assetUrl), zip, rel.assetSize, true))
    {
        if (! threadShouldExit())
            fail ("The download failed. Check your connection and try again.");
        return;
    }

    if (rel.sumsUrl.isEmpty())
    {
        fail ("This release has no SHA256SUMS.txt, so the download can't be verified.");
        return;
    }

    int code = 0;
    const auto sums = readText (URL (rel.sumsUrl), code);
    String expected;
    for (const auto& line : StringArray::fromLines (sums))
    {
        const auto hash = line.upToFirstOccurrenceOf (" ", false, false).trim();
        const auto name = line.fromFirstOccurrenceOf (" ", false, false).trim().trimCharactersAtStart ("*");
        if (name == getPlatformAssetName())
            expected = hash.toLowerCase();
    }

    const auto actual = SHA256 (zip).toHexString().toLowerCase();
    if (expected.isEmpty() || expected != actual)
    {
        fail ("The download didn't match its checksum, so it wasn't installed.");
        return;
    }

    // ---- unpack
    setStatus (Status::Installing, "Installing " + rel.version + "...", 1.0f);
    const auto extracted = work.getChildFile ("files");
    {
        ZipFile archive (zip);
        if (archive.getNumEntries() == 0 || archive.uncompressTo (extracted, true).failed())
        {
            fail ("The download couldn't be unpacked.");
            return;
        }
    }
    restoreExecutablePermissions (extracted);

    const auto formatFolder = extracted.getChildFile (formatFolderName());
    auto source = formatFolder.getChildFile (installed.getFileName());
    if (! source.exists())
    {
        const auto children = formatFolder.findChildFiles (File::findFilesAndDirectories, false);
        source = children.isEmpty() ? File() : children.getFirst();
    }
    if (source == File() || ! source.exists())
    {
        fail ("The download doesn't contain a " + formatFolderName() + " version of the plugin.");
        return;
    }

    { const ScopedLock sl (lock); state.downloadedFolder = formatFolder; }

    // ---- replace the installed copy
    String error;
    bool ok = false;

   #if JUCE_WINDOWS
    ok = installInPlaceWindows (source, installed);
    if (! ok)
    {
        // Usually C:\Program Files\Common Files\VST3, which needs admin rights: ask Windows.
        setStatus (Status::Installing, "Waiting for administrator permission...", 1.0f);
        const auto script = work.getChildFile ("install.ps1");
        MemoryOutputStream text;
        text.writeByte ((char) 0xef); text.writeByte ((char) 0xbb); text.writeByte ((char) 0xbf); // UTF-8 BOM
        text << makeElevatedScript (source, installed);
        script.replaceWithData (text.getData(), text.getDataSize());

        const int result = pitchShifterRunElevatedPowerShell (script.getFullPathName().toWideCharPointer());
        ok = result == 0;
        if (result == -2)
            error = "Administrator permission was declined. Use \"Show Download\" to install it by hand.";
        else if (! ok)
            error = "The installer couldn't replace the plugin (code " + String (result) + "). Use \"Show Download\" to install it by hand.";
    }
   #else
    ok = installUnix (source, installed, error);
   #endif

    if (ok)
        setStatus (Status::Installed, "Version " + rel.version + " installed. Restart your DAW to start using it.", 1.0f);
    else
        fail (error);
}
