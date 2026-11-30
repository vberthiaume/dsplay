#include "TappedDelayFir.hpp"

namespace dsplay
{
const AlgorithmDescriptor TappedDelayFir::descriptor {
    .name          = "Tapped Delay FIR Filter",
    .numParameters = std::to_underlying (Parameter::count),
    .parameters    = { {
        { .name = "Gain", .min = 0.f, .max = 24.f, .defaultValue = 0.f, .suffix = " dB", .decimals = 1 },
        { .name = "Taps", .min = 1.f, .max = maxTaps, .defaultValue = 5.f, .suffix = " taps", .decimals = 0 },
    }, },
};

void TappedDelayFir::prepare (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    smoothedGain.reset (sampleRate, smoothingSeconds);
    reset();
}

void TappedDelayFir::reset() noexcept
{
    for (auto& channelTap : tap)
        std::ranges::fill (channelTap, 0.f);

    curTap = 0;
}

void TappedDelayFir::process (const juce::dsp::ProcessContextReplacing<float>& context) noexcept
{
    auto&      block       = context.getOutputBlock();
    const auto numSamples  = block.getNumSamples();
    const auto numChannels = block.getNumChannels();
    jassert (numChannels == numTapChannels);

    smoothedGain.setTargetValue (juce::Decibels::decibelsToGain (getParameter (Parameter::gain)));
    const auto tapSize = static_cast<size_t> (getParameter (Parameter::tapSize));

    if (numChannels == 0)
        return;

    for (std::size_t i = 0; i < numSamples; ++i)
    {
        const auto gainLinear = smoothedGain.getNextValue();

        //for each channel
        for (std::size_t ch = 0; ch < numChannels; ++ch)
        {
            //add current sample value to the tap
            auto& curSample         = block.getChannelPointer (ch)[i];
            tap.at (ch).at (curTap) = curSample;

            //calculate and set filtered sample value
            const auto filteredSample = [this, tapSize, ch]()
            {
                auto sum = 0.f;
                for (std::size_t t = 0; t < tapSize; ++t)
                    sum += tap.at (ch).at ((curTap + maxTaps - t) % maxTaps);
                return sum;
            }();
            curSample = filteredSample / static_cast<float> (tapSize) * gainLinear;
        }

        curTap = (curTap + 1) % maxTaps;
    }
}
} // namespace dsplay
