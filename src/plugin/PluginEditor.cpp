#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

namespace linus
{

LinusSamplerEditor::LinusSamplerEditor (LinusSamplerProcessor& p)
    : AudioProcessorEditor (p)
{
    setResizable (true, true);
    setResizeLimits (640, 400, 2400, 1600);
    setSize (900, 560);
}

void LinusSamplerEditor::paint (juce::Graphics& g)
{
    const auto bg = juce::Colour (0xff14171c);
    const auto accent = juce::Colour (0xffe8a33d);

    g.fillAll (bg);

    auto area = getLocalBounds().reduced (32);

    g.setColour (accent);
    g.setFont (juce::FontOptions (34.0f, juce::Font::bold));
    g.drawText (JucePlugin_Name, area.removeFromTop (48), juce::Justification::centredLeft);

    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.setFont (juce::FontOptions (16.0f));
    g.drawText ("Version " JucePlugin_VersionString "  |  Phase 0 skeleton",
                area.removeFromTop (28), juce::Justification::centredLeft);
}

} // namespace linus
