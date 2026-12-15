#include "PluginProcessor.h"
#include "../ui/PluginEditor.h"

#include <BinaryData.h>
#include <juce_audio_formats/juce_audio_formats.h>

PluginProcessor::PluginProcessor() // NOLINT
: AudioProcessor (BusesProperties()
                      .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void PluginProcessor::setSelectedAlgorithm (int index) noexcept
{
    selectedAlgorithm.store (std::clamp (index, 0, getNumAlgorithms() - 1));
}

void PluginProcessor::setKnobValue (std::size_t knob, float value) noexcept
{
    algorithms.at (static_cast<std::size_t> (getSelectedAlgorithmIndex()))->setParameter (knob, value);
}

float PluginProcessor::getKnobValue (std::size_t knob) const noexcept
{
    return getAlgorithm (getSelectedAlgorithmIndex()).getParameter (knob);
}

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock) // NOLINT
{
    const juce::dsp::ProcessSpec spec {
        .sampleRate       = sampleRate,
        .maximumBlockSize = static_cast<juce::uint32> (samplesPerBlock),
        .numChannels = static_cast<juce::uint32> (std::max (getTotalNumInputChannels(), getTotalNumOutputChannels())),
    };

    for (auto* algorithm : algorithms)
        algorithm->prepare (spec);

    // Force a reset of whichever algorithm runs first.
    activeAlgorithmId = -1;

    loadLoop (sampleRate);
}

void PluginProcessor::loadLoop (double sampleRate)
{
    juce::WavAudioFormat wav;
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): createReaderFor() takes ownership of the stream.
    auto* stream { new juce::MemoryInputStream (BinaryData::drum_loop_wav, BinaryData::drum_loop_wavSize, false) };
    auto  reader { std::unique_ptr<juce::AudioFormatReader> (wav.createReaderFor (stream, true)) };

    juce::AudioBuffer<float> file (static_cast<int> (reader->numChannels), static_cast<int> (reader->lengthInSamples));
    reader->read (&file, 0, file.getNumSamples(), 0, true, true);

    // The interpolator's speed ratio is input samples consumed per output sample.
    const auto               ratio = reader->sampleRate / sampleRate;
    juce::AudioBuffer<float> resampled (file.getNumChannels(), static_cast<int> (file.getNumSamples() / ratio));

    const auto samples { resampled.getNumSamples() };
    for (int ch = 0; ch < file.getNumChannels(); ++ch)
        juce::LagrangeInterpolator().process (ratio, file.getReadPointer (ch), resampled.getWritePointer (ch), samples);

    loopSource.emplace (resampled, true, true);
}

bool PluginProcessor::isHostPlaying() const noexcept
{
    if (const auto* playHead = getPlayHead())
        if (const auto position = playHead->getPosition())
            return position->getIsPlaying();

    return false;
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midiMessages*/) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const auto              totalNumInputChannels  = getTotalNumInputChannels();
    const auto              totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto curChannel = totalNumInputChannels; curChannel < totalNumOutputChannels; ++curChannel)
        buffer.clear (curChannel, 0, buffer.getNumSamples());

    // Play the loop if it's enabled and we're not in a DAW that's currently playing
    if (loopSource && loopEnabled.load() && ! isHostPlaying())
        loopSource->getNextAudioBlock (juce::AudioSourceChannelInfo (buffer));

    // While bypassed, forget the active algorithm so the reset below gives it a clean start once bypass is lifted.
    if (bypassed.load())
    {
        activeAlgorithmId = -1;
        return;
    }

    const auto curAlgoId = getSelectedAlgorithmIndex();
    auto&      curAlgo   = *algorithms.at (static_cast<std::size_t> (curAlgoId));

    if (curAlgoId != activeAlgorithmId)
    {
        // Hard switch: the newly selected algorithm starts from a clean state.
        curAlgo.reset();
        activeAlgorithmId = curAlgoId;
    }

    // render the buffer in the current algorithm
    juce::dsp::AudioBlock<float> block (buffer);
    curAlgo.process (juce::dsp::ProcessContextReplacing<float> (block));
}

juce::AudioProcessorEditor*         PluginProcessor::createEditor() { return new PluginEditor (*this); } // NOLINT
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }               // NOLINT
