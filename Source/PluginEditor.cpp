#include "PluginEditor.h"
#include "PitchMath.h"

using namespace juce;

//==============================================================================
void PitchGraph::push (float semitones, float target)
{
    history[(size_t) writeIndex] = semitones;
    writeIndex = (writeIndex + 1) % historySize;
    latestTarget = target;
    repaint();
}

void PitchGraph::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Palette::well);
    g.fillRoundedRectangle (r, 6.0f);

    auto plot = r.reduced (10.0f, 8.0f).withTrimmedLeft (30.0f);
    constexpr float range = 25.0f;
    auto yFor = [&] (float st) { return jmap (jlimit (-range, range, st), range, -range, plot.getY(), plot.getBottom()); };

    g.setFont (Font (FontOptions (11.0f)));
    for (int st : { -24, -12, 0, 12, 24 })
    {
        const float y = yFor ((float) st);
        g.setColour (Palette::panelEdge.withAlpha (st == 0 ? 1.0f : 0.6f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (Palette::textDim);
        g.drawText ((st > 0 ? "+" : "") + String (st), Rectangle<float> (r.getX() + 4, y - 7, 32, 14), Justification::centredLeft);
    }

    Path p;
    for (int i = 0; i < historySize; ++i)
    {
        const float v = history[(size_t) ((writeIndex + i) % historySize)];
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) (historySize - 1);
        if (i == 0) p.startNewSubPath (x, yFor (v));
        else        p.lineTo (x, yFor (v));
    }

    g.setColour (Palette::accent.withAlpha (0.25f));
    g.strokePath (p, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Palette::accent);
    g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));

    // Target marker (where the glide is heading)
    const float ty = yFor (latestTarget);
    g.setColour (Palette::accent2);
    g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre ({ plot.getRight(), ty }));
}

