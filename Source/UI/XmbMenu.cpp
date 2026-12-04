#include "XmbMenu.h"
#include "XmbTheme.h"
#include "../PitchMath.h"
#include "../KeyMath.h"
#include <climits>

using namespace juce;

namespace Layout
{
    constexpr float columnX      = 168.0f;  // the fixed "cross" column
    constexpr float categoryY    = 84.0f;
    constexpr float categoryGap  = 76.0f;
    constexpr float selectedY    = 168.0f;  // focused option sits just below the bar
    constexpr float itemGap      = 38.0f;
    constexpr float valueX       = 400.0f;
    constexpr float waveBaseY    = 262.0f;
    constexpr float panelWidth   = 250.0f;  // options side panel
    constexpr float panelRowY    = 172.0f;  // highlighted option sits level with the focused item
    constexpr float panelRowGap  = 30.0f;
    const juce::Rectangle<float> keyboard { 24.0f, 276.0f, 592.0f, 58.0f };
}

static String signedText (double v, int decimals, const String& suffix)
{
    if (std::abs (v) < 0.5 * std::pow (10.0, -decimals))
        v = 0.0;
    return (v > 0 ? "+" : "") + String (v, decimals) + suffix;
}

//==============================================================================
XmbMenu::XmbMenu (PitchShifterAudioProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);

    buildMenu();
    processor.updater->checkIfDue();
    pitchHistory.fill (processor.currentPitch.load());
    startTimerHz (60);
}

XmbMenu::~XmbMenu()
{
    stopTimer();
    textEntry.reset();
}

//==============================================================================
void XmbMenu::setNormalised (RangedAudioParameter* p, double value)
{
    p->beginChangeGesture();
    p->setValueNotifyingHost (jlimit (0.0f, 1.0f, (float) value));
    p->endChangeGesture();
}

XmbMenu::Item XmbMenu::floatItem (const char* id, const String& label, const String& hint, Icon icon,
                                  double stepNorm, double pixelsPerStep)
{
    auto* p = processor.apvts.getParameter (id);
    Item it;
    it.label = label; it.hint = hint; it.icon = icon; it.pixelsPerStep = pixelsPerStep;
    it.value       = [p] { return p->getCurrentValueAsText(); };
    it.nudge       = [this, p, stepNorm] (double steps) { setNormalised (p, p->getValue() + steps * stepNorm); };
    it.beginDrag   = [this, p] { dragStartNorm = p->getValue(); p->beginChangeGesture(); };
    it.drag        = [this, p, stepNorm] (double steps) { p->setValueNotifyingHost (jlimit (0.0f, 1.0f, (float) (dragStartNorm + steps * stepNorm))); };
    it.endDrag     = [p] { p->endChangeGesture(); };
    it.setFromText = [this, p] (const String& t) { setNormalised (p, p->getValueForText (t)); return true; };
    it.reset       = [this, p] { setNormalised (p, p->getDefaultValue()); };
    it.activate    = [this] { startTextEntry(); };
    return it;
}

XmbMenu::Item XmbMenu::boolItem (const char* id, const String& label, const String& hint, Icon icon)
{
    auto* p = processor.apvts.getParameter (id);
    Item it;
    it.label = label; it.hint = hint; it.icon = icon; it.discrete = true;
    it.value    = [p] { return p->getValue() >= 0.5f ? String ("On") : String ("Off"); };
    it.activate = [this, p] { setNormalised (p, p->getValue() >= 0.5f ? 0.0 : 1.0); };
    it.nudge    = [this, p] (double steps) { setNormalised (p, steps > 0 ? 1.0 : 0.0); };
    it.reset    = [this, p] { setNormalised (p, p->getDefaultValue()); };
    return it;
}

XmbMenu::Item XmbMenu::choiceItem (const char* id, const String& label, const String& hint, Icon icon)
{
    auto* p = dynamic_cast<AudioParameterChoice*> (processor.apvts.getParameter (id));
    jassert (p != nullptr);
    Item it;
    it.label = label; it.hint = hint; it.icon = icon; it.discrete = true; it.pixelsPerStep = 30.0;
    auto setIndex = [this, p] (int i) { setNormalised (p, p->convertTo0to1 ((float) jlimit (0, p->choices.size() - 1, i))); };
    it.value    = [p] { return p->getCurrentChoiceName(); };
    it.nudge    = [p, setIndex] (double steps) { setIndex (p->getIndex() + (steps > 0 ? 1 : -1)); };
    it.activate = [this, p, setIndex] { showChoices (p->choices, p->getIndex(), setIndex); };
    it.reset    = [this, p] { setNormalised (p, static_cast<AudioProcessorParameter*> (p)->getDefaultValue()); };
    return it;
}

/** An item whose value is derived from the total pitch (semitones + cents). */
XmbMenu::Item XmbMenu::pitchItem (const String& label, const String& hint, Icon icon,
                                  std::function<String()> value, std::function<bool (const String&)> setFromText)
{
    Item it;
    it.label = label; it.hint = hint; it.icon = icon; it.pixelsPerStep = 16.0;
    it.value       = std::move (value);
    it.setFromText = std::move (setFromText);
    it.activate    = [this] { startTextEntry(); };
    it.nudge       = [this] (double steps) { processor.setTotalPitch (processor.getTargetPitch() + steps, false); };
    it.beginDrag   = [this]
    {
        dragStartValue = processor.getTargetPitch();
        for (auto* id : { ParamIDs::semitones, ParamIDs::cents })
            processor.apvts.getParameter (id)->beginChangeGesture();
    };
    it.drag    = [this] (double steps) { processor.setTotalPitch (jlimit (-25.0, 25.0, dragStartValue + steps), false, false); };
    it.endDrag = [this]
    {
        for (auto* id : { ParamIDs::semitones, ParamIDs::cents })
            processor.apvts.getParameter (id)->endChangeGesture();
    };
    it.reset = [this] { processor.setTotalPitch (0.0, true); };
    return it;
}

XmbMenu::Item XmbMenu::infoItem (const String& label, const String& hint, Icon icon, std::function<String()> value)
{
    Item it;
    it.label = label; it.hint = hint; it.icon = icon;
    it.value = std::move (value);
    return it;
}

