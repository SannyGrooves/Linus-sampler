#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace linus
{

class LinusSamplerProcessor;

/** Phase 0 editor: product name and version only. The full UI arrives in Phase 8. */
class LinusSamplerEditor final : public juce::AudioProcessorEditor
{
public:
    explicit LinusSamplerEditor (LinusSamplerProcessor&);
    ~LinusSamplerEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override {}

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinusSamplerEditor)
};

} // namespace linus