//==============================================================================
PitchShifterAudioProcessorEditor::PitchShifterAudioProcessorEditor (PitchShifterAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);
    auto& apvts = processor.apvts;

    // ---- Big pitch knob
    pitchKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    pitchKnob.setTextBoxStyle (Slider::TextBoxBelow, false, 110, 24);
    pitchKnob.setRotaryParameters (degreesToRadians (225.0f), degreesToRadians (495.0f), true);
    pitchKnob.setMouseDragSensitivity (400);
    pitchKnob.setTooltip ("Pitch in semitones. Automate this in your DAW to create pitch glides.");
    addAndMakeVisible (pitchKnob);
    setupCaption (pitchCaption, "PITCH");
    pitchCaption.setFont (Font (FontOptions (15.0f, Font::bold)));
    pitchAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::semitones, pitchKnob);
    pitchKnob.setDoubleClickReturnValue (true, 0.0);

    // ---- Transpose section
    setupCaption (transposeTitle, "TRANSPOSE");
    transposeTitle.setFont (Font (FontOptions (13.0f, Font::bold)));
    transposeTitle.setJustificationType (Justification::centredLeft);

    for (auto* s : { &semitoneBox, &centBox })
    {
        s->setSliderStyle (Slider::LinearBar);
        s->setTextBoxIsEditable (true);
        s->setMouseDragSensitivity (300);
        addAndMakeVisible (*s);
    }
    semitoneAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::semitones, semitoneBox);
    centAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::cents, centBox);
    semitoneBox.setDoubleClickReturnValue (true, 0.0);
    centBox.setDoubleClickReturnValue (true, 0.0);
    setupCaption (semitoneCaption, "Semitones");
    setupCaption (centCaption, "Cents");

    setupCaption (intervalCaption, "Interval");
    {
        const auto& list = pitchmath::intervals();
        for (size_t i = 0; i < list.size(); ++i)
            intervalBox.addItem (list[i].name, (int) i + 1);
        intervalBox.setTextWhenNothingSelected ("Custom");
        intervalBox.onChange = [this]
        {
            const int idx = intervalBox.getSelectedItemIndex();
            if (idx >= 0)
                setTotalPitch (pitchmath::intervals()[(size_t) idx].semitones, true);
        };
        addAndMakeVisible (intervalBox);
    }

    addAndMakeVisible (snapButton);
    snapAtt = std::make_unique<ButtonAttachment> (apvts, ParamIDs::snap, snapButton);

    setupCaption (freqCaption, "Freq.");
    setupCaption (sourceCaption, "Source (Hz)");
    setupCaption (destCaption, "Destination (Hz)");
    for (auto* e : { &sourceEditor, &destEditor })
    {
        e->setJustification (Justification::centred);
        e->setInputRestrictions (10, "0123456789.");
        e->setFont (Font (FontOptions (17.0f)));
        e->setSelectAllWhenFocused (true);
        addAndMakeVisible (*e);
    }
    sourceEditor.onReturnKey = sourceEditor.onFocusLost = [this] { sourceEdited(); };
    destEditor.onReturnKey   = destEditor.onFocusLost   = [this] { destinationEdited(); };
    sourceEditor.setTooltip ("Reference frequency of your material (e.g. 440 for A4)");
    destEditor.setTooltip ("Type the frequency you want the source to land on");

    // ---- Ratio slider (0.25x .. 4x, log scaled so 1.0 sits in the middle)
    ratioSlider.setSliderStyle (Slider::LinearVertical);
    ratioSlider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    ratioSlider.setNormalisableRange (NormalisableRange<double> (
        0.25, 4.0,
        [] (double, double, double n) { return std::pow (2.0, n * 4.0 - 2.0); },
        [] (double, double, double v) { return (std::log2 (v) + 2.0) / 4.0; }));
    ratioSlider.setValue (1.0, dontSendNotification);
    ratioSlider.setDoubleClickReturnValue (true, 1.0);
    ratioSlider.onDragStart = [this] { ratioDragging = true; };
    ratioSlider.onDragEnd   = [this] { ratioDragging = false; };
    // Only user interaction sends notifications (the timer updates it silently).
    ratioSlider.onValueChange = [this] { setTotalPitch (pitchmath::ratioToSemitones (ratioSlider.getValue()), false); };
    addAndMakeVisible (ratioSlider);
    setupCaption (ratioCaption, "RATIO");
    ratioCaption.setFont (Font (FontOptions (13.0f, Font::bold)));
    setupCaption (ratioValue, "1.0000");
    ratioValue.setFont (Font (FontOptions (18.0f)));
    ratioValue.setColour (Label::textColourId, Palette::accent);

    // ---- Mode
    setupCaption (modeCaption, "Mode");
    modeCaption.setJustificationType (Justification::centredRight);
    modeBox.addItemList (processor.apvts.getParameter (ParamIDs::mode)->getAllValueStrings(), 1);
    modeBox.setTooltip ("Spectral HQ: best quality.  Spectral Fast: lighter CPU.  "
                        "Granular: lowest latency, very smooth fast glides.");
    addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<ComboAttachment> (apvts, ParamIDs::mode, modeBox);
    setupCaption (latencyLabel, "");
    latencyLabel.setColour (Label::textColourId, Palette::textDim);
    latencyLabel.setFont (Font (FontOptions (12.0f)));
    latencyLabel.setJustificationType (Justification::centredRight);

    // ---- Footer
    setupKnob (glideKnob, glideCaption, "GLIDE");
    glideKnob.setTooltip ("Portamento: how long the pitch takes to slide to a new value.");
    glideAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::glide, glideKnob);
    glideKnob.setDoubleClickReturnValue (true, 0.0);

    addAndMakeVisible (formantButton);
    formantButton.setTooltip ("Keeps vocals natural by not shifting the formants (Spectral modes).");
    formantAtt = std::make_unique<ButtonAttachment> (apvts, ParamIDs::formant, formantButton);

    setupKnob (formantShiftKnob, formantShiftCaption, "FORMANT");
    formantShiftAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::formantShift, formantShiftKnob);
    formantShiftKnob.setDoubleClickReturnValue (true, 0.0);

    setupKnob (mixKnob, mixCaption, "MIX");
    mixAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::mix, mixKnob);
    mixKnob.setDoubleClickReturnValue (true, 100.0);

    setupKnob (outputKnob, outputCaption, "OUTPUT");
    outputAtt = std::make_unique<SliderAttachment> (apvts, ParamIDs::output, outputKnob);
    outputKnob.setDoubleClickReturnValue (true, 0.0);

    addAndMakeVisible (graph);
    setupCaption (graphCaption, "PITCH  (last 6 s)");
    graphCaption.setFont (Font (FontOptions (11.0f, Font::bold)));
    graphCaption.setColour (Label::textColourId, Palette::textDim);
    graphCaption.setJustificationType (Justification::centredLeft);

    refreshCalculator (true);
    sendLookAndFeelChange(); // re-create child text boxes with our look-and-feel
    setSize (880, 610);
    startTimerHz (60);
}