void XmbMenu::buildMenu()
{
    auto& apvts = processor.apvts;
    auto spectralOnly = [&apvts] { return apvts.getRawParameterValue (ParamIDs::mode)->load() < 1.5f; };

    // ---- Pitch
    {
        Category c { "Pitch", Icon::Note, {} };
        c.items.push_back (semitoneItem());
        c.items.push_back (floatItem (ParamIDs::cents, "Cents", "Fine tuning, 100 cents = 1 semitone", Icon::Cents, 1.0 / 200.0, 3.0));

        Item interval;
        interval.label = "Interval";
        interval.hint = "Jump to a musical interval";
        interval.icon = Icon::Interval;
        interval.discrete = true;
        interval.pixelsPerStep = 24.0;
        interval.value = [this]
        {
            const int i = pitchmath::findInterval (processor.getTargetPitch());
            return i >= 0 ? String (pitchmath::intervals()[(size_t) i].name) : String ("Custom");
        };
        interval.nudge = [this] (double steps)
        {
            std::vector<int> values;
            for (auto& iv : pitchmath::intervals()) values.push_back (iv.semitones);
            std::sort (values.begin(), values.end());
            const double now = processor.getTargetPitch();
            if (steps > 0)
            {
                for (int v : values) if (v > now + 1.0e-3) { processor.setTotalPitch (v, true); return; }
            }
            else
            {
                for (auto v = values.rbegin(); v != values.rend(); ++v) if (*v < now - 1.0e-3) { processor.setTotalPitch (*v, true); return; }
            }
        };
        interval.activate = [this]
        {
            StringArray names;
            for (auto& iv : pitchmath::intervals()) names.add (iv.name);
            showChoices (names, pitchmath::findInterval (processor.getTargetPitch()),
                         [this] (int i) { processor.setTotalPitch (pitchmath::intervals()[(size_t) i].semitones, true); });
        };
        interval.reset = [this] { processor.setTotalPitch (0.0, true); };
        c.items.push_back (interval);

        c.items.push_back (boolItem (ParamIDs::snap, "Snap to Semitones", "Glides move in whole-note steps", Icon::Snap));
        categories.push_back (std::move (c));
    }

    // ---- Tuning (frequency calculator + ratio)
    {
        Category c { "Tuning", Icon::Fork, {} };

        Item source;
        source.label = "Source";
        source.hint = "The pitch of your sound, e.g. 440 Hz for an A";
        source.icon = Icon::Fork;
        source.pixelsPerStep = 16.0;
        source.value = [this] { return String (processor.sourceFrequency.load(), 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " Hz"; };
        source.setFromText = [this] (const String& t)
        {
            const double v = t.getDoubleValue();
            if (v <= 1.0 || v >= 100000.0) return false;
            processor.sourceFrequency = (float) v;
            return true;
        };
        source.nudge = [this] (double steps) { processor.sourceFrequency = (float) jlimit (1.0, 99999.0, processor.sourceFrequency * pitchmath::semitonesToRatio (steps)); };
        source.beginDrag = [this] { dragStartValue = processor.sourceFrequency.load(); };
        source.drag = [this] (double steps) { processor.sourceFrequency = (float) jlimit (1.0, 99999.0, dragStartValue * pitchmath::semitonesToRatio (steps)); };
        source.endDrag = [] {};
        source.activate = [this] { startTextEntry(); };
        source.reset = [this] { processor.sourceFrequency = 440.0f; };
        c.items.push_back (source);

        c.items.push_back (pitchItem ("Destination", "Type the frequency you want - the shift is worked out", Icon::Target,
            [this]
            {
                const double f = processor.sourceFrequency * pitchmath::semitonesToRatio (processor.getTargetPitch());
                return String (f, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " Hz";
            },
            [this] (const String& t)
            {
                const double dst = t.getDoubleValue(), src = processor.sourceFrequency.load();
                if (dst <= 1.0 || src <= 1.0) return false;
                processor.setTotalPitch (jlimit (-25.0, 25.0, pitchmath::ratioToSemitones (dst / src)), false);
                return true;
            }));

        c.items.push_back (pitchItem ("Ratio", "Playback ratio - 0.5 is an octave down, 2 is an octave up", Icon::Ratio,
            [this] { return String (pitchmath::semitonesToRatio (processor.getTargetPitch()), 4) + "x"; },
            [this] (const String& t)
            {
                const double r = t.getDoubleValue();
                if (r <= 0.0) return false;
                processor.setTotalPitch (jlimit (-25.0, 25.0, pitchmath::ratioToSemitones (r)), false);
                return true;
            }));
        categories.push_back (std::move (c));
    }

    // ---- Glide
    {
        Category c { "Glide", Icon::Glide, {} };
        c.items.push_back (floatItem (ParamIDs::glide, "Glide Time", "How long each pitch change takes to slide into place",
                                      Icon::Clock, 0.01, 3.0));
        c.items.push_back (infoItem ("Pitch Now", "The pitch being applied right now (also traced by the bright wave)", Icon::Wave,
                                     [this] { return signedText (displayPitch(), 2, " st"); }));
        categories.push_back (std::move (c));
    }

    // ---- Voice
    {
        Category c { "Voice", Icon::Mic, {} };
        auto preserve = boolItem (ParamIDs::formant, "Preserve Formants", "Keeps vocals natural - no chipmunks (Spectral modes)", Icon::Mic);
        preserve.enabled = spectralOnly;
        c.items.push_back (preserve);

        auto shift = floatItem (ParamIDs::formantShift, "Formant Shift", "Make the voice sound bigger or smaller", Icon::Arrows, 1.0 / 24.0, 16.0);
        shift.enabled = [&apvts, spectralOnly] { return spectralOnly() && apvts.getRawParameterValue (ParamIDs::formant)->load() >= 0.5f; };
        c.items.push_back (shift);
        categories.push_back (std::move (c));
    }

    // ---- Engine
    {
        Category c { "Engine", Icon::Gear, {} };
        c.items.push_back (choiceItem (ParamIDs::mode, "Mode",
                                       "HQ: best sound.  Fast: less CPU.  Granular: low latency, fast glides", Icon::Gear));
        c.items.push_back (latencyItem());
        categories.push_back (std::move (c));
    }

    // ---- Output
    {
        Category c { "Output", Icon::Speaker, {} };
        c.items.push_back (floatItem (ParamIDs::mix, "Mix", "Blend of shifted (wet) and original (dry) sound", Icon::Mix, 0.01, 3.0));
        c.items.push_back (floatItem (ParamIDs::output, "Output Level", "Volume after the shift", Icon::Level, 1.0 / 72.0, 5.0));
        categories.push_back (std::move (c));
    }

    buildKeyCategory();
    buildUpdateCategory();

    // ---- Theme
    {
        Category c { "Theme", Icon::Palette, {} };
        const auto& themes = XmbTheme::colours();
        for (int i = 0; i <= (int) themes.size(); ++i)
        {
            Item it;
            it.label = i == 0 ? String ("Monthly") : String (themes[(size_t) i - 1].name);
            it.hint = i == 0 ? String ("Changes colour every month") : String ("Background colour");
            it.icon = Icon::Swatch;
            it.swatch = [i] { return XmbTheme::resolve (i); };
            it.checked = [this, i] { return processor.themeIndex.load() == i; };
            it.value = [this, i] { return processor.themeIndex.load() == i ? String ("Selected") : String(); };
            it.activate = [this, i] { processor.themeIndex = i; };
            c.items.push_back (it);
        }
        c.selected = jlimit (0, (int) c.items.size() - 1, processor.themeIndex.load());
        c.scroll = (float) c.selected;
        categories.push_back (std::move (c));
    }
}

//==============================================================================
/** Semitones moves in whole semitones (100 cents) from the mouse, wheel and keys, landing on
    whole numbers; Shift moves 0.1 st. The parameter itself stays continuous for automation. */
XmbMenu::Item XmbMenu::semitoneItem()
{
    auto* p = processor.apvts.getParameter (ParamIDs::semitones);
    auto* ranged = dynamic_cast<RangedAudioParameter*> (p);
    Item it;
    it.label = "Semitones";
    it.hint = "Scroll or drag to move a semitone (100 cents) at a time. Automate it for glides";
    it.icon = Icon::Sharp;
    it.discrete = true;
    it.pixelsPerStep = 18.0;
    it.value = [p] { return p->getCurrentValueAsText(); };
    it.nudge = [this, ranged] (double steps)
    {
        const double now = ranged->convertFrom0to1 (ranged->getValue());
        double next;
        if (std::abs (steps) < 1.0)
            next = now + steps;                                   // fine: Shift + key
        else if (steps > 0)
            next = std::floor (now + 1.0e-3) + std::round (steps); // whole steps, snapping to whole numbers
        else
            next = std::ceil (now - 1.0e-3) + std::round (steps);
        setNormalised (ranged, ranged->convertTo0to1 ((float) jlimit (-24.0, 24.0, next)));
    };
    it.setFromText = [this, ranged] (const String& t) { setNormalised (ranged, ranged->getValueForText (t)); return true; };
    it.reset = [this, ranged] { setNormalised (ranged, ranged->getDefaultValue()); };
    it.activate = [this] { startTextEntry(); };
    return it;
}

XmbMenu::Item XmbMenu::latencyItem()
{
    auto item = choiceItem (ParamIDs::latency, "Latency",
                            "Lower = less delay when playing live, but low notes get blurrier", Icon::Clock);
    auto* p = dynamic_cast<AudioParameterChoice*> (processor.apvts.getParameter (ParamIDs::latency));
    auto& apvts = processor.apvts;
    auto granular = [&apvts] { return apvts.getRawParameterValue (ParamIDs::mode)->load() > 1.5f; };

    item.value = [this, p, granular]
    {
        const double rate = processor.getSampleRate();
        const int samples = processor.currentLatency.load();
        const String ms = rate > 0.0 && samples > 0 ? String (roundToInt (1000.0 * samples / rate)) + " ms" : String();
        return granular() ? ms + "  (fixed)" : p->getCurrentChoiceName() + (ms.isNotEmpty() ? "  " + ms : String());
    };
    item.dynamicHint = [granular]
    {
        return granular() ? String ("Granular always has low latency")
                          : String ("Normal: best bass.  Low: fine above ~100 Hz.  Lowest: vocals and leads");
    };
    item.enabled = [granular] { return ! granular(); };
    return item;
}

//==============================================================================
void XmbMenu::buildKeyCategory()
{
    Category c { "Key", Icon::Keys, {} };
    auto& detector = processor.keyDetector;

    Item detected;
    detected.label = "Detected Key";
    detected.icon = Icon::Search;
    detected.value = [&detector]
    {
        const auto r = detector.getResult();
        if (r.key >= 0) return String (keymath::keyName (r.key));
        return r.seconds > 0.2f ? "Listening... " + String (roundToInt (r.seconds)) + " s" : String ("Play some audio");
    };
    detected.dynamicHint = [&detector]
    {
        const auto r = detector.getResult();
        if (r.key < 0) return String ("Listens to the audio coming in. Takes a few seconds");
        if (r.alternative >= 0)
            return "Or " + String (keymath::keyName (r.alternative)) + " (same notes). Click for options";
        return String ("Click to lock it in, or to listen again");
    };
    detected.activate = [this, &detector]
    {
        const auto r = detector.getResult();
        StringArray names;
        std::vector<std::function<void()>> actions;
        for (int key : { r.key, r.alternative })
            if (key >= 0)
            {
                names.add ("Use " + String (keymath::keyName (key)));
                actions.push_back ([this, key] { processor.originalKey = key; });
            }
        names.add ("Listen Again");
        actions.push_back ([this, &detector] { detector.restart(); processor.originalKey = -1; });
        names.add ("Cancel");
        actions.push_back ([] {});
        openPanel ("Detected Key", names, -1, [actions] (int i)
        {
            if (isPositiveAndBelow (i, (int) actions.size())) actions[(size_t) i]();
        });
    };
    detected.reset = [&detector] { detector.restart(); };
    c.items.push_back (detected);

    Item original;
    original.label = "Original Key";
    original.icon = Icon::Note;
    original.discrete = true;
    original.pixelsPerStep = 30.0;
    original.value = [this]
    {
        const int manual = processor.originalKey.load();
        if (manual >= 0) return String (keymath::keyName (manual));
        const int found = processor.keyDetector.getResult().key;
        return found >= 0 ? "Auto: " + String (keymath::keyName (found)) : String ("Auto");
    };
    original.hint = "The key the audio is in. Auto uses the detected key";
    original.activate = [this]
    {
        StringArray names { "Auto (detect)" };
        std::vector<int> keys { -1 };
        for (int pc = 0; pc < 12; ++pc)
            for (bool minor : { false, true })
            {
                keys.push_back (keymath::makeKey (pc, minor));
                names.add (keymath::keyName (keys.back()));
            }
        const auto pos = std::find (keys.begin(), keys.end(), processor.originalKey.load());
        showChoices (names, (int) (pos - keys.begin()), [this, keys] (int i) { processor.originalKey = keys[(size_t) i]; });
    };
    original.nudge = [this] (double steps)
    {
        const int key = processor.getOriginalKey();
        processor.originalKey = key >= 0 ? keymath::transpose (key, steps > 0 ? 1 : -1) : 0;
    };
    original.reset = [this] { processor.originalKey = -1; };
    c.items.push_back (original);

    Item target;
    target.label = "New Key";
    target.icon = Icon::Target;
    target.discrete = true;
    target.pixelsPerStep = 18.0;
    target.value = [this]
    {
        const double total = processor.getTargetPitch();
        const int whole = roundToInt (total);
        const String shift = signedText (total, std::abs (total - whole) < 0.005 ? 0 : 2, " st");
        const int key = processor.getOriginalKey();
        if (key < 0) return shift;
        return (std::abs (total - whole) < 0.005 ? String() : String (CharPointer_UTF8 ("\xe2\x89\x88 ")))
             + String (keymath::keyName (keymath::transpose (key, whole))) + "  " + shift;
    };
    target.dynamicHint = [this]
    {
        return processor.getOriginalKey() >= 0 ? String ("Click a key below to move the song to it")
                                               : String ("Set the original key (or play audio) to see key names");
    };
    target.nudge = [this] (double steps)
    {
        const double now = processor.getTargetPitch();
        const double next = steps > 0 ? std::floor (now + 1.0e-3) + 1.0 : std::ceil (now - 1.0e-3) - 1.0;
        processor.setTotalPitch (jlimit (-24.0, 24.0, next), true);
    };
    target.activate = [this]
    {
        const int key = processor.getOriginalKey();
        StringArray names;
        for (int st = 12; st >= -12; --st)
            names.add (signedText (st, 0, " st") + (key >= 0 ? "   " + String (keymath::keyName (keymath::transpose (key, st))) : String()));
        showChoices (names, 12 - roundToInt (processor.getTargetPitch()),
                     [this] (int i) { processor.setTotalPitch (12 - i, true); });
    };
    target.reset = [this] { processor.setTotalPitch (0.0, true); };
    c.items.push_back (target);

    categories.push_back (std::move (c));
}

bool XmbMenu::keyboardShown() const
{
    return categories[(size_t) selectedCategory].icon == Icon::Keys;
}

/** 25 keys: an octave either side of the original key's tonic (or of C when it isn't known). */
std::vector<XmbMenu::PianoKey> XmbMenu::keyboardLayout() const
{
    const int key = processor.getOriginalKey();
    const int tonicPc = key >= 0 ? keymath::tonic (key) : 0;
    int lo = -12, hi = 12;
    if (keymath::isBlackKey (tonicPc + lo)) --lo;   // always start and end on a white key
    if (keymath::isBlackKey (tonicPc + hi)) ++hi;

    int whites = 0;
    for (int o = lo; o <= hi; ++o)
        if (! keymath::isBlackKey (tonicPc + o)) ++whites;

    const auto area = Layout::keyboard;
    const float w = area.getWidth() / (float) whites;
    std::vector<PianoKey> keys;
    int whiteIndex = 0;
    for (int o = lo; o <= hi; ++o)
    {
        PianoKey k;
        k.offset = o;
        k.black = keymath::isBlackKey (tonicPc + o);
        if (k.black)
            k.area = { area.getX() + (float) whiteIndex * w - w * 0.3f, area.getY(), w * 0.6f, area.getHeight() * 0.6f };
        else
            k.area = { area.getX() + (float) whiteIndex++ * w, area.getY(), w, area.getHeight() };
        keys.push_back (k);
    }
    return keys;
}

int XmbMenu::keyboardOffsetAt (juce::Point<float> pos) const
{
    if (! keyboardShown() || ! Layout::keyboard.expanded (2.0f).contains (pos))
        return INT_MIN;
    const auto keys = keyboardLayout();
    for (const auto& k : keys)                    // black keys sit on top
        if (k.black && k.area.contains (pos)) return k.offset;
    for (const auto& k : keys)
        if (! k.black && k.area.expanded (0.5f, 2.0f).contains (pos)) return k.offset;
    return INT_MIN;
}

void XmbMenu::paintKeyboard (Graphics& g)
{
    const float alpha = itemsAlpha * (1.0f - panel.slide);
    if (alpha < 0.01f) return;

    const int key = processor.getOriginalKey();
    const int tonicPc = key >= 0 ? keymath::tonic (key) : 0;
    const double total = processor.getTargetPitch();
    const int current = roundToInt (total);
    const bool exact = std::abs (total - current) < 0.005;
    const int newKey = key >= 0 ? keymath::transpose (key, current) : -1;
    const auto keys = keyboardLayout();

    auto label = [&] (const PianoKey& k, Colour colour)
    {
        String text;
        if (newKey >= 0)
        {
            if (keymath::inScale (newKey, tonicPc + k.offset))
                text = keymath::noteName (tonicPc + k.offset, newKey);
        }
        else if (k.offset == 0 || k.offset == current)
        {
            text = signedText (k.offset, 0, "");
        }
        if (text.isEmpty()) return;
        g.setColour (colour.withMultipliedAlpha (alpha));
        g.setFont (FontOptions (k.black ? 9.5f : 11.0f, Font::bold));
        g.drawText (text, k.area.withTrimmedBottom (3.0f).removeFromBottom (14.0f), Justification::centred, false);
    };

    g.setColour (Colours::black.withAlpha (0.18f * alpha));
    g.fillRoundedRectangle (Layout::keyboard.expanded (3.0f).translated (0.0f, 2.0f), 4.0f);

    for (int pass = 0; pass < 2; ++pass)
    {
        for (const auto& k : keys)
        {
            if (k.black != (pass == 1)) continue;
            const int pc = tonicPc + k.offset;
            const bool isTarget = exact && k.offset == current;
            const bool inScale = newKey >= 0 && keymath::inScale (newKey, pc);
            const auto r = k.black ? k.area : k.area.reduced (0.6f, 0.0f);

            Colour fill;
            if (k.black)
                fill = isTarget ? Colours::white.withAlpha (0.95f)
                     : inScale  ? Colour (0xff9aa0a6).withAlpha (0.95f)
                                : Colour (0xff1c1f24).withAlpha (0.9f);
            else
                fill = isTarget ? Colours::white.withAlpha (0.97f)
                     : inScale  ? Colours::white.withAlpha (0.62f)
                                : Colours::white.withAlpha (0.16f);

            if (isTarget)
                DropShadow (Colours::white.withAlpha (0.6f * alpha), 10, {}).drawForRectangle (g, r.toNearestInt());

            g.setColour (fill.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (r, 2.5f);
            g.setColour (Colours::white.withAlpha ((k.black ? 0.25f : 0.45f) * alpha));
            g.drawRoundedRectangle (r, 2.5f, 0.8f);

            label (k, (k.black && ! isTarget && ! inScale) || (! k.black && ! inScale && ! isTarget)
                          ? Colours::white : Colour (0xff20242a));

            // The original key's tonic: a small marker above the key.
            if (k.offset == 0)
            {
                g.setColour (Colours::white.withAlpha (0.9f * alpha));
                const float cx = r.getCentreX(), top = Layout::keyboard.getY() - 4.0f;
                Path tri;
                tri.addTriangle (cx - 4.0f, top - 5.0f, cx + 4.0f, top - 5.0f, cx, top);
                g.fillPath (tri);
            }
        }
    }

}

//==============================================================================
static String shortStatus (const UpdateManager::State& s)
{
    using S = UpdateManager::Status;
    switch (s.status)
    {
        case S::Idle:        return "Check for updates";
        case S::Checking:    return "Checking...";
        case S::UpToDate:    return "Up to date";
        case S::Available:   return s.latestVersion + (s.isDowngrade ? "" : " available");
        case S::Downloading: return "Downloading " + String (roundToInt (s.progress * 100.0f)) + "%";
        case S::Installing:  return "Installing...";
        case S::Installed:   return "Restart your DAW";
        case S::Failed:      return "Failed";
    }
    return {};
}

void XmbMenu::buildUpdateCategory()
{
    auto& updater = *processor.updater;
    Category c { "Update", Icon::Download, {} };

    Item status;
    status.label = "Software Update";
    status.icon = Icon::Download;
    status.value = [&updater] { return shortStatus (updater.getState()); };
    status.dynamicHint = [&updater]
    {
        const auto s = updater.getState();
        return s.message.isNotEmpty() ? s.message : String ("Click to check GitHub for a newer version");
    };
    status.activate = [this] { showUpdateOptions(); };
    c.items.push_back (status);

    Item channel;
    channel.label = "Update Channel";
    channel.hint = "Test builds: newest features, may be unstable";
    channel.icon = Icon::Branch;
    channel.discrete = true;
    channel.pixelsPerStep = 30.0;
    channel.value = [&updater] { return updater.isTestChannel() ? String ("Test") : String ("Recommended"); };
    channel.nudge = [&updater] (double steps) { updater.setTestChannel (steps > 0); };
    channel.activate = [this, &updater]
    {
        showChoices ({ "Recommended", "Test" }, updater.isTestChannel() ? 1 : 0,
                     [&updater] (int i) { updater.setTestChannel (i == 1); });
    };
    channel.reset = [&updater] { updater.setTestChannel (false); };
    c.items.push_back (channel);

    Item autoCheck;
    autoCheck.label = "Check Automatically";
    autoCheck.hint = "Looks for updates once a day when the plugin window opens";
    autoCheck.icon = Icon::Clock;
    autoCheck.discrete = true;
    autoCheck.value = [&updater] { return updater.isAutoCheckEnabled() ? String ("On") : String ("Off"); };
    autoCheck.activate = [&updater] { updater.setAutoCheckEnabled (! updater.isAutoCheckEnabled()); };
    autoCheck.nudge = [&updater] (double steps) { updater.setAutoCheckEnabled (steps > 0); };
    autoCheck.reset = [&updater] { updater.setAutoCheckEnabled (true); };
    c.items.push_back (autoCheck);

    Item checkNow;
    checkNow.label = "Check Now";
    checkNow.hint = "Look for a newer version on GitHub";
    checkNow.icon = Icon::Refresh;
    checkNow.activate = [&updater] { updater.checkNow(); };
    c.items.push_back (checkNow);

    c.items.push_back (infoItem ("Installed Version", "The version you're running now", Icon::Info,
                                 [] { return UpdateManager::getCurrentVersion(); }));

    categories.push_back (std::move (c));
}

void XmbMenu::showUpdateOptions()
{
    auto& updater = *processor.updater;
    const auto s = updater.getState();
    using S = UpdateManager::Status;

    StringArray names;
    std::vector<std::function<void()>> actions;
    auto add = [&] (const String& name, std::function<void()> action) { names.add (name); actions.push_back (std::move (action)); };
    auto openPage = [url = s.releaseUrl] { if (url.isNotEmpty()) URL (url).launchInDefaultBrowser(); };

    switch (s.status)
    {
        case S::Available:
            add ((s.isDowngrade ? "Switch to " : "Install ") + s.latestVersion, [&updater] { updater.installLatest(); });
            add ("View Release Notes", openPage);
            add ("Not Now", [] {});
            break;

        case S::Installed:
            add ("View Release Notes", openPage);
            add ("OK", [] {});
            break;

        case S::Failed:
            add ("Try Again", [&updater] { updater.checkNow(); });
            if (s.downloadedFolder.isDirectory())
                add ("Show Download", [folder = s.downloadedFolder] { folder.revealToUser(); });
            if (s.releaseUrl.isNotEmpty())
                add ("Open Release Page", openPage);
            add ("Cancel", [] {});
            break;

        case S::Checking:
        case S::Downloading:
        case S::Installing:
            return;   // busy

        case S::Idle:
        case S::UpToDate:
            updater.checkNow();
            return;
    }

    openPanel ("Software Update", names, -1, [actions] (int i)
    {
        if (isPositiveAndBelow (i, (int) actions.size()))
            actions[(size_t) i]();
    });
}

//==============================================================================
XmbMenu::Item* XmbMenu::currentItem()
{
    auto& c = currentCategory();
    if (c.items.empty()) return nullptr;
    return &c.items[(size_t) jlimit (0, (int) c.items.size() - 1, c.selected)];
}

void XmbMenu::selectCategory (int index)
{
    index = jlimit (0, (int) categories.size() - 1, index);
    if (index == selectedCategory) return;
    finishTextEntry (true);
    selectedCategory = index;
    itemsAlpha = 0.0f;
}

void XmbMenu::selectItem (int index)
{
    auto& c = currentCategory();
    index = jlimit (0, (int) c.items.size() - 1, index);
    if (index == c.selected) return;
    finishTextEntry (true);
    c.selected = index;
}

void XmbMenu::nudgeCurrent (double steps)
{
    if (auto* it = currentItem())
        if (it->nudge && isEnabled (*it))
            it->nudge (steps);
}

void XmbMenu::activateCurrent()
{
    if (auto* it = currentItem())
        if (it->activate && isEnabled (*it))
            it->activate();
}

void XmbMenu::resetCurrent()
{
    if (auto* it = currentItem())
        if (it->reset && isEnabled (*it))
            it->reset();
}

void XmbMenu::showChoices (const StringArray& names, int current, std::function<void (int)> onChosen)
{
    auto* it = currentItem();
    openPanel (it != nullptr ? it->label : String(), names, current, std::move (onChosen));
}

void XmbMenu::showContextMenu()
{
    auto* it = currentItem();
    if (it == nullptr || ! isEnabled (*it)) return;

    StringArray names;
    std::vector<std::function<void()>> actions;
    auto safe = SafePointer<XmbMenu> (this);

    if (it->setFromText)                   { names.add ("Type a Value");     actions.push_back ([safe] { if (safe) safe->startTextEntry(); }); }
    if (it->activate && ! it->setFromText) { names.add (it->checked ? "Select" : "Choose");
                                             actions.push_back ([safe] { if (safe) safe->activateCurrent(); }); }
    if (it->reset)                         { names.add ("Reset to Default"); actions.push_back ([safe] { if (safe) safe->resetCurrent(); }); }
    if (names.isEmpty()) return;

    openPanel (it->label, names, -1, [actions] (int i) { actions[(size_t) i](); });
}

//==============================================================================
void XmbMenu::openPanel (const String& title, const StringArray& names, int current, std::function<void (int)> onChosen)
{
    if (names.isEmpty()) return;
    finishTextEntry (true);

    const bool wasVisible = panelActive();
    panel.open = true;
    panel.title = title;
    panel.names = names;
    panel.current = current;
    panel.highlighted = jlimit (0, names.size() - 1, current);
    panel.onChosen = std::move (onChosen);
    if (! wasVisible)
        panel.scroll = (float) panel.highlighted;
    panelWheelAccumulator = 0.0;
    grabKeyboardFocus();
}

void XmbMenu::closePanel (bool confirm)
{
    if (! panel.open) return;
    panel.open = false; // keeps sliding out while the contents stay visible

    if (confirm && panel.onChosen)
    {
        // Call after closing, the callback may open another panel or a text entry.
        auto chosen = std::move (panel.onChosen);
        chosen (panel.highlighted);
    }
    panel.onChosen = nullptr;
}

void XmbMenu::movePanelHighlight (int delta)
{
    panel.highlighted = jlimit (0, panel.names.size() - 1, panel.highlighted + delta);
}

float XmbMenu::panelRowY (int index) const
{
    return Layout::panelRowY + ((float) index - panel.scroll) * Layout::panelRowGap;
}

int XmbMenu::panelRowAt (juce::Point<float> pos) const
{
    if (pos.x < logicalWidth - Layout::panelWidth)
        return -1;
    for (int i = 0; i < panel.names.size(); ++i)
        if (std::abs (pos.y - panelRowY (i)) < Layout::panelRowGap * 0.5f)
            return i;
    return -1;
}

void XmbMenu::paintPanel (Graphics& g)
{
    const float slide = panel.slide;
    const float ease = 1.0f - (1.0f - slide) * (1.0f - slide);

    // Dim the menu behind.
    g.setColour (Colours::black.withAlpha (0.28f * slide));
    g.fillRect (0.0f, 0.0f, logicalWidth, logicalHeight);

    const float x = logicalWidth - Layout::panelWidth * ease;
    const Rectangle<float> area (x, 0.0f, Layout::panelWidth, logicalHeight);

    ColourGradient grad (Colours::black.withAlpha (0.66f), x, 0.0f, Colours::black.withAlpha (0.82f), x + Layout::panelWidth, 0.0f, false);
    g.setGradientFill (grad);
    g.fillRect (area);

    // Soft lit edge, like light catching a sheet of glass.
    ColourGradient edge (Colours::white.withAlpha (0.0f), x, 0.0f, Colours::white.withAlpha (0.0f), x, logicalHeight, false);
    edge.addColour (0.5, Colours::white.withAlpha (0.55f));
    g.setGradientFill (edge);
    g.fillRect (x, 0.0f, 1.2f, logicalHeight);
    ColourGradient glow (Colours::white.withAlpha (0.08f), x, 0.0f, Colours::transparentWhite, x + 30.0f, 0.0f, false);
    g.setGradientFill (glow);
    g.fillRect (x, 0.0f, 30.0f, logicalHeight);

    Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (area.toNearestInt());

    const float textX = x + 34.0f;
    drawShadowText (g, panel.title, { textX, 34.0f, Layout::panelWidth - 50.0f, 18.0f }, 13.0f, false,
                    Justification::centredLeft, 0.6f * slide);
    g.setColour (Colours::white.withAlpha (0.18f * slide));
    g.fillRect (textX, 56.0f, Layout::panelWidth - 60.0f, 1.0f);

    for (int i = 0; i < panel.names.size(); ++i)
    {
        const float y = panelRowY (i);
        if (y < 64.0f || y > logicalHeight - 26.0f)
            continue;

        const float distance = std::abs ((float) i - panel.scroll);
        const float focus = 1.0f - jmin (1.0f, distance);
        const bool highlighted = i == panel.highlighted;

        // Fade rows towards the top and bottom of the panel.
        const float edgeFade = jlimit (0.0f, 1.0f, jmin (y - 64.0f, logicalHeight - 26.0f - y) / 30.0f);
        const float alpha = (0.5f + 0.5f * focus) * slide * edgeFade;

        if (highlighted)
        {
            const Rectangle<float> bar (x + 6.0f, y - 14.0f, Layout::panelWidth - 12.0f, 28.0f);
            ColourGradient hl (Colours::white.withAlpha (0.0f), bar.getX(), 0.0f, Colours::white.withAlpha (0.0f), bar.getRight(), 0.0f, false);
            hl.addColour (0.15, Colours::white.withAlpha (0.16f * slide));
            hl.addColour (0.75, Colours::white.withAlpha (0.08f * slide));
            g.setGradientFill (hl);
            g.fillRect (bar);
            g.setColour (Colours::white.withAlpha (0.35f * slide));
            g.fillRect (bar.getX(), bar.getY(), bar.getWidth() * 0.8f, 0.8f);
            g.fillRect (bar.getX(), bar.getBottom() - 0.8f, bar.getWidth() * 0.8f, 0.8f);
        }

        if (i == panel.current)
        {
            g.setColour (Colours::white.withAlpha (alpha));
            g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre ({ x + 20.0f, y }));
        }

        drawShadowText (g, panel.names[i], { textX, y - 12.0f, Layout::panelWidth - 44.0f, 24.0f },
                        15.0f + 2.0f * focus, highlighted, Justification::centredLeft, alpha);
    }
}

//==============================================================================
void XmbMenu::startTextEntry()
{
    auto* it = currentItem();
    if (it == nullptr || ! it->setFromText || ! isEnabled (*it))
        return;

    textEntry = std::make_unique<TextEditor>();
    auto& ed = *textEntry;
    ed.setColour (TextEditor::backgroundColourId, Colours::black.withAlpha (0.45f));
    ed.setColour (TextEditor::textColourId, Colours::white);
    ed.setColour (TextEditor::outlineColourId, Colours::white.withAlpha (0.6f));
    ed.setColour (TextEditor::focusedOutlineColourId, Colours::white);
    ed.setColour (TextEditor::highlightColourId, Colours::white.withAlpha (0.3f));
    ed.setColour (CaretComponent::caretColourId, Colours::white);
    ed.setFont (Font (FontOptions (17.0f * scale)));
    ed.setIndents (roundToInt (6 * scale), roundToInt (3 * scale));
    ed.setText (it->value().retainCharacters ("+-.0123456789"), false);
    ed.selectAll();
    ed.onReturnKey = [this] { finishTextEntry (true); };
    ed.onEscapeKey = [this] { finishTextEntry (false); };
    ed.onFocusLost = [this] { finishTextEntry (true); };
    addAndMakeVisible (ed);
    ed.setBounds ((valueArea (currentCategory().selected).withWidth (150.0f).expanded (0.0f, 2.0f) * scale).toNearestInt());
    ed.grabKeyboardFocus();
}

void XmbMenu::finishTextEntry (bool commit)
{
    if (textEntry == nullptr) return;

    // Detach first: callbacks fire from inside the editor, so delete it asynchronously.
    auto* ed = textEntry.release();
    ed->onFocusLost = nullptr;
    ed->onReturnKey = nullptr;
    ed->onEscapeKey = nullptr;

    if (commit)
        if (auto* it = currentItem())
            if (it->setFromText)
                it->setFromText (ed->getText());

    ed->setVisible (false);
    MessageManager::callAsync ([ed] { delete ed; });
    grabKeyboardFocus();
}

//==============================================================================
float XmbMenu::categoryX (int index) const
{
    return Layout::columnX + ((float) index - categoryScroll) * Layout::categoryGap;
}

float XmbMenu::itemY (int index) const
{
    const auto& c = categories[(size_t) selectedCategory];
    const float rel = (float) index - c.scroll;
    const float aboveY = Layout::categoryY - 58.0f;

    if (rel >= 0.0f)
        return Layout::selectedY + rel * Layout::itemGap + jmin (rel, 1.0f) * 10.0f;
    if (rel > -1.0f) // sliding up over the bar
        return jmap (-rel, Layout::selectedY, aboveY);
    return aboveY + (rel + 1.0f) * 34.0f;
}

Rectangle<float> XmbMenu::categoryHitArea (int index) const
{
    return Rectangle<float> (60.0f, 70.0f).withCentre ({ categoryX (index), Layout::categoryY + 8.0f });
}

Rectangle<float> XmbMenu::itemRowArea (int index) const
{
    const float left = Layout::columnX - 26.0f;
    return { left, itemY (index) - 17.0f, logicalWidth - left - 12.0f, 34.0f };
}

Rectangle<float> XmbMenu::valueArea (int index) const
{
    return { Layout::valueX, itemY (index) - 13.0f, logicalWidth - Layout::valueX - 16.0f, 26.0f };
}

//==============================================================================
void XmbMenu::drawShadowText (Graphics& g, const String& text, Rectangle<float> r, float size, bool bold,
                              Justification just, float alpha)
{
    g.setFont (Font (FontOptions (size, bold ? Font::bold : Font::plain)));
    g.setColour (Colours::black.withAlpha (0.3f * alpha));
    g.drawText (text, r.translated (0.0f, size * 0.07f + 0.5f), just, false);
    g.setColour (Colours::white.withAlpha (alpha));
    g.drawText (text, r, just, false);
}

void XmbMenu::paintBackground (Graphics& g)
{
    const auto base = XmbTheme::resolve (processor.themeIndex.load());
    const float w = logicalWidth, h = logicalHeight;

    ColourGradient grad (base.brighter (0.3f), 0.0f, 0.0f, base.darker (0.55f), w * 0.6f, h * 1.2f, false);
    grad.addColour (0.45, base);
    g.setGradientFill (grad);
    g.fillRect (0.0f, 0.0f, w, h);

    ColourGradient sheen (Colours::white.withAlpha (0.12f), w * 0.35f, h * 0.15f, Colours::transparentWhite, w * 0.35f, h * 0.7f, true);
    g.setGradientFill (sheen);
    g.fillRect (0.0f, 0.0f, w, h);

    // The waves lift and dip a little with the pitch.
    const float t = waveTime;
    const float lift = -displayPitch() * 0.8f;
    const float base1 = Layout::waveBaseY + lift;

    auto ribbon = [&] (std::function<float (float)> top, std::function<float (float)> thickness, float fillAlpha, float edgeAlpha)
    {
        Path fill, edge1, edge2;
        for (float x = -10.0f; x <= w + 10.0f; x += 8.0f)
        {
            const float y = top (x);
            if (x < -9.0f) { fill.startNewSubPath (x, y); edge1.startNewSubPath (x, y); }
            else           { fill.lineTo (x, y); edge1.lineTo (x, y); }
        }
        for (float x = w + 10.0f; x >= -10.0f; x -= 8.0f)
        {
            const float y = top (x) + thickness (x);
            fill.lineTo (x, y);
            if (x > w + 9.0f) edge2.startNewSubPath (x, y); else edge2.lineTo (x, y);
        }
        fill.closeSubPath();

        g.setColour (Colours::white.withAlpha (fillAlpha));
        g.fillPath (fill);
        g.setColour (Colours::white.withAlpha (edgeAlpha));
        g.strokePath (edge1, PathStrokeType (1.0f));
        g.strokePath (edge2, PathStrokeType (1.0f));
    };

    ribbon ([&] (float x) { return base1 - 22.0f + 16.0f * std::sin (x * 0.009f + t); },
            [&] (float x) { return 28.0f + 12.0f * std::sin (x * 0.006f - t * 0.7f); }, 0.07f, 0.16f);
    ribbon ([&] (float x) { return base1 + 8.0f + 20.0f * std::sin (x * 0.007f - t * 0.8f + 1.0f); },
            [&] (float x) { return 44.0f + 16.0f * std::sin (x * 0.011f + t * 0.5f); }, 0.05f, 0.1f);

    // Bright line: the recent pitch history (oldest on the left, now on the right).
    Path line;
    for (int i = 0; i < historySize; ++i)
    {
        const float x = w * (float) i / (float) (historySize - 1);
        const float pitch = pitchHistory[(size_t) ((historyPos + i) % historySize)];
        const float y = Layout::waveBaseY - pitch * 2.2f + 6.0f * std::sin (x * 0.012f + t * 1.3f);
        if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    g.setColour (Colours::white.withAlpha (0.12f));
    g.strokePath (line, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colours::white.withAlpha (0.75f));
    g.strokePath (line, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));

    const auto end = line.getCurrentPosition();
    g.setColour (Colours::white.withAlpha (0.25f));
    g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (end));
    g.setColour (Colours::white);
    g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (end));
}

