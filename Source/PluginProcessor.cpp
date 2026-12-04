#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static juce::String formatSigned (float v, int decimals, const juce::String& suffix)
{
    if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals))
        v = 0.0f;
    return (v > 0 ? "+" : "") + juce::String (v, decimals) + suffix;
}

APVTS::ParameterLayout PitchShifterAudioProcessor::createParameterLayout()
{
    using namespace juce;
    APVTS::ParameterLayout layout;

    // Continuous so that host automation curves produce smooth pitch glides
    // (in the same way as FL Studio's channel pitch knob).
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::semitones, 1 }, "Semitones",
        NormalisableRange<float> (-24.0f, 24.0f, 0.0f), 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("st")
            .withStringFromValueFunction ([] (float v, int) { return formatSigned (v, 2, " st"); })
            .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("+-.0123456789").getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::cents, 1 }, "Cents",
        NormalisableRange<float> (-100.0f, 100.0f, 0.0f), 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("ct")
            .withStringFromValueFunction ([] (float v, int) { return formatSigned (v, 1, " ct"); })
            .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("+-.0123456789").getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { ParamIDs::snap, 1 }, "Snap To Semitones", false));

    NormalisableRange<float> glideRange (0.0f, 4000.0f, 0.0f);
    glideRange.setSkewForCentre (300.0f);
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::glide, 1 }, "Glide Time", glideRange, 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) {
                return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (roundToInt (v)) + " ms"; })));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamIDs::mode, 1 }, "Mode",
        StringArray { "Spectral HQ", "Spectral Fast", "Granular" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamIDs::latency, 1 }, "Latency",
        StringArray { "Normal", "Low", "Lowest" }, 0));

    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { ParamIDs::formant, 1 }, "Preserve Formants", false));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::formantShift, 1 }, "Formant Shift",
        NormalisableRange<float> (-12.0f, 12.0f, 0.0f), 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("st")
            .withStringFromValueFunction ([] (float v, int) { return formatSigned (v, 1, " st"); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::mix, 1 }, "Mix",
        NormalisableRange<float> (0.0f, 100.0f, 0.0f), 100.0f,
        AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::output, 1 }, "Output",
        NormalisableRange<float> (-24.0f, 12.0f, 0.0f), 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return formatSigned (v, 1, " dB"); })));

    return layout;
}

PitchShifterAudioProcessor::PitchShifterAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    semitonesParam = apvts.getRawParameterValue (ParamIDs::semitones);
    centsParam     = apvts.getRawParameterValue (ParamIDs::cents);
    snapParam      = apvts.getRawParameterValue (ParamIDs::snap);
    glideParam     = apvts.getRawParameterValue (ParamIDs::glide);
    modeParam      = apvts.getRawParameterValue (ParamIDs::mode);
    latencyParam   = apvts.getRawParameterValue (ParamIDs::latency);
    formantParam   = apvts.getRawParameterValue (ParamIDs::formant);
    formantShParam = apvts.getRawParameterValue (ParamIDs::formantShift);
    mixParam       = apvts.getRawParameterValue (ParamIDs::mix);
    outputParam    = apvts.getRawParameterValue (ParamIDs::output);

    updater->setPluginFormat (wrapperType);
    startTimerHz (10); // key detection runs here, off the audio thread
}

PitchShifterAudioProcessor::~PitchShifterAudioProcessor()
{
    stopTimer();
}

int PitchShifterAudioProcessor::getOriginalKey() const
{
    const int manual = originalKey.load();
    return manual >= 0 ? manual : keyDetector.getResult().key;
}

bool PitchShifterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

float PitchShifterAudioProcessor::getTargetPitch() const
{
    float st = semitonesParam->load();
    if (snapParam->load() >= 0.5f)
        st = std::round (st);
    return st + centsParam->load() * 0.01f;
}

void PitchShifterAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    maxBlock = juce::jmax (1, samplesPerBlock);
    const int numCh = juce::jmax (1, getTotalNumOutputChannels());

    granular.prepare (sampleRate, numCh, 50.0);
    int maxLatency = granular.getLatencySamples();
    for (int level = 0; level < numLatencyLevels; ++level)
    {
        spectralHQ[(size_t) level].prepare (sampleRate, numCh, SpectralShifter::Quality::High, level);
        spectralFast[(size_t) level].prepare (sampleRate, numCh, SpectralShifter::Quality::Fast, level);
        maxLatency = juce::jmax (maxLatency, spectralHQ[(size_t) level].getLatencySamples(),
                                 spectralFast[(size_t) level].getLatencySamples());
    }
    keyDetector.prepare (sampleRate);
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, (juce::uint32) numCh };
    dryDelay.setMaximumDelayInSamples (maxLatency + 1);
    dryDelay.prepare (spec);
    dryBuffer.setSize (numCh, maxBlock);
    pitchCurve.assign ((size_t) maxBlock, 0.0f);
    ratioCurve.assign ((size_t) maxBlock, 1.0f);

    mixSmoothed.reset (sampleRate, 0.03);
    gainSmoothed.reset (sampleRate, 0.03);
    mixSmoothed.setCurrentAndTargetValue (mixParam->load() * 0.01f);
    gainSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    glideCurrent = glideTarget = getTargetPitch();
    glideSamplesLeft = 0;
    glideStep = 0.0;

    configureMode ((Mode) juce::roundToInt (modeParam->load()), juce::roundToInt (latencyParam->load()));
}

void PitchShifterAudioProcessor::configureMode (Mode newMode, int latencyLevel)
{
    activeMode = newMode;
    activeLatencyLevel = juce::jlimit (0, numLatencyLevels - 1, latencyLevel);
    const auto l = (size_t) activeLatencyLevel;

    int latency = 0;
    switch (newMode)
    {
        case Mode::SpectralHQ:   spectralHQ[l].reset();   latency = spectralHQ[l].getLatencySamples();   break;
        case Mode::SpectralFast: spectralFast[l].reset(); latency = spectralFast[l].getLatencySamples(); break;
        case Mode::Granular:     granular.reset();        latency = granular.getLatencySamples();        break;
    }

    dryDelay.reset();
    dryDelay.setDelay ((float) latency);

    currentLatency = latency;
    setLatencySamples (latency);
}

void PitchShifterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numCh = juce::jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    if (numSamples == 0 || numCh == 0)
        return;

    if (numSamples > maxBlock) // be robust against hosts exceeding the announced block size
    {
        for (int start = 0; start < numSamples; start += maxBlock)
        {
            const int n = juce::jmin (maxBlock, numSamples - start);
            juce::AudioBuffer<float> sub (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, n);
            juce::MidiBuffer dummy;
            processBlock (sub, dummy);
        }
        return;
    }

    const auto requestedMode = (Mode) juce::roundToInt (modeParam->load());
    const int requestedLatency = juce::roundToInt (latencyParam->load());
    if (requestedMode != activeMode || requestedLatency != activeLatencyLevel)
        configureMode (requestedMode, requestedLatency);

    // The key detector listens to the original (unshifted) input.
    keyDetector.push (buffer.getArrayOfReadPointers(), numCh, numSamples);

    // ---- Pitch glide --------------------------------------------------------------------
    // Every change of target starts a linear ramp (in semitones) lasting "Glide Time".
    // A minimum of 15 ms keeps stepped automation free of zipper noise.
    const double target = getTargetPitch();
    if (! juce::exactlyEqual (target, glideTarget))
    {
        glideTarget = target;
        const double glideMs = juce::jmax (15.0, (double) glideParam->load());
        glideSamplesLeft = juce::jmax (1, (int) std::round (glideMs * 0.001 * currentSampleRate));
        glideStep = (glideTarget - glideCurrent) / glideSamplesLeft;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        if (glideSamplesLeft > 0)
        {
            glideCurrent += glideStep;
            if (--glideSamplesLeft == 0)
                glideCurrent = glideTarget;
        }
        pitchCurve[(size_t) i] = (float) glideCurrent;
    }
    currentPitch = (float) glideCurrent;

    // ---- Keep a latency-aligned copy of the dry signal -----------------------------------
    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* in = buffer.getReadPointer (ch);
        float* dry = dryBuffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            dryDelay.pushSample (ch, in[i]);
            dry[i] = dryDelay.popSample (ch);
        }
    }

    // ---- Pitch shift ----------------------------------------------------------------------
    float* const* io = buffer.getArrayOfWritePointers();
    const bool preserve = formantParam->load() >= 0.5f;
    const float fShift = formantShParam->load();

    const auto l = (size_t) activeLatencyLevel;
    switch (activeMode)
    {
        case Mode::SpectralHQ:
            spectralHQ[l].setFormants (preserve, fShift);
            spectralHQ[l].process (io, numCh, numSamples, pitchCurve.data());
            break;
        case Mode::SpectralFast:
            spectralFast[l].setFormants (preserve, fShift);
            spectralFast[l].process (io, numCh, numSamples, pitchCurve.data());
            break;
        case Mode::Granular:
            for (int i = 0; i < numSamples; ++i)
                ratioCurve[(size_t) i] = std::exp2 (pitchCurve[(size_t) i] / 12.0f);
            granular.process (io, numCh, numSamples, ratioCurve.data());
            break;
    }

    // ---- Mix and output gain --------------------------------------------------------------
    mixSmoothed.setTargetValue (mixParam->load() * 0.01f);
    gainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    for (int i = 0; i < numSamples; ++i)
    {
        const float wet = mixSmoothed.getNextValue();
        const float gain = gainSmoothed.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
        {
            float* out = buffer.getWritePointer (ch);
            out[i] = gain * (wet * out[i] + (1.0f - wet) * dryBuffer.getSample (ch, i));
        }
    }

    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    float peak = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, numSamples));
    outputPeak = juce::jmax (peak, outputPeak.load() * 0.9f);
    ++blocksProcessed;
}