PitchShifterAudioProcessorEditor::~PitchShifterAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PitchShifterAudioProcessorEditor::setupKnob (Slider& s, Label& caption, const String& name)
{
    s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
    s.setRotaryParameters (degreesToRadians (225.0f), degreesToRadians (495.0f), true);
    addAndMakeVisible (s);
    setupCaption (caption, name);
    caption.setFont (Font (FontOptions (12.0f, Font::bold)));
    caption.setColour (Label::textColourId, Palette::textDim);
}

void PitchShifterAudioProcessorEditor::setupCaption (Label& l, const String& text)
{
    l.setText (text, dontSendNotification);
    l.setJustificationType (Justification::centred);
    l.setFont (Font (FontOptions (13.0f)));
    l.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (l);
}

void PitchShifterAudioProcessorEditor::setTotalPitch (double total, bool resetCents)
{
    double cents = resetCents ? 0.0 : (double) processor.apvts.getRawParameterValue (ParamIDs::cents)->load();
    double semis = total - cents * 0.01;

    // If the semitone part is out of range, push the remainder into cents.
    const double clamped = jlimit (-24.0, 24.0, semis);
    if (! exactlyEqual (clamped, semis))
    {
        cents = jlimit (-100.0, 100.0, (total - clamped) * 100.0);
        semis = clamped;
        resetCents = true;
    }

    // Snapping would quantise the value we are about to set; keep the fraction in cents instead.
    if (processor.apvts.getRawParameterValue (ParamIDs::snap)->load() >= 0.5f)
    {
        const double whole = std::round (semis);
        cents = jlimit (-100.0, 100.0, cents + (semis - whole) * 100.0);
        semis = whole;
        resetCents = true;
    }

    processor.setParameterFromUI (ParamIDs::semitones, (float) semis);
    if (resetCents)
        processor.setParameterFromUI (ParamIDs::cents, (float) cents);
}

void PitchShifterAudioProcessorEditor::sourceEdited()
{
    const double v = sourceEditor.getText().getDoubleValue();
    if (v > 1.0 && v < 100000.0)
        processor.sourceFrequency = (float) v;
    refreshCalculator (true);
}

void PitchShifterAudioProcessorEditor::destinationEdited()
{
    const double src = processor.sourceFrequency.load();
    const double dst = destEditor.getText().getDoubleValue();
    if (dst > 1.0 && src > 1.0)
        setTotalPitch (jlimit (-25.0, 25.0, pitchmath::ratioToSemitones (dst / src)), false);
    refreshCalculator (true);
}