void XmbMenu::paintStatus (Graphics& g)
{
    const auto now = Time::getCurrentTime();
    const String clock = String (now.getMonth() + 1) + "/" + String (now.getDayOfMonth()) + " "
                       + String (now.getHours()).paddedLeft ('0', 2) + ":" + String (now.getMinutes()).paddedLeft ('0', 2);
    drawShadowText (g, clock, { 380.0f, 6.0f, 206.0f, 18.0f }, 15.0f, false, Justification::centredRight, 1.0f);

    if (updateAvailable)
    {
        g.setColour (Colour (0xffff5a4a));
        g.fillEllipse (16.0f, 11.0f, 8.0f, 8.0f);
        drawShadowText (g, "Update available", { 30.0f, 6.0f, 200.0f, 18.0f }, 13.0f, false, Justification::centredLeft, 0.95f);
    }

    // Output level shown as a battery-style meter.
    const Rectangle<float> body (594.0f, 9.0f, 26.0f, 13.0f);
    g.setColour (Colours::black.withAlpha (0.25f));
    g.drawRoundedRectangle (body.translated (0.0f, 1.0f), 2.0f, 1.4f);
    g.setColour (Colours::white);
    g.drawRoundedRectangle (body, 2.0f, 1.4f);
    g.fillRoundedRectangle (body.getRight() + 1.0f, body.getCentreY() - 3.0f, 2.5f, 6.0f, 1.0f);

    const float db = Decibels::gainToDecibels (meterLevel, -60.0f);
    const int lit = db > -6.0f ? 3 : db > -24.0f ? 2 : db > -54.0f ? 1 : 0;
    for (int i = 0; i < lit; ++i)
        g.fillRect (body.getX() + 2.5f + (float) i * 7.2f, body.getY() + 2.5f, 6.0f, body.getHeight() - 5.0f);
}

