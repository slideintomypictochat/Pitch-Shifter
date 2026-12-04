#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_cryptography/juce_cryptography.h>
#include <juce_audio_processors/juce_audio_processors.h>

/**
    Checks GitHub Releases for a newer build and installs it over the copy of the plugin
    that is currently loaded.

    - Channels: "Recommended" sees normal releases; "Test" also sees pre-releases
      (tagged vX.Y.Z-test.N by the CI workflow).
    - Downloads the zip for this platform, verifies it against SHA256SUMS.txt from the same
      release, extracts it and replaces the installed bundle. The new version is used after
      the DAW is restarted (or the plugin is rescanned).
    - Network access only ever happens on this class's own thread, and only when the editor
      is open (daily auto-check) or the user asks.

    One instance is shared by all plugin instances in a process (use SharedResourcePointer).
*/
class UpdateManager : private juce::Thread
{
public:
    enum class Status
    {
        Idle,           // not checked yet
        Checking,
        UpToDate,
        Available,
        Downloading,
        Installing,
        Installed,      // restart the DAW to use it
        Failed
    };

    struct State
    {
        Status status = Status::Idle;
        juce::String message;            // detail shown under the status
        juce::String latestVersion;      // version found by the last check
        juce::String releaseUrl;         // web page of that release
        bool latestIsTestBuild = false;
        bool isDowngrade = false;        // switching from a test build back to recommended
        float progress = 0.0f;           // 0..1 while downloading
        juce::File downloadedFolder;     // extracted files, for installing by hand
    };

    UpdateManager();
    ~UpdateManager() override;

    State getState() const;

    // ---- requests (all return immediately; work happens on the updater thread)
    void checkNow();
    void checkIfDue();                   // daily auto-check, when enabled
    void installLatest();

    // ---- settings, stored per user (shared by every session and DAW)
    bool isTestChannel() const;
    void setTestChannel (bool shouldUseTestBuilds);
    bool isAutoCheckEnabled() const;
    void setAutoCheckEnabled (bool);

    /** Which format this process loaded us as; decides which bundle gets replaced. */
    void setPluginFormat (juce::AudioProcessor::WrapperType);

    static juce::String getCurrentVersion();      // e.g. "1.1.0-test.7"
    static juce::String getBuildChannel();        // "recommended", "test" or "dev"
    static juce::String getPlatformAssetName();   // e.g. "PitchShifter-Windows.zip"

    // ---- for the automated tests
    void setInstallTargetForTesting (const juce::File& installedItem);
    void setCurrentVersionForTesting (const juce::String& version);
    bool waitUntilIdle (int timeoutMs) const;

private:
    void run() override;
    void performCheck();
    void performInstall();
    void removeLeftoversFromPreviousUpdate();

    juce::File findInstalledItem() const;
    juce::String formatFolderName() const;
    juce::URL getReleasesFeed() const;

    void setStatus (Status, const juce::String& message, float progress = 0.0f);
    void fail (const juce::String& message);

    bool download (const juce::URL&, const juce::File& destination, juce::int64 expectedSize, bool reportProgress);
    juce::String readText (const juce::URL&, int& statusCode);

    mutable juce::CriticalSection lock;
    State state;

    struct Release
    {
        juce::String version, url, assetUrl, sumsUrl;
        juce::int64 assetSize = 0;
        bool isTestBuild = false;
    };
    Release latest;   // guarded by lock

    std::atomic<bool> wantCheck { false }, wantInstall { false }, busy { false }, cleanedUp { false };
    std::atomic<int> format { (int) juce::AudioProcessor::wrapperType_Undefined };

    std::unique_ptr<juce::PropertiesFile> settings;
    juce::File testInstallTarget;
    juce::String testCurrentVersion;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateManager)
};
