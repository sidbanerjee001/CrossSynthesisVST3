#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ring_buffer.h"

namespace ParamIDs
{
    constexpr auto amount = "amount";
}

class ResoFilterAudioProcessor final : public juce::AudioProcessor
{
public:
    ResoFilterAudioProcessor();
    ~ResoFilterAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    // This is a pure audio effect: it does not accept, produce, or act on MIDI.
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Block size is whatever the host feeds processBlock (from prepareToPlay's
    // samplesPerBlock); each ring buffer holds 4 blocks' worth of samples.
    int blockSize = 0;

    ComplexBuffer signalRingBuffer;
    int signalInsertionIdx = 0;
    int signalNumOps = 0;
    bool signalPrimed = false;

    ComplexBuffer sidechainRingBuffer;
    int sidechainInsertionIdx = 0;
    int sidechainNumOps = 0;
    bool sidechainPrimed = false;

    // Individual processBlock calls can be shorter than blockSize (e.g. the
    // host's tail block); these gather samples until a full block is ready
    // before each chunk is pushed into its ring buffer.
    ComplexBuffer signalAccumulator;
    int signalAccumulatorFill = 0;

    ComplexBuffer sidechainAccumulator;
    int sidechainAccumulatorFill = 0;

    double currentSampleRate = 44100.0;

    std::vector<float> analysisWindow;

    ComplexBuffer outputAccumulator;
    std::vector<float> windowSumAccumulator;

    ComplexBuffer outputQueue;
    int outputReadIdx = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResoFilterAudioProcessor)
};