void XmbMenu::paintCategories (Graphics& g)
{
    for (int i = 0; i < (int) categories.size(); ++i)
    {
        const float x = categoryX (i);
        if (x < -40.0f || x > logicalWidth + 40.0f)
            continue;

        const float focus = 1.0f - jmin (1.0f, std::abs ((float) i - categoryScroll));
        const float size = 40.0f + 14.0f * focus;
        const float alpha = 0.7f + 0.3f * focus;
        XmbIcons::draw (g, categories[(size_t) i].icon, Rectangle<float> (size, size).withCentre ({ x, Layout::categoryY }),
                        alpha, i == selectedCategory);

        if (categories[(size_t) i].icon == Icon::Download && updateAvailable)
        {
            const auto dot = Rectangle<float> (11.0f, 11.0f).withCentre ({ x + size * 0.42f, Layout::categoryY - size * 0.4f });
            g.setColour (Colours::black.withAlpha (0.3f));
            g.fillEllipse (dot.translated (0.0f, 1.0f));
            g.setColour (Colour (0xffff5a4a));
            g.fillEllipse (dot);
            g.setColour (Colours::white);
            g.drawEllipse (dot, 1.3f);
        }

        if (focus > 0.01f)
            drawShadowText (g, categories[(size_t) i].name, { x - 60.0f, Layout::categoryY + 30.0f, 120.0f, 16.0f },
                            13.0f, false, Justification::centred, focus);
    }
}