void PitchShifterAudioProcessorEditor::refreshCalculator (bool force)
{
    const double total = processor.getTargetPitch();
    if (! force && std::abs (total - lastShownTotal) < 1.0e-6)
        return;
    lastShownTotal = total;

    const double ratio = pitchmath::semitonesToRatio (total);
    const double src = processor.sourceFrequency.load();

    if (! sourceEditor.hasKeyboardFocus (true))
        sourceEditor.setText (String (src, exactlyEqual (src, std::round (src)) ? 0 : 2), false);
    if (! destEditor.hasKeyboardFocus (true))
        destEditor.setText (String (src * ratio, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."), false);

    ratioValue.setText (String (ratio, 4), dontSendNotification);
    if (! ratioDragging)
        ratioSlider.setValue (jlimit (0.25, 4.0, ratio), dontSendNotification);

    const int idx = pitchmath::findInterval (total);
    if (idx != intervalBox.getSelectedItemIndex())
    {
        if (idx >= 0) intervalBox.setSelectedItemIndex (idx, dontSendNotification);
        else          intervalBox.setSelectedId (0, dontSendNotification);
    }
}

void PitchShifterAudioProcessorEditor::timerCallback()
{
    graph.push (processor.currentPitch.load(), processor.getTargetPitch());
    refreshCalculator (false);

    const auto mode = roundToInt (processor.apvts.getRawParameterValue (ParamIDs::mode)->load());
    const bool spectral = mode != 2;
    formantButton.setEnabled (spectral);
    formantShiftKnob.setEnabled (spectral && formantButton.getToggleState());

    const double rate = processor.getSampleRate();
    latencyLabel.setText (rate > 0.0 ? "Latency " + String (1000.0 * processor.currentLatency.load() / rate, 1) + " ms (auto-compensated)"
                                     : String ("Latency: waiting for audio"), dontSendNotification);
}

//==============================================================================
void PitchShifterAudioProcessorEditor::paint (Graphics& g)
{
    g.fillAll (Palette::background);

    auto drawPanel = [&] (Rectangle<int> r)
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (Palette::panelEdge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
    };

    // Header
    g.setColour (Palette::text);
    g.setFont (Font (FontOptions (26.0f, Font::bold)));
    g.drawText ("PITCH SHIFTER", 24, 14, 300, 32, Justification::centredLeft);
    g.setColour (Palette::accent);
    g.fillRoundedRectangle (24.0f, 48.0f, 46.0f, 3.0f, 1.5f);
    g.setColour (Palette::textDim);
    g.setFont (Font (FontOptions (13.0f)));
    g.drawText ("pitch shift & automatable glide", 80, 42, 300, 16, Justification::centredLeft);

    drawPanel ({ 20, 72, 250, 300 });   // pitch knob
    drawPanel ({ 285, 72, 400, 300 });  // transpose
    drawPanel ({ 700, 72, 160, 300 });  // ratio
    drawPanel ({ 20, 386, 840, 204 });  // graph + footer

    // Transpose bracket (connects semitones and cents like a tuning group)
    g.setColour (Palette::panelEdge.brighter (0.3f));
    g.drawLine (390.0f, 118.0f, 390.0f, 110.0f);
    g.drawLine (390.0f, 110.0f, 580.0f, 110.0f);
    g.drawLine (580.0f, 110.0f, 580.0f, 118.0f);
}

void PitchShifterAudioProcessorEditor::resized()
{
    // Header
    modeCaption.setBounds (560, 20, 60, 26);
    modeBox.setBounds (624, 18, 236, 30);
    latencyLabel.setBounds (560, 50, 300, 16);

    // Pitch knob panel
    pitchCaption.setBounds (20, 82, 250, 22);
    pitchKnob.setBounds (35, 104, 220, 254);

    // Transpose panel
    transposeTitle.setBounds (300, 82, 120, 20);
    semitoneCaption.setBounds (305, 120, 170, 18);
    centCaption.setBounds (495, 120, 170, 18);
    semitoneBox.setBounds (305, 140, 170, 34);
    centBox.setBounds (495, 140, 170, 34);

    intervalCaption.setBounds (305, 188, 170, 18);
    intervalBox.setBounds (305, 208, 170, 30);
    snapButton.setBounds (495, 208, 170, 30);

    sourceCaption.setBounds (305, 256, 170, 18);
    destCaption.setBounds (495, 256, 170, 18);
    sourceEditor.setBounds (305, 276, 170, 32);
    destEditor.setBounds (495, 276, 170, 32);
    freqCaption.setBounds (305, 316, 360, 40);
    freqCaption.setText ("Enter the pitch of your sound as Source, then type the\n"
                         "Destination frequency - the shift is calculated for you.", dontSendNotification);
    freqCaption.setFont (Font (FontOptions (11.5f)));
    freqCaption.setColour (Label::textColourId, Palette::textDim);

    // Ratio panel
    ratioCaption.setBounds (700, 82, 160, 20);
    ratioSlider.setBounds (750, 108, 60, 220);
    ratioValue.setBounds (700, 334, 160, 26);

    // Graph + footer
    graphCaption.setBounds (34, 392, 200, 16);
    graph.setBounds (34, 410, 812, 96);

    const int ky = 512, kw = 110, kh = 70;
    int x = 40;
    glideCaption.setBounds (x, ky, kw, 14);         glideKnob.setBounds (x, ky + 12, kw, kh);         x += kw + 20;
    formantButton.setBounds (x, ky + 26, 170, 30);                                                    x += 180;
    formantShiftCaption.setBounds (x, ky, kw, 14);  formantShiftKnob.setBounds (x, ky + 12, kw, kh);  x += kw + 50;
    mixCaption.setBounds (x, ky, kw, 14);           mixKnob.setBounds (x, ky + 12, kw, kh);           x += kw + 20;
    outputCaption.setBounds (x, ky, kw, 14);        outputKnob.setBounds (x, ky + 12, kw, kh);
}
