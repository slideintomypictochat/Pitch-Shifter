// Tests for the built-in updater: version ordering, channel selection, and a complete
// check -> download -> verify -> install cycle against a fake release feed on disk.
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_cryptography/juce_cryptography.h>
#include "Update/SemVer.h"
#include "Update/UpdateManager.h"
#include <cstdlib>
#if ! JUCE_WINDOWS
 #include <unistd.h>
#endif

using namespace juce;

static int failures = 0;

static void check (bool ok, const String& what)
{
    std::printf ("%s %s\n", ok ? "[PASS]" : "[FAIL]", what.toRawUTF8());
    if (! ok) ++failures;
}

static void setEnv (const char* name, const String& value)
{
   #if JUCE_WINDOWS
    _putenv_s (name, value.toRawUTF8());
   #else
    setenv (name, value.toRawUTF8(), 1);
   #endif
}

static void testSemVer()
{
    using namespace semver;
    auto lt = [] (const char* a, const char* b) { return compare (parse (a), parse (b)) < 0; };

    check (lt ("1.0.0", "1.0.1") && lt ("1.0.9", "1.1.0") && lt ("1.9.0", "2.0.0"), "semver: numeric ordering");
    check (lt ("1.1.0-test.3", "1.1.0"), "semver: test build is older than its release");
    check (lt ("1.0.0", "1.1.0-test.1"), "semver: test build is newer than the previous release");
    check (lt ("1.1.0-test.3", "1.1.0-test.12"), "semver: test builds compare numerically");
    check (compare (parse ("v1.2.3"), parse ("1.2.3")) == 0, "semver: leading v is ignored");
    check (! parse ("1.2").valid && ! parse ("abc").valid && ! parse ("1.2.3-").valid, "semver: rejects malformed versions");

    const std::vector<Candidate> releases {
        { "v1.0.0", false, false },
        { "v1.1.0-test.3", true, false },
        { "v1.1.0-test.12", true, false },
        { "v0.9.0", false, false },
        { "v2.0.0", false, true },     // draft: never offered
        { "nightly", true, false },    // not a version: ignored
    };
    check (chooseLatest (releases, false) == 0, "channel: recommended picks the newest normal release");
    check (chooseLatest (releases, true) == 2, "channel: test picks the newest build of any kind");
    check (chooseLatest ({}, true) == -1, "channel: no releases");

    check (shouldOffer (parse ("1.0.0"), parse ("1.0.1"), false), "offer: newer release");
    check (! shouldOffer (parse ("1.0.1"), parse ("1.0.1"), false), "offer: not the same version");
    check (! shouldOffer (parse ("1.0.1"), parse ("1.0.0"), true), "offer: never an older version on the test channel");
    check (shouldOffer (parse ("1.1.0-test.3"), parse ("1.0.0"), false), "offer: back to recommended from a test build");
}

struct FakeRelease
{
    File root, installed, zip, sums, feed;

    void writeFeed (const String& checksumOverride = {})
    {
        const auto hash = checksumOverride.isNotEmpty() ? checksumOverride : SHA256 (zip).toHexString();
        sums.replaceWithText (hash + "  " + UpdateManager::getPlatformAssetName() + "\n");

        auto asset = [] (const File& f)
        {
            auto* o = new DynamicObject();
            o->setProperty ("name", f.getFileName());
            o->setProperty ("browser_download_url", URL (f).toString (false));
            o->setProperty ("size", (int64) f.getSize());
            return var (o);
        };
        auto release = [&] (const String& tag, bool pre)
        {
            auto* o = new DynamicObject();
            o->setProperty ("tag_name", tag);
            o->setProperty ("prerelease", pre);
            o->setProperty ("draft", false);
            o->setProperty ("html_url", "https://example.invalid/" + tag);
            o->setProperty ("assets", Array<var> { asset (zip), asset (sums) });
            return var (o);
        };
        feed.replaceWithText (JSON::toString (Array<var> { release ("v1.1.0", false), release ("v1.2.0-test.4", true) }));
    }
};

static FakeRelease makeFakeRelease()
{
    FakeRelease r;
    r.root = File::getSpecialLocation (File::tempDirectory).getChildFile ("PitchShifterUpdaterTest");
    r.root.deleteRecursively();

    // What is "installed" now
    r.installed = r.root.getChildFile ("installed/Pitch Shifter.vst3");
    r.installed.getChildFile ("Contents/bin/Pitch Shifter.so").create();
    r.installed.getChildFile ("Contents/bin/Pitch Shifter.so").replaceWithText ("OLD");
    r.installed.getChildFile ("Contents/Resources/moduleinfo.json").create();
    r.installed.getChildFile ("Contents/Resources/moduleinfo.json").replaceWithText ("old");

    // The new build, zipped the way CI packages it (VST3/<bundle>/...)
    const auto payload = r.root.getChildFile ("payload");
    const auto binary = payload.getChildFile ("VST3/Pitch Shifter.vst3/Contents/bin/Pitch Shifter.so");
    binary.create();
    {
        MemoryBlock data;
        const uint8 elf[] = { 0x7f, 'E', 'L', 'F' };
        data.append (elf, 4);
        data.append ("NEW", 3);
        binary.replaceWithData (data.getData(), data.getSize());
    }
    const auto info = payload.getChildFile ("VST3/Pitch Shifter.vst3/Contents/Resources/moduleinfo.json");
    info.create();
    info.replaceWithText ("new");

    ZipFile::Builder builder;
    for (const auto& f : { binary, info })
        builder.addFile (f, 6, f.getRelativePathFrom (payload).replaceCharacter ('\\', '/'));
    r.zip = r.root.getChildFile ("release/" + UpdateManager::getPlatformAssetName());
    r.zip.getParentDirectory().createDirectory();
    {
        FileOutputStream out (r.zip);
        builder.writeToStream (out, nullptr);
    }
    r.sums = r.root.getChildFile ("release/SHA256SUMS.txt");
    r.feed = r.root.getChildFile ("release/releases.json");
    r.writeFeed();
    return r;
}

