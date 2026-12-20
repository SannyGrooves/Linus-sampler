#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace linus::ui
{

/** Colours and fonts of the rack design (see design/ui-concepts.html). */
namespace colours
{
    const juce::Colour window   { 0xff1d2227 };
    const juce::Colour panel    { 0xff262c33 };
    const juce::Colour unit     { 0xff2f363e };
    const juce::Colour unitHi   { 0xff39414a };
    const juce::Colour well     { 0xff1a1e22 };
    const juce::Colour line     { 0xff414a54 };
    const juce::Colour text     { 0xffd8dde2 };
    const juce::Colour dim      { 0xff8b949d };
    const juce::Colour faint    { 0xff5d666f };
    const juce::Colour amber    { 0xffffb547 };
    const juce::Colour amberDim { 0xff8a6427 };
    const juce::Colour glass    { 0xff231c0e };
    const juce::Colour teal     { 0xff3fb8af };
    const juce::Colour red      { 0xffe0614f };
    const juce::Colour selected { 0xff3b3220 };
}

struct Fonts
{
    static juce::Font body (float h = 13.0f);
    static juce::Font semibold (float h = 13.0f);
    static juce::Font display (float h = 20.0f);     // Archivo ExtraBold Expanded
    static juce::Font lcd (float h = 18.0f);         // DSEG14 segment display
};

class LinusLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LinusLookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return Fonts::body (12.5f); }
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::body (12.0f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override { return Fonts::body (13.5f); }
    void drawMenuBarBackground (juce::Graphics&, int w, int h, bool isMouseOverBar, juce::MenuBarComponent&) override;
    void drawMenuBarItem (juce::Graphics&, int w, int h, int index, const juce::String& text, bool isMouseOver, bool isMenuOpen,
                          bool isMouseOverBar, juce::MenuBarComponent&) override;
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override { return Fonts::body (13.0f); }
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize,
                        bool over, bool down) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override {}
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float w, float h, bool ticked, bool enabled, bool over, bool down) override;
};

/** Draws the amber-on-glass LCD panel used across the UI. */
void drawLcdBackground (juce::Graphics& g, juce::Rectangle<float> r);

} // namespace linus::ui
