#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "XmbIcons.h"

/**
    Cross-bar style menu: categories run horizontally, the options of the selected
    category run vertically. The whole UI is drawn in a 640x360 logical space and
    scaled to the component size.

    Mouse:    click a category or option to select it, drag (left/right or up/down) or
              scroll to change the selected value, click it again to type a value or open
              its choices, Alt-click (or right-click) to reset.
    Keyboard: arrows to move around, +/- to adjust (Shift = fine), Enter to edit,
              Backspace to reset.
*/
class XmbMenu : public juce::Component,
                private juce::Timer
{
public:
    static constexpr float logicalWidth = 640.0f, logicalHeight = 360.0f;

    explicit XmbMenu (PitchShifterAudioProcessor&);
    ~XmbMenu() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Item
    {
        juce::String label, hint;
        Icon icon = Icon::Info;
        std::function<juce::String()> value;
        std::function<void (double)> nudge;                 // keyboard / wheel steps
        bool discrete = false;                              // nudges in whole steps only
        std::function<void()> beginDrag, endDrag;
        std::function<void (double)> drag;                  // total steps since drag start
        double pixelsPerStep = 12.0;
        std::function<void()> activate;                     // click / Enter
        std::function<bool (const juce::String&)> setFromText;
        std::function<void()> reset;
        std::function<bool()> enabled;
        std::function<juce::Colour()> swatch;
        std::function<bool()> checked;
        std::function<juce::String()> dynamicHint;          // overrides hint when set
    };

    struct Category
    {
        juce::String name;
        Icon icon;
        std::vector<Item> items;
        int selected = 0;
        float scroll = 0.0f;
    };

    // ---- model
    void buildMenu();
    Item floatItem (const char* paramID, const juce::String& label, const juce::String& hint, Icon,
                    double stepNorm, double pixelsPerStep);
    Item boolItem (const char* paramID, const juce::String& label, const juce::String& hint, Icon);
    Item choiceItem (const char* paramID, const juce::String& label, const juce::String& hint, Icon);
    Item pitchItem (const juce::String& label, const juce::String& hint, Icon,
                    std::function<juce::String()> value, std::function<bool (const juce::String&)> setFromText);
    Item infoItem (const juce::String& label, const juce::String& hint, Icon, std::function<juce::String()> value);
    void setNormalised (juce::RangedAudioParameter*, double value);
    void buildUpdateCategory();
    void showUpdateOptions();
    void buildKeyCategory();
    Item semitoneItem();
    Item latencyItem();

    // ---- keyboard under the Key category (click a key to move the song to it)
    struct PianoKey
    {
        int offset = 0;                       // semitones from the original key's tonic
        bool black = false;
        juce::Rectangle<float> area;
    };
    std::vector<PianoKey> keyboardLayout() const;
    int keyboardOffsetAt (juce::Point<float> logicalPos) const;   // INT_MIN if none
    bool keyboardShown() const;
    void paintKeyboard (juce::Graphics&);

    Category& currentCategory() { return categories[(size_t) selectedCategory]; }
    Item* currentItem();
    bool isEnabled (const Item& item) const { return ! item.enabled || item.enabled(); }

    void selectCategory (int index);
    void selectItem (int index);
    void nudgeCurrent (double steps);
    void activateCurrent();
    void resetCurrent();
    void showContextMenu();
    void showChoices (const juce::StringArray& names, int current, std::function<void (int)> onChosen);

    // ---- options side panel (slides in from the right, used for every list of choices)
    struct OptionsPanel
    {
        bool open = false;
        juce::String title;
        juce::StringArray names;
        int current = -1, highlighted = 0;
        std::function<void (int)> onChosen;
        float slide = 0.0f, scroll = 0.0f;   // animated
    };
    void openPanel (const juce::String& title, const juce::StringArray& names, int current, std::function<void (int)> onChosen);
    void closePanel (bool confirm);
    void movePanelHighlight (int delta);
    int panelRowAt (juce::Point<float> logicalPos) const;
    float panelRowY (int index) const;
    void paintPanel (juce::Graphics&);
    bool panelActive() const { return panel.open || panel.slide > 0.01f; }

    // ---- text entry
    void startTextEntry();
    void finishTextEntry (bool commit);

    // ---- layout (logical coordinates)
    float categoryX (int index) const;
    float itemY (int index) const;
    juce::Rectangle<float> categoryHitArea (int index) const;
    juce::Rectangle<float> itemRowArea (int index) const;
    juce::Rectangle<float> valueArea (int index) const;
    juce::Point<float> toLogical (juce::Point<float> p) const { return p / scale; }

    // ---- painting
    void paintBackground (juce::Graphics&);
    void paintStatus (juce::Graphics&);
    void paintCategories (juce::Graphics&);
    void paintItems (juce::Graphics&);
    static void drawShadowText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, bool bold,
                                juce::Justification, float alpha);

    void timerCallback() override;

    PitchShifterAudioProcessor& processor;
    std::vector<Category> categories;
    int selectedCategory = 0;
    float categoryScroll = 0.0f, itemsAlpha = 1.0f, waveTime = 0.0f, scale = 1.0f;

    // pitch history drives the brightest wave line
    static constexpr int historySize = 300;
    std::array<float, historySize> pitchHistory {};
    int historyPos = 0;
    float meterLevel = 0.0f;
    juce::uint32 lastBlockCount = 0;
    int framesWithoutAudio = 0;
    bool updateAvailable = false;
    float displayPitch() const;

    // interaction state
    bool mouseOnCurrentItem = false, dragging = false;
    juce::Point<float> dragStart;
    double dragStartNorm = 0.0, dragStartValue = 0.0, lastDiscreteStep = 0.0;
    double wheelAccumulator = 0.0, wheelCategoryAccumulator = 0.0;

    std::unique_ptr<juce::TextEditor> textEntry;
    OptionsPanel panel;
    double panelWheelAccumulator = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (XmbMenu)
};
