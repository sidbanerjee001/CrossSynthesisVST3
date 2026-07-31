#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class ResoFilterAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ResoFilterAudioProcessorEditor (ResoFilterAudioProcessor&);
    ~ResoFilterAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ResoFilterAudioProcessor& processorRef;

    juce::Slider amountSlider;
    juce::Label  amountLabel;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> amountAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResoFilterAudioProcessorEditor)
};