void XmbMenu::paintItems (Graphics& g)
{
    auto& c = categories[(size_t) selectedCategory];

    for (int i = 0; i < (int) c.items.size(); ++i)
    {
        const auto& it = c.items[(size_t) i];
        const float y = itemY (i);
        if (y < -30.0f || y > logicalHeight - 20.0f)
            continue;

        const float rel = (float) i - c.scroll;
        const float focus = 1.0f - jmin (1.0f, std::abs (rel));
        const bool selected = i == c.selected;
        const bool enabled = isEnabled (it);

        float alpha = (rel < -0.5f ? 0.45f : 0.6f + 0.4f * focus) * itemsAlpha;
        if (! enabled) alpha *= 0.45f;

        const float iconSize = 26.0f + 12.0f * focus;
        XmbIcons::draw (g, it.icon, Rectangle<float> (iconSize, iconSize).withCentre ({ Layout::columnX, y }), alpha,
                        selected && enabled, it.swatch ? it.swatch() : Colours::transparentBlack);

        const float labelSize = 15.0f + 3.0f * focus;
        drawShadowText (g, it.label, { Layout::columnX + 30.0f, y - 12.0f, Layout::valueX - Layout::columnX - 34.0f, 24.0f },
                        labelSize, false, Justification::centredLeft, alpha);

        if (it.value && ! (selected && textEntry != nullptr))
        {
            String v = it.value();
            if (! enabled && it.nudge) v += "  (n/a)";
            // Values sit where the options panel slides in, so fade them out behind it.
            drawShadowText (g, v, valueArea (i), 14.0f + 4.0f * focus, focus > 0.5f, Justification::centredLeft,
                            alpha * (1.0f - panel.slide));
        }

        const auto hint = it.dynamicHint ? it.dynamicHint() : it.hint;
        if (selected && focus > 0.5f && hint.isNotEmpty() && rel > -0.5f)
        {
            // Keep the hint clear of the options panel while it is open.
            const float right = logicalWidth - 16.0f - Layout::panelWidth * panel.slide;
            drawShadowText (g, hint, { Layout::columnX + 30.0f, y + 12.0f, right - Layout::columnX - 30.0f, 15.0f },
                            11.5f, false, Justification::centredLeft, 0.75f * itemsAlpha * focus);
        }
    }
}

