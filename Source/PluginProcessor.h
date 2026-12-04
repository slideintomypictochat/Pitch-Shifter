#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/GranularShifter.h"
#include "DSP/SpectralShifter.h"
#include "DSP/KeyDetector.h"
#include "KeyMath.h"
#include "Update/UpdateManager.h"

namespace ParamIDs
{
    inline constexpr auto semitones    = "semitones";
    inline constexpr auto cents        = "cents";
    inline constexpr auto snap         = "snap";
    inline constexpr auto glide        = "glide";
    inline constexpr auto mode         = "mode";
    inline constexpr auto latency      = "latency";
    inline constexpr auto formant      = "formant";
    inline constexpr auto formantShift = "formantShift";
    inline constexpr auto mix          = "mix";
    inline constexpr auto output       = "output";
}

class PitchShifterAudioProcessor : public juce::AudioProcessor,
                                   private juce::Timer
{
public:
    enum class Mode { SpectralHQ = 0, SpectralFast, Granular };

    PitchShifterAudioProcessor();
    ~PitchShifterAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.15; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Convenience: set a parameter from the UI as a single undoable host gesture. */
    void setParameterFromUI (const juce::String& paramID, float plainValue);

    /** Sets semitones + cents so the total shift equals totalSemitones (respecting ranges and Snap).
        With withGesture=false the caller is responsible for begin/endChangeGesture (used while dragging). */
    void setTotalPitch (double totalSemitones, bool resetCents, bool withGesture = true);

    /** Total target pitch (semitones + cents/100, snapping applied) from current parameter values. */
    float getTargetPitch() const;

    juce::AudioProcessorValueTreeState apvts;

    // Values the editor reads for display
    std::atomic<float> currentPitch { 0.0f };   // pitch actually being applied (after glide)
    std::atomic<int>   currentLatency { 0 };

    // Reference frequency for the Source/Destination calculator (saved with the session)
    std::atomic<float> sourceFrequency { 440.0f };

    // UI preferences, saved with the session
    std::atomic<int> themeIndex { 0 };      // 0 = automatic (changes with the month)
    std::atomic<int> editorWidth { 640 };

    // Output peak level for the UI meter (linear)
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<juce::uint32> blocksProcessed { 0 };

    // Key detection (listens to the input) and the key the user says the audio is in
    KeyDetector keyDetector;
    std::atomic<int> originalKey { -1 };    // keymath key, -1 = use the detected key
    int getOriginalKey() const;             // the manual key, else the detected one (-1 = unknown)

    // Built-in updater, shared by every instance in this process
    juce::SharedResourcePointer<UpdateManager> updater;

private:
    void configureMode (Mode newMode, int latencyLevel);
    void timerCallback() override { keyDetector.analyse(); }

    std::atomic<float>* semitonesParam = nullptr;
    std::atomic<float>* centsParam     = nullptr;
    std::atomic<float>* snapParam      = nullptr;
    std::atomic<float>* glideParam     = nullptr;
    std::atomic<float>* modeParam      = nullptr;
    std::atomic<float>* latencyParam   = nullptr;
    std::atomic<float>* formantParam   = nullptr;
    std::atomic<float>* formantShParam = nullptr;
    std::atomic<float>* mixParam       = nullptr;
    std::atomic<float>* outputParam    = nullptr;

    // One engine per mode and latency setting, all prepared up front so switching never allocates.
    static constexpr int numLatencyLevels = 3;
    // (Granular is always ~25 ms: shorter splices sound rough.)
    std::array<SpectralShifter, numLatencyLevels> spectralHQ, spectralFast;
    GranularShifter granular;
    Mode activeMode = Mode::SpectralHQ;
    int activeLatencyLevel = 0;

    // Pitch glide: rate-limited ramp in the semitone domain
    double glideCurrent = 0.0, glideTarget = 0.0, glideStep = 0.0;
    int glideSamplesLeft = 0;

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 1 << 16 };
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float> pitchCurve, ratioCurve;
    juce::SmoothedValue<float> mixSmoothed, gainSmoothed;

    double currentSampleRate = 44100.0;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchShifterAudioProcessor)
};
