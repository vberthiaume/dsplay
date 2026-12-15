#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../util/RealtimeAttributes.h"

#include "algorithms/LowPassFilter.h"
#include "algorithms/Compressor.h"
#include "algorithms/TappedDelayFir.hpp"

// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
class PluginProcessor : public juce::AudioProcessor
{
public:
    static constexpr auto numKnobs { dsplay::maxParameters };

    PluginProcessor();
    ~PluginProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    void processBlock (juce::AudioBuffer<float>& buffer,
                       juce::MidiBuffer&         midiMessages) noexcept RTSAN_NONBLOCKING override;

    juce::AudioProcessorEditor* createEditor() override;
    bool                        hasEditor() const override { return true; }
    const juce::String          getName() const override { return JucePlugin_Name; }
    bool                        acceptsMidi() const override { return false; }
    bool                        producesMidi() const override { return false; }
    bool                        isMidiEffect() const override { return false; }
    double                      getTailLengthSeconds() const override { return 0.0; }
    int                         getNumPrograms() override { return 1; }
    int                         getCurrentProgram() override { return 0; }
    void                        setCurrentProgram (int /*index*/) override {}
    const juce::String          getProgramName (int /*index*/) override { return {}; } // NOLINT
    void                        changeProgramName (int /*index*/, const juce::String& /*newName*/) override {}
    void                        getStateInformation (juce::MemoryBlock& /*destData*/) override {}
    void                        setStateInformation (const void* /*data*/, int /*sizeInBytes*/) override {}

    // The UI talks to the processor only through these. The selected algorithm and its knob values are atomics, so they can be set from the message thread while processBlock reads them.
    void              setSelectedAlgorithm (int index) noexcept;
    [[nodiscard]] int getSelectedAlgorithmIndex() const noexcept { return selectedAlgorithm.load(); }

    [[nodiscard]] int getNumAlgorithms() const noexcept { return static_cast<int> (algorithms.size()); }

    [[nodiscard]] const dsplay::Algorithm& getAlgorithm (int index) const
    {
        return *algorithms.at (static_cast<std::size_t> (index));
    }

    [[nodiscard]] const dsplay::AlgorithmDescriptor& getSelectedDescriptor() const noexcept
    {
        return getAlgorithm (getSelectedAlgorithmIndex()).getDescriptor();
    }

    void                setKnobValue (std::size_t knob, float value) noexcept;
    [[nodiscard]] float getKnobValue (std::size_t knob) const noexcept;

    // The bundled drum loop replaces the input while enabled, unless the host transport is running (see processBlock).
    void               setLoopEnabled (bool shouldPlay) noexcept { loopEnabled.store (shouldPlay); }
    [[nodiscard]] bool isLoopEnabled() const noexcept { return loopEnabled.load(); }

    [[nodiscard]] juce::int64 getLoopLengthInSamples() const noexcept
    {
        return loopSource ? loopSource->getTotalLength() : 0;
    }

    // Bypass skips the selected algorithm entirely; the loop (if enabled) still plays.
    void               setBypassed (bool shouldBypass) noexcept { bypassed.store (shouldBypass); }
    [[nodiscard]] bool isBypassed() const noexcept { return bypassed.load(); }

    // protected:
    bool isBusesLayoutSupported (const BusesLayout& /*layouts*/) const override { return true; }

private:
    // The algorithms available in the playground. To add one: a member here, an entry in `algorithms` (its order is the combo box order) and bump the array size.
    dsplay::LowPassFilter  lowPassFilter;
    dsplay::Compressor     compressor;
    dsplay::TappedDelayFir tappedDelayFir;

    std::array<dsplay::Algorithm*, 3> algorithms { &lowPassFilter, &compressor, &tappedDelayFir };

    std::atomic<int> selectedAlgorithm { 2 };

    // Audio thread only: which algorithm processed the previous block, to detect switches.
    int activeAlgorithm { -1 };

    // Decodes the bundled drum loop and resamples it to the device rate so processBlock() streams it with a plain copy.
    void loadLoop (double sampleRate);

    [[nodiscard]] bool isHostPlaying() const noexcept;

    std::optional<juce::MemoryAudioSource> loopSource;
    std::atomic<bool>                      loopEnabled { false };
    std::atomic<bool>                      bypassed { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