void XmbMenu::paint (Graphics& g)
{
    g.addTransform (AffineTransform::scale (scale));
    paintBackground (g);
    paintItems (g);
    if (keyboardShown())
        paintKeyboard (g);
    paintCategories (g);
    if (panelActive())
        paintPanel (g);
    paintStatus (g);

    const auto hint = panel.open
        ? CharPointer_UTF8 ("\xe2\x96\xb2 \xe2\x96\xbc  choose     enter or click  confirm     esc or \xe2\x97\x80  back")
        : CharPointer_UTF8 ("\xe2\x97\x80 \xe2\x96\xb6 / \xe2\x96\xb2 \xe2\x96\xbc  move     drag or scroll  adjust     "
                            "click  edit     alt-click  reset");
    drawShadowText (g, hint, { 14.0f, logicalHeight - 20.0f, logicalWidth - 28.0f, 14.0f }, 10.5f, false, Justification::centredLeft, 0.55f);
}

void XmbMenu::resized()
{
    scale = (float) getWidth() / logicalWidth;
    finishTextEntry (true);
}

//==============================================================================
void XmbMenu::timerCallback()
{
    constexpr float dt = 1.0f / 60.0f;
    const float k = jmin (1.0f, dt * 12.0f);

    categoryScroll += ((float) selectedCategory - categoryScroll) * k;
    for (auto& c : categories)
        c.scroll += ((float) c.selected - c.scroll) * k;
    itemsAlpha = jmin (1.0f, itemsAlpha + dt * 5.0f);
    panel.slide = panel.open ? jmin (1.0f, panel.slide + dt * 6.0f) : jmax (0.0f, panel.slide - dt * 7.0f);
    panel.scroll += ((float) panel.highlighted - panel.scroll) * k;
    waveTime += dt * 0.35f;

    const auto blocks = processor.blocksProcessed.load();
    framesWithoutAudio = blocks == lastBlockCount ? framesWithoutAudio + 1 : 0;
    lastBlockCount = blocks;

    pitchHistory[(size_t) historyPos] = displayPitch();
    historyPos = (historyPos + 1) % historySize;

    {
        const auto us = processor.updater->getState();
        updateAvailable = us.status == UpdateManager::Status::Available && ! us.isDowngrade;
    }

    const float peak = processor.outputPeak.exchange (0.0f);
    meterLevel = peak > meterLevel ? peak : meterLevel * 0.92f;
    repaint();
}