static String statusName (UpdateManager::Status s)
{
    switch (s)
    {
        case UpdateManager::Status::Idle:        return "Idle";
        case UpdateManager::Status::Checking:    return "Checking";
        case UpdateManager::Status::UpToDate:    return "UpToDate";
        case UpdateManager::Status::Available:   return "Available";
        case UpdateManager::Status::Downloading: return "Downloading";
        case UpdateManager::Status::Installing:  return "Installing";
        case UpdateManager::Status::Installed:   return "Installed";
        case UpdateManager::Status::Failed:      return "Failed";
    }
    return {};
}

static void testUpdater()
{
    auto release = makeFakeRelease();
    setEnv ("PITCHSHIFTER_SETTINGS_FILE", release.root.getChildFile ("settings.xml").getFullPathName());
    setEnv ("PITCHSHIFTER_UPDATE_FEED", URL (release.feed).toString (false));

    auto describe = [] (const UpdateManager& m)
    {
        const auto s = m.getState();
        return statusName (s.status) + " / " + s.latestVersion + " / " + s.message;
    };

    {
        UpdateManager m;
        m.setInstallTargetForTesting (release.installed);
        m.setCurrentVersionForTesting ("1.0.0");

        m.setTestChannel (false);
        m.waitUntilIdle (10000);
        auto s = m.getState();
        check (s.status == UpdateManager::Status::Available && s.latestVersion == "1.1.0",
               "check (recommended): offers 1.1.0  [" + describe (m) + "]");

        m.setTestChannel (true);
        m.waitUntilIdle (10000);
        s = m.getState();
        check (s.status == UpdateManager::Status::Available && s.latestVersion == "1.2.0-test.4" && s.latestIsTestBuild,
               "check (test): offers 1.2.0-test.4  [" + describe (m) + "]");

        m.installLatest();
        m.waitUntilIdle (20000);
        s = m.getState();
        check (s.status == UpdateManager::Status::Installed, "install: completes  [" + describe (m) + "]");

        const auto binary = release.installed.getChildFile ("Contents/bin/Pitch Shifter.so");
        check (binary.loadFileAsString().endsWith ("NEW"), "install: plugin binary replaced");
        check (release.installed.getChildFile ("Contents/Resources/moduleinfo.json").loadFileAsString() == "new",
               "install: bundle resources replaced");
       #if ! JUCE_WINDOWS
        check (access (binary.getFullPathName().toRawUTF8(), X_OK) == 0, "install: binary is executable");
        check (! release.installed.getSiblingFile ("Pitch Shifter.vst3.old").exists()
               && ! release.installed.getSiblingFile ("Pitch Shifter.vst3.new").exists(), "install: no leftovers");
       #endif
    }

    {
        UpdateManager m;
        m.setInstallTargetForTesting (release.installed);
        m.setCurrentVersionForTesting ("1.2.0-test.4");
        m.setTestChannel (true);
        m.waitUntilIdle (10000);
        check (m.getState().status == UpdateManager::Status::UpToDate, "check: up to date on newest test build  [" + describe (m) + "]");

        m.setTestChannel (false);
        m.waitUntilIdle (10000);
        const auto s = m.getState();
        check (s.status == UpdateManager::Status::Available && s.latestVersion == "1.1.0" && s.isDowngrade,
               "check: switching to recommended offers 1.1.0  [" + describe (m) + "]");
    }

    {
        release.writeFeed (String::repeatedString ("0", 64)); // wrong checksum
        UpdateManager m;
        m.setInstallTargetForTesting (release.installed);
        m.setCurrentVersionForTesting ("1.0.0");
        m.setTestChannel (false);
        m.waitUntilIdle (10000);
        m.installLatest();
        m.waitUntilIdle (20000);
        const auto s = m.getState();
        check (s.status == UpdateManager::Status::Failed && s.message.contains ("checksum"),
               "install: refuses a download with the wrong checksum  [" + describe (m) + "]");
    }

    {
        setEnv ("PITCHSHIFTER_UPDATE_FEED", URL (release.root.getChildFile ("missing.json")).toString (false));
        UpdateManager m;
        m.checkNow();
        m.waitUntilIdle (10000);
        check (m.getState().status == UpdateManager::Status::Failed, "check: reports a missing feed  [" + describe (m) + "]");
    }

    release.root.deleteRecursively();
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    testSemVer();
    testUpdater();
    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL UPDATER TESTS PASSED" : "UPDATER TESTS FAILED",
                 failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
