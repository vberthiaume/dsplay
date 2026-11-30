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
    smoothedTapSize.reset (sampleRate, smoothingSeconds);
    reset();
}

void TappedDelayFir::reset() noexcept
{
    for (auto& channelTap : tap)
        std::ranges::fill (channelTap, 0.f);

    curTap = 0;
    smoothedGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (getParameter (Parameter::gain)));
    smoothedTapSize.setCurrentAndTargetValue (std::clamp<float> (getParameter (Parameter::tapSize), 1, maxTaps));
}

void TappedDelayFir::process (const juce::dsp::ProcessContextReplacing<float>& context) noexcept
{
    auto&      block       = context.getOutputBlock();
    const auto numSamples  = block.getNumSamples();
    const auto numChannels = block.getNumChannels();
    jassert (numChannels <= numTapChannels); //NOLINT

    smoothedGain.setTargetValue (juce::Decibels::decibelsToGain (getParameter (Parameter::gain)));
    smoothedTapSize.setTargetValue (std::clamp<float> (getParameter (Parameter::tapSize), 1, maxTaps));

    if (numChannels == 0)
        return;

    const auto actualChannels { std::min (numChannels, numTapChannels) };
    for (std::size_t i = 0; i < numSamples; ++i)
    {
        const auto gainLinear = smoothedGain.getNextValue();
        const auto curTapSize = smoothedTapSize.getNextValue(); // e.g., 7.3

        //for each channel
        for (std::size_t ch = 0; ch < actualChannels; ++ch)
        {
            //add current sample value to the tap
            auto& curSample         = block.getChannelPointer (ch)[i];
            tap.at (ch).at (curTap) = curSample;

            //calculate and set filtered sample value
            const auto filteredSample = [this, curTapSize, ch]()
            {
                auto sum = 0.f;

                // calculate average for whole taps
                const auto wholeTaps = static_cast<size_t> (curTapSize); // 7
                for (size_t t = 0; t < wholeTaps; ++t)
                    sum += tap.at (ch).at ((curTap + maxTaps - t) % maxTaps);

                // calculate average for partial tap
                const auto partialTap = curTapSize - static_cast<float> (wholeTaps); // 0.3
                if (partialTap > 0.f) // also skips the read when length == maxTaps
                    sum += partialTap * tap.at (ch).at ((curTap + maxTaps - wholeTaps) % maxTaps);

                return sum;
            }();
            curSample = filteredSample / curTapSize * gainLinear;
        }

        curTap = (curTap + 1) % maxTaps;
    }
}
} // namespace dsplay