/** The applied pitch while audio is running, otherwise the target (some hosts stop processing when idle). */
float XmbMenu::displayPitch() const
{
    return framesWithoutAudio > 15 ? processor.getTargetPitch() : processor.currentPitch.load();
}

//==============================================================================
void XmbMenu::mouseDown (const MouseEvent& e)
{
    if (textEntry != nullptr)
        finishTextEntry (true);
    grabKeyboardFocus();

    const auto pos = toLogical (e.position);
    mouseOnCurrentItem = dragging = false;

    if (panel.open)
    {
        const int row = panelRowAt (pos);
        if (row >= 0)              { panel.highlighted = row; closePanel (true); }
        else if (pos.x < logicalWidth - Layout::panelWidth) closePanel (false); // click outside = back
        return;
    }

    if (pos.y < Layout::categoryY + 44.0f && pos.y > Layout::categoryY - 32.0f)
    {
        for (int i = 0; i < (int) categories.size(); ++i)
            if (categoryHitArea (i).contains (pos)) { selectCategory (i); return; }
    }

    if (const int offset = keyboardOffsetAt (pos); offset != INT_MIN)
    {
        if (e.mods.isPopupMenu() || e.mods.isAltDown()) processor.setTotalPitch (0.0, true);
        else                                             processor.setTotalPitch ((double) offset, true);
        return;
    }

    auto& c = currentCategory();
    for (int i = 0; i < (int) c.items.size(); ++i)
    {
        if (! itemRowArea (i).contains (pos))
            continue;

        if (i != c.selected)
        {
            selectItem (i);
            if (! e.mods.isPopupMenu())
                return;
        }

        if (e.mods.isPopupMenu()) { showContextMenu(); return; }

        mouseOnCurrentItem = true;
        dragStart = pos;
        lastDiscreteStep = 0.0;
        return;
    }
}

