#include "PluginEditor.h"

ResoFilterAudioProcessorEditor::ResoFilterAudioProcessorEditor (ResoFilterAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    amountSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    amountSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
    addAndMakeVisible (amountSlider);

    amountLabel.setText ("Amount", juce::dontSendNotification);
    amountLabel.setJustificationType (juce::Justification::centred);
    amountLabel.attachToComponent (&amountSlider, false);
    addAndMakeVisible (amountLabel);

    amountAttachment = std::make_unique<SliderAttachment> (processorRef.apvts, ParamIDs::amount, amountSlider);

    setSize (200, 160);
}

void ResoFilterAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2d31));
}

void ResoFilterAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (20); // space for the label above the knob
    amountSlider.setBounds (area);
}
