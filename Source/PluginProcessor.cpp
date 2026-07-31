#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp.h"

namespace
{
    // Cepstral cutoff used to separate spectral envelope from fine structure
    // in cross_synthesize. Not user-adjustable yet.
    constexpr float cutoffPitchHz = 100.0f;
}

ResoFilterAudioProcessor::ResoFilterAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout ResoFilterAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::amount, 1 },
        "Amount",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    return { params.begin(), params.end() };
}

void ResoFilterAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    blockSize = samplesPerBlock;
    const auto ringBufferSize = static_cast<size_t> (blockSize) * 4;

    // cross_synthesize's FFT requires a power-of-two window length.
    jassert (juce::isPowerOfTwo (static_cast<int> (ringBufferSize)));

    signalRingBuffer.assign (ringBufferSize, std::complex<float> (0.0f, 0.0f));
    signalInsertionIdx = 0;
    signalNumOps = 0;
    signalPrimed = false;

    sidechainRingBuffer.assign (ringBufferSize, std::complex<float> (0.0f, 0.0f));
    sidechainInsertionIdx = 0;
    sidechainNumOps = 0;
    sidechainPrimed = false;

    signalAccumulator.assign (static_cast<size_t> (blockSize), std::complex<float> (0.0f, 0.0f));
    signalAccumulatorFill = 0;

    sidechainAccumulator.assign (static_cast<size_t> (blockSize), std::complex<float> (0.0f, 0.0f));
    sidechainAccumulatorFill = 0;

    // Periodic Hann: w[n] = 0.5 - 0.5*cos(2*pi*n/N) (N in the denominator, not N-1) -- required for the COLA identity used below to hold exactly.
    analysisWindow.assign (ringBufferSize, 0.0f);
    for (size_t n = 0; n < ringBufferSize; ++n)
        analysisWindow[n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) ringBufferSize);

    outputAccumulator.assign (ringBufferSize, std::complex<float> (0.0f, 0.0f));
    windowSumAccumulator.assign (ringBufferSize, 0.0f);

    outputQueue.assign (static_cast<size_t> (blockSize), std::complex<float> (0.0f, 0.0f));
    outputReadIdx = 0;
}

void ResoFilterAudioProcessor::releaseResources()
{
}

bool ResoFilterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    const auto& mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    // This is a pure effect: input and output layouts must match.
    if (mainIn != mainOut) {
        return false;
    }

    auto sidechainSet = layouts.getChannelSet(true, 1); // input bus index 1
    if (! sidechainSet.isDisabled() && sidechainSet != juce::AudioChannelSet::mono() && sidechainSet != juce::AudioChannelSet::stereo()){
        return false;
    }

    return true;
}

void ResoFilterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    midiMessages.clear(); // this plugin never generates or forwards MIDI

    const int numSamples = buffer.getNumSamples();

    auto mainInput  = getBusBuffer (buffer, true, 0);  // main in
    auto sidechain  = getBusBuffer (buffer, true, 1);  // sidechain in
    auto mainOutput = getBusBuffer (buffer, false, 0); // main out

    const bool sidechainActive = getBus (true, 1)->isEnabled();
    const int mainChannels = mainInput.getNumChannels();
    const int sidechainChannels = sidechainActive ? sidechain.getNumChannels() : 0;
    const int outputChannels = mainOutput.getNumChannels();

    const float alpha = juce::jlimit (0.0f, 1.0f, (*apvts.getRawParameterValue (ParamIDs::amount)) / 100.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        // Read the queued output sample now, before writing to mainOutput:
        // for an in-place effect, mainOutput aliases mainInput's channels,
        // so writing first would clobber the sample we're about to downmix.
        const float outSample = outputReadIdx < static_cast<int> (outputQueue.size())
                                     ? outputQueue[static_cast<size_t> (outputReadIdx)].real()
                                     : 0.0f;
        ++outputReadIdx;

        // Downmix to mono and gather into blockSize-sized chunks.
        float signalSample = 0.0f;
        for (int c = 0; c < mainChannels; ++c)
            signalSample += mainInput.getSample (c, i);
        if (mainChannels > 0)
            signalSample /= (float) mainChannels;

        signalAccumulator[signalAccumulatorFill] = std::complex<float> (signalSample, 0.0f);
        const bool signalBlockReady = (++signalAccumulatorFill == blockSize);
        if (signalBlockReady)
        {
            add_block (signalRingBuffer, signalInsertionIdx, signalAccumulator, signalNumOps, signalPrimed);
            signalAccumulatorFill = 0;
        }

        float sidechainSample = 0.0f;
        for (int c = 0; c < sidechainChannels; ++c)
            sidechainSample += sidechain.getSample (c, i);
        if (sidechainChannels > 0)
            sidechainSample /= (float) sidechainChannels;

        sidechainAccumulator[sidechainAccumulatorFill] = std::complex<float> (sidechainSample, 0.0f);
        const bool sidechainBlockReady = (++sidechainAccumulatorFill == blockSize);
        if (sidechainBlockReady)
        {
            add_block (sidechainRingBuffer, sidechainInsertionIdx, sidechainAccumulator, sidechainNumOps, sidechainPrimed);
            sidechainAccumulatorFill = 0;
        }

        if (signalBlockReady && sidechainBlockReady && signalPrimed && sidechainPrimed)
        {
            auto srcWindow       = unwrap_ring (signalRingBuffer, signalInsertionIdx);
            auto sidechainWindow = unwrap_ring (sidechainRingBuffer, sidechainInsertionIdx);

            for (size_t s = 0; s < srcWindow.size(); ++s)
            {
                srcWindow[s]       *= analysisWindow[s];
                sidechainWindow[s] *= analysisWindow[s];
            }

            auto spectrum = cross_synthesize (srcWindow, sidechainWindow,
                                               static_cast<int> (signalRingBuffer.size()),
                                               static_cast<int> (currentSampleRate),
                                               cutoffPitchHz,
                                               alpha);

            if (! spectrum.empty())
            {
                auto timeDomain = FFT (spectrum, static_cast<int> (spectrum.size()), true);
                const auto ringSize = signalRingBuffer.size();

                for (size_t s = 0; s < ringSize; ++s)
                {
                    const auto idx = (static_cast<size_t> (signalInsertionIdx) + s) % ringSize;
                    outputAccumulator[idx]    += timeDomain[s];
                    windowSumAccumulator[idx] += analysisWindow[s];
                }

                for (size_t s = 0; s < static_cast<size_t> (blockSize); ++s)
                {
                    const auto idx = (static_cast<size_t> (signalInsertionIdx) + s) % ringSize;
                    const auto norm = windowSumAccumulator[idx];
                    outputQueue[s] = norm > 1.0e-6f ? outputAccumulator[idx] / norm : std::complex<float> (0.0f, 0.0f);

                    outputAccumulator[idx]    = std::complex<float> (0.0f, 0.0f);
                    windowSumAccumulator[idx] = 0.0f;
                }

                outputReadIdx = 0;
            }
        }

        // Now safe to write: all reads of mainInput/sidechain for sample i are done.
        for (int c = 0; c < outputChannels; ++c)
            mainOutput.setSample (c, i, outSample);
    }
}

juce::AudioProcessorEditor* ResoFilterAudioProcessor::createEditor()
{
    return new ResoFilterAudioProcessorEditor (*this);
}

void ResoFilterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState(); state.isValid())
    {
        if (auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
    }
}

void ResoFilterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

// This creates the plugin instance for each format (VST3, etc.)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ResoFilterAudioProcessor();
}