void PitchShifterAudioProcessor::setTotalPitch (double total, bool resetCents, bool withGesture)
{
    auto set = [this, withGesture] (const char* id, double value)
    {
        if (withGesture)
            setParameterFromUI (id, (float) value);
        else if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
    };

    double cents = resetCents ? 0.0 : (double) centsParam->load();
    double semis = total - cents * 0.01;

    // If the semitone part is out of range, push the remainder into cents.
    const double clamped = juce::jlimit (-24.0, 24.0, semis);
    if (! juce::exactlyEqual (clamped, semis))
    {
        cents = juce::jlimit (-100.0, 100.0, (total - clamped) * 100.0);
        semis = clamped;
        resetCents = true;
    }

    // Snapping would quantise the value we are about to set; keep the fraction in cents instead.
    if (snapParam->load() >= 0.5f)
    {
        const double whole = std::round (semis);
        cents = juce::jlimit (-100.0, 100.0, cents + (semis - whole) * 100.0);
        semis = whole;
        resetCents = true;
    }

    set (ParamIDs::semitones, semis);
    if (resetCents)
        set (ParamIDs::cents, cents);
}

void PitchShifterAudioProcessor::setParameterFromUI (const juce::String& paramID, float plainValue)
{
    if (auto* p = apvts.getParameter (paramID))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
        p->endChangeGesture();
    }
}

void PitchShifterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("sourceFrequency", (double) sourceFrequency.load(), nullptr);
    state.setProperty ("theme", themeIndex.load(), nullptr);
    state.setProperty ("editorWidth", editorWidth.load(), nullptr);
    state.setProperty ("originalKey", originalKey.load(), nullptr);
    {
        juce::StringArray values;
        for (float v : keyDetector.getState())
            values.add (juce::String (v, 5));
        state.setProperty ("keyEvidence", values.joinIntoString (" "), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PitchShifterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            sourceFrequency = (float) (double) state.getProperty ("sourceFrequency", 440.0);
            themeIndex = (int) state.getProperty ("theme", 0);
            editorWidth = (int) state.getProperty ("editorWidth", 640);
            originalKey = juce::jlimit (-1, 23, (int) state.getProperty ("originalKey", -1));

            const auto values = juce::StringArray::fromTokens (state.getProperty ("keyEvidence", "").toString(), " ", "");
            if (values.size() == KeyDetector::stateSize)
            {
                KeyDetector::State evidence {};
                for (int i = 0; i < KeyDetector::stateSize; ++i)
                    evidence[(size_t) i] = values[i].getFloatValue();
                keyDetector.setState (evidence);
            }
            apvts.replaceState (state);
        }
    }
}

juce::AudioProcessorEditor* PitchShifterAudioProcessor::createEditor()
{
    return new PitchShifterAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PitchShifterAudioProcessor();
}