void XmbMenu::mouseDrag (const MouseEvent& e)
{
    if (! mouseOnCurrentItem) return;
    auto* it = currentItem();
    if (it == nullptr || ! isEnabled (*it)) return;

    const auto pos = toLogical (e.position);
    const float travel = (pos.x - dragStart.x) - (pos.y - dragStart.y); // right or up = increase

    if (! dragging)
    {
        if (std::abs (pos.x - dragStart.x) + std::abs (pos.y - dragStart.y) < 4.0f)
            return;
        dragging = true;
        if (it->beginDrag) it->beginDrag();
    }

    const double steps = travel / it->pixelsPerStep * (e.mods.isShiftDown() ? 0.1 : 1.0);
    if (it->drag)
    {
        it->drag (steps);
    }
    else if (it->discrete && it->nudge)
    {
        const double whole = std::trunc (steps);
        for (; lastDiscreteStep < whole; lastDiscreteStep += 1.0) it->nudge (1.0);
        for (; lastDiscreteStep > whole; lastDiscreteStep -= 1.0) it->nudge (-1.0);
    }
}

void XmbMenu::mouseUp (const MouseEvent& e)
{
    if (! mouseOnCurrentItem) return;
    mouseOnCurrentItem = false;
    auto* it = currentItem();
    if (it == nullptr) return;

    if (dragging)
    {
        dragging = false;
        if (it->endDrag && it->drag) it->endDrag();
        return;
    }

    if (e.mods.isAltDown()) resetCurrent();
    else                    activateCurrent();
}

void XmbMenu::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& wheel)
{
    const auto pos = toLogical (e.position);
    const double dy = wheel.deltaY * (wheel.isReversed ? -1.0 : 1.0);
    const double dx = wheel.deltaX * (wheel.isReversed ? -1.0 : 1.0);

    if (panel.open)
    {
        if (! wheel.isSmooth)
        {
            if (std::abs (dy) > 0.0) movePanelHighlight (dy > 0 ? -1 : 1);
            return;
        }
        panelWheelAccumulator += dy * 9.0;
        while (panelWheelAccumulator >= 1.0)  { movePanelHighlight (-1); panelWheelAccumulator -= 1.0; }
        while (panelWheelAccumulator <= -1.0) { movePanelHighlight (1);  panelWheelAccumulator += 1.0; }
        return;
    }

    // Horizontal scrolling, or scrolling over the category bar, moves between categories.
    const bool overBar = pos.y < Layout::categoryY + 44.0f && pos.y > Layout::categoryY - 32.0f;
    const double catDelta = overBar ? -dy : -dx;
    if (std::abs (catDelta) > 0.0 && ! wheel.isSmooth)
    {
        selectCategory (selectedCategory + (catDelta > 0 ? 1 : -1));
        if (overBar) return;
    }
    else if (std::abs (catDelta) > 0.0)
    {
        wheelCategoryAccumulator += catDelta * 8.0;
        while (wheelCategoryAccumulator >= 1.0)  { selectCategory (selectedCategory + 1); wheelCategoryAccumulator -= 1.0; }
        while (wheelCategoryAccumulator <= -1.0) { selectCategory (selectedCategory - 1); wheelCategoryAccumulator += 1.0; }
        if (overBar) return;
    }

    auto* it = currentItem();
    if (it == nullptr || ! it->nudge || ! isEnabled (*it) || std::abs (dy) <= 0.0) return;

    const double steps = dy * 9.0 * (e.mods.isShiftDown() ? 0.1 : 1.0);
    if (it->discrete && ! wheel.isSmooth)
    {
        // A mouse wheel: one notch is one step, whatever size the system reports for a notch.
        it->nudge (dy > 0 ? 1.0 : -1.0);
    }
    else if (it->discrete)
    {
        wheelAccumulator += steps;
        while (wheelAccumulator >= 1.0)  { it->nudge (1.0);  wheelAccumulator -= 1.0; }
        while (wheelAccumulator <= -1.0) { it->nudge (-1.0); wheelAccumulator += 1.0; }
    }
    else
    {
        it->nudge (steps);
    }
}

bool XmbMenu::keyPressed (const KeyPress& key)
{
    const auto code = key.getKeyCode();
    const bool fine = key.getModifiers().isShiftDown();
    const auto ch = key.getTextCharacter();

    if (panel.open)
    {
        if (code == KeyPress::upKey)       { movePanelHighlight (-1); return true; }
        if (code == KeyPress::downKey)     { movePanelHighlight (1); return true; }
        if (code == KeyPress::pageUpKey)   { movePanelHighlight (-5); return true; }
        if (code == KeyPress::pageDownKey) { movePanelHighlight (5); return true; }
        if (code == KeyPress::returnKey)   { closePanel (true); return true; }
        if (code == KeyPress::escapeKey || code == KeyPress::leftKey || code == KeyPress::backspaceKey)
            { closePanel (false); return true; }
        return code == KeyPress::rightKey; // swallow navigation while the panel is open
    }

    if (code == KeyPress::leftKey)  { selectCategory (selectedCategory - 1); return true; }
    if (code == KeyPress::rightKey) { selectCategory (selectedCategory + 1); return true; }
    if (code == KeyPress::upKey)    { selectItem (currentCategory().selected - 1); return true; }
    if (code == KeyPress::downKey)  { selectItem (currentCategory().selected + 1); return true; }
    if (code == KeyPress::returnKey) { if (auto* it = currentItem(); it && it->setFromText) startTextEntry(); else activateCurrent(); return true; }
    if (code == KeyPress::backspaceKey || code == KeyPress::deleteKey) { resetCurrent(); return true; }
    if (ch == '+' || ch == '=' || ch == ']') { nudgeCurrent (fine ? 0.1 : 1.0); return true; }
    if (ch == '-' || ch == '_' || ch == '[') { nudgeCurrent (fine ? -0.1 : -1.0); return true; }
    return false; // let the host have everything else (e.g. space for play)
}
