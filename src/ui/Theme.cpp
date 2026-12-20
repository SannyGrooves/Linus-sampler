#include "ui/Theme.h"

#include "BinaryData.h"

namespace linus::ui
{

namespace
{
juce::Typeface::Ptr load (const void* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
}
juce::Typeface::Ptr regular()   { static auto t = load (BinaryData::ArchivoRegular_ttf, BinaryData::ArchivoRegular_ttfSize); return t; }
juce::Typeface::Ptr semi()      { static auto t = load (BinaryData::ArchivoSemiBold_ttf, BinaryData::ArchivoSemiBold_ttfSize); return t; }
juce::Typeface::Ptr expanded()  { static auto t = load (BinaryData::ArchivoExtraBoldExpanded_ttf, BinaryData::ArchivoExtraBoldExpanded_ttfSize); return t; }
juce::Typeface::Ptr segment()   { static auto t = load (BinaryData::DSEG14ClassicRegular_ttf, BinaryData::DSEG14ClassicRegular_ttfSize); return t; }
} // namespace

juce::Font Fonts::body (float h)     { return juce::Font (juce::FontOptions (regular()).withHeight (h)); }
juce::Font Fonts::semibold (float h) { return juce::Font (juce::FontOptions (semi()).withHeight (h)); }
juce::Font Fonts::display (float h)  { return juce::Font (juce::FontOptions (expanded()).withHeight (h)); }
juce::Font Fonts::lcd (float h)      { return juce::Font (juce::FontOptions (segment()).withHeight (h)); }

void drawLcdBackground (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (colours::glass);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), r.getX(), r.getY(),
                                             juce::Colours::transparentBlack, r.getX(), r.getY() + 7.0f, false));
    g.fillRoundedRectangle (r.reduced (1.0f), 3.0f);
}

LinusLookAndFeel::LinusLookAndFeel()
{
    using namespace colours;
    setColour (juce::ResizableWindow::backgroundColourId, window);
    setColour (juce::TextButton::buttonColourId, unitHi);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff241a06));
    setColour (juce::ComboBox::backgroundColourId, well);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::black);
    setColour (juce::ComboBox::arrowColourId, dim);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff2c333a));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, amber);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff241a06));
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff14181b));
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::highlightColourId, amberDim);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
    setColour (juce::TextEditor::focusedOutlineColourId, amberDim);
    setColour (juce::CaretComponent::caretColourId, amber);
    setColour (juce::ScrollBar::thumbColourId, line);
    setColour (juce::TreeView::backgroundColourId, panel);
    setColour (juce::TreeView::linesColourId, faint);
    setColour (juce::TreeView::selectedItemBackgroundColourId, selected);
    setColour (juce::ListBox::backgroundColourId, panel);
    setColour (juce::ListBox::textColourId, text);
    setColour (juce::Slider::thumbColourId, juce::Colour (0xffcfd5da));
    setColour (juce::Slider::trackColourId, amber);
    setColour (juce::Slider::backgroundColourId, juce::Colour (0xff14181b));
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxBackgroundColourId, well);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::black);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, amber);
    setColour (juce::ToggleButton::tickDisabledColourId, faint);
    setColour (juce::TabbedButtonBar::tabTextColourId, dim);
    setColour (juce::TabbedButtonBar::frontTextColourId, text);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, juce::Colours::black);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff2c333a));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colours::black);
    setColour (juce::DirectoryContentsDisplayComponent::highlightColourId, amber);
    setColour (juce::DirectoryContentsDisplayComponent::textColourId, text);
    setColour (juce::FileBrowserComponent::currentPathBoxBackgroundColourId, well);
    setColour (juce::FileBrowserComponent::filenameBoxBackgroundColourId, well);
    setColour (juce::HyperlinkButton::textColourId, amber);
    setDefaultSansSerifTypeface (regular());
}

juce::Typeface::Ptr LinusLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() || f.getTypefaceName().isEmpty())
        return f.isBold() ? semi() : regular();
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void LinusLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool hi, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bg;
    if (! b.isEnabled()) c = c.withMultipliedAlpha (0.5f);
    else if (down) c = c.darker (0.15f);
    else if (hi) c = c.brighter (0.08f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

void LinusLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (b.getProperties().contains ("bold") ? Fonts::semibold (12.5f) : Fonts::body (12.5f));
    g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                  .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 2), juce::Justification::centred, 1);
}

void LinusLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path p;
    const float cx = (float) w - 11.0f, cy = (float) h * 0.5f;
    p.startNewSubPath (cx - 3.5f, cy - 2.0f); p.lineTo (cx, cy + 1.5f); p.lineTo (cx + 3.5f, cy - 2.0f);
    g.setColour (colours::dim);
    g.strokePath (p, juce::PathStrokeType (1.5f));
}

void LinusLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (2, 1, box.getWidth() - 20, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void LinusLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                         juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s); return; }
    const float cy = (float) y + (float) h * 0.5f;
    auto track = juce::Rectangle<float> ((float) x, cy - 3.0f, (float) w, 6.0f);
    g.setColour (juce::Colour (0xff14181b));
    g.fillRoundedRectangle (track, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (track, 3.0f, 1.0f);
    g.setColour (s.isEnabled() ? colours::amber : colours::amberDim);
    g.fillRoundedRectangle (track.withRight (pos), 3.0f);
    auto knob = juce::Rectangle<float> (pos - 5.0f, cy - 8.0f, 10.0f, 16.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (knob.translated (0, 1), 2.0f);
    g.setColour (juce::Colour (0xffcfd5da));
    g.fillRoundedRectangle (knob, 2.0f);
}

void LinusLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const float d = (float) juce::jmin (w, h) - 2.0f;
    auto r = juce::Rectangle<float> (d, d).withCentre (juce::Rectangle<int> (x, y, w, h).toFloat().getCentre());
    g.setColour (colours::well);
    g.fillEllipse (r);
    g.setColour (juce::Colours::black);
    g.drawEllipse (r, 1.0f);
    const float a = start + pos * (end - start);
    juce::Path p;
    p.addRoundedRectangle (-1.0f, -d * 0.5f + 3.0f, 2.0f, d * 0.32f, 1.0f);
    g.setColour (s.isEnabled() ? colours::amber : colours::amberDim);
    g.fillPath (p, juce::AffineTransform::rotation (a).translated (r.getCentreX(), r.getCentreY()));
}

void LinusLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (juce::Colours::black);
    g.drawRect (0, 0, w, h);
}

void LinusLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                          bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                                          const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour (juce::Colours::black);
        g.fillRect (area.reduced (6, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (4, 1);
    if (isHighlighted && isActive)
    {
        g.setColour (colours::amber);
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }
    const auto fg = isHighlighted && isActive ? juce::Colour (0xff241a06)
                  : textColour != nullptr ? *textColour : (isActive ? colours::text : colours::faint);
    g.setColour (fg);
    g.setFont (getPopupMenuFont());
    auto textArea = r.reduced (10, 0);
    if (isTicked)
    {
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ (float) textArea.getX() + 3.0f, (float) r.getCentreY() }));
        textArea.removeFromLeft (14);
    }
    juce::ignoreUnused (icon);
    g.drawFittedText (text, textArea, juce::Justification::centredLeft, 1);
    if (shortcut.isNotEmpty())
    {
        g.setColour (fg.withMultipliedAlpha (0.6f));
        g.drawText (shortcut, textArea, juce::Justification::centredRight);
    }
    if (hasSubMenu)
    {
        juce::Path p;
        const float cx = (float) textArea.getRight() - 2.0f, cy = (float) r.getCentreY();
        p.addTriangle (cx - 4.0f, cy - 4.0f, cx - 4.0f, cy + 4.0f, cx + 1.0f, cy);
        g.fillPath (p);
    }
}

void LinusLookAndFeel::drawMenuBarBackground (juce::Graphics& g, int w, int h, bool, juce::MenuBarComponent&)
{
    g.fillAll (juce::Colour (0xff20262b));
    g.setColour (juce::Colours::black);
    g.fillRect (0, h - 1, w, 1);
}

void LinusLookAndFeel::drawMenuBarItem (juce::Graphics& g, int w, int h, int, const juce::String& text, bool over, bool open,
                                        bool, juce::MenuBarComponent&)
{
    if (open || over)
    {
        g.setColour (colours::unitHi);
        g.fillRoundedRectangle (juce::Rectangle<float> (0, 3, (float) w, (float) h - 6), 4.0f);
    }
    g.setColour (colours::text);
    g.setFont (Fonts::body (13.0f));
    g.drawText (text, 0, 0, w, h, juce::Justification::centred);
}

void LinusLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                      int thumbStart, int thumbSize, bool over, bool down)
{
    auto thumb = vertical ? juce::Rectangle<int> (x + 3, thumbStart, w - 6, thumbSize) : juce::Rectangle<int> (thumbStart, y + 3, thumbSize, h - 6);
    g.setColour (colours::line.withAlpha (over || down ? 1.0f : 0.7f));
    g.fillRoundedRectangle (thumb.toFloat(), 3.0f);
}

void LinusLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (e.hasKeyboardFocus (true) ? colours::amberDim : juce::Colours::black);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

void LinusLookAndFeel::drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float w, float h, bool ticked, bool enabled, bool, bool)
{
    auto r = juce::Rectangle<float> (x, y, w, h).reduced (1.0f);
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    if (ticked)
    {
        g.setColour (enabled ? colours::amber : colours::amberDim);
        g.fillRoundedRectangle (r.reduced (3.5f), 2.0f);
    }
}

} // namespace linus::ui
