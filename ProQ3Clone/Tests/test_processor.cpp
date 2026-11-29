#include "PluginProcessor.h"
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace
{
void require (bool passed, const char* message)
{
    if (! passed)
        throw std::runtime_error (message);
}

void setParameter (ProQ3AudioProcessor& processor, const juce::String& id, float value)
{
    auto* parameter = processor.apvts.getParameter (id);
    require (parameter != nullptr, "Parameter ID missing");
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

template <typename Sample>
void verifyResponse (double sampleRate, int blockSize, int channels)
{
    auto processor = std::make_unique<ProQ3AudioProcessor>();
    auto layout = processor->getBusesLayout();
    const auto mainSet = channels == 1 ? juce::AudioChannelSet::mono()
                                       : juce::AudioChannelSet::stereo();
    layout.inputBuses.set (0, mainSet);
    layout.inputBuses.set (1, juce::AudioChannelSet::disabled());
    layout.outputBuses.set (0, mainSet);
    require (processor->setBusesLayout (layout), "Main bus layout rejected");

    for (int band = 0; band < ProQ3AudioProcessor::kMaxBands; ++band)
        setParameter (*processor, processor->getBandParamID (band, "used"), 0.0f);

    require (processor->activateFirstFreeBand (1000.0f, 9.0f, 1.0f,
                                              ProQ3AudioProcessor::kShapeBell) == 0,
             "First band could not be activated");
    if constexpr (std::is_same_v<Sample, double>)
        processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    processor->prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<Sample> buffer (channels, blockSize);
    juce::MidiBuffer midi;
    double inputEnergy = 0.0;
    double outputEnergy = 0.0;
    const double radiansPerSample = juce::MathConstants<double>::twoPi * 1000.0 / sampleRate;
    for (int offset = 0; offset < sampleRate / 5; offset += blockSize)
    {
        for (int sample = 0; sample < blockSize; ++sample)
        {
            const auto input = static_cast<Sample> (0.1 * std::sin (radiansPerSample * (offset + sample)));
            for (int channel = 0; channel < channels; ++channel)
                buffer.setSample (channel, sample, input);
            if (offset + sample >= sampleRate / 10)
                inputEnergy += static_cast<double> (input) * input;
        }

        processor->processBlock (buffer, midi);
        for (int sample = 0; sample < blockSize; ++sample)
        {
            const auto output = buffer.getSample (0, sample);
            require (std::isfinite (output), "Non-finite filter output");
            if (channels == 2)
                require (output == buffer.getSample (1, sample), "Stereo channels disagree");
            if (offset + sample >= sampleRate / 10)
                outputEnergy += static_cast<double> (output) * output;
        }
    }

    const auto measuredDb = 10.0 * std::log10 (outputEnergy / inputEnergy);
    require (std::abs (measuredDb - 9.0) < 0.05, "Bell gain at 1 kHz outside tolerance");
    const auto displayedDb = processor->getBandMagnitudeDbAtFrequency (0, 1000.0, false);
    require (std::abs (measuredDb - displayedDb) < 0.05, "Displayed gain disagrees with audio");
    require (processor->getLatencySamples() == 0, "Unexpected latency in IIR mode");
    processor->releaseResources();
}

void verifyDoublePathAndStateReset()
{
    auto processor = std::make_unique<ProQ3AudioProcessor>();
    require (processor->supportsDoublePrecisionProcessing(), "Double precision not advertised");
    processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set (1, juce::AudioChannelSet::disabled());
    require (processor->setBusesLayout (layout), "Dry test layout rejected");
    processor->prepareToPlay (48000.0, 64);

    juce::AudioBuffer<double> buffer (2, 64);
    juce::MidiBuffer midi;
    setParameter (*processor, "global_bypass", 1.0f);

    const double input = 0.25 + 0x1p-40;
    buffer.clear();
    buffer.setSample (0, 0, input);
    processor->processBlock (buffer, midi);
    require (buffer.getSample (0, 0) == input, "Double buffer was narrowed");

    setParameter (*processor, "global_bypass", 0.0f);
    for (int band = 0; band < ProQ3AudioProcessor::kMaxBands; ++band)
        setParameter (*processor, processor->getBandParamID (band, "used"), 0.0f);
    const auto band = processor->activateFirstFreeBand (1000.0f, 9.0f, 5.0f,
                                                       ProQ3AudioProcessor::kShapeBell);
    require (band == 0, "State test band could not be activated");
    juce::MemoryBlock saved;
    processor->getStateInformation (saved);

    buffer.clear();
    buffer.setSample (0, 63, 1.0);
    processor->processBlock (buffer, midi);
    processor->setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    require (processor->getBandParameters (band).used, "State did not restore active band");

    buffer.clear();
    processor->processBlock (buffer, midi);
    require (buffer.getMagnitude (0, 0, 64) == 0.0, "Restored session reused old filter history");

    buffer.setSample (0, 63, 1.0);
    processor->processBlock (buffer, midi);
    processor->deactivateBand (band);
    require (processor->activateFirstFreeBand (1000.0f, 9.0f, 5.0f,
                                              ProQ3AudioProcessor::kShapeBell) == band,
             "Expecting reuse of the same parameter IDs");
    buffer.clear();
    processor->processBlock (buffer, midi);
    require (buffer.getMagnitude (0, 0, 64) == 0.0, "Reactivated band reused old filter history");
    processor->releaseResources();
}
void verifyExternalSidechain()
{
    auto processor = std::make_unique<ProQ3AudioProcessor>();
    processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    for (int band = 0; band < ProQ3AudioProcessor::kMaxBands; ++band)
        setParameter (*processor, processor->getBandParamID (band, "used"), 0.0f);
    const auto band = processor->activateFirstFreeBand (1000.0f, 0.0f, 1.0f,
                                                       ProQ3AudioProcessor::kShapeBell, -6.0f);
    require (band == 0, "Sidechain test band could not be activated");
    setParameter (*processor, processor->getBandParamID (band, "dyn_auto"), 0.0f);
    setParameter (*processor, processor->getBandParamID (band, "dyn_ext_sc"), 1.0f);

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;
    require (processor->getTotalNumInputChannels() == 4, "Stereo sidechain unavailable");
    processor->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<double> buffer (4, blockSize);
    juce::MidiBuffer midi;
    double phase = 0.0;
    auto runSignal = [&] (double sidechainAmplitude)
    {
        double inputEnergy = 0.0;
        double outputEnergy = 0.0;
        for (int block = 0; block < 300; ++block)
        {
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const double sine = std::sin (phase);
                phase += juce::MathConstants<double>::twoPi * 1000.0 / sampleRate;
                buffer.setSample (0, sample, 0.025 * sine);
                buffer.setSample (1, sample, 0.025 * sine);
                buffer.setSample (2, sample, sidechainAmplitude * sine);
                buffer.setSample (3, sample, sidechainAmplitude * sine);
                if (block >= 250)
                    inputEnergy += 0.025 * sine * 0.025 * sine;
            }
            processor->processBlock (buffer, midi);
            if (block >= 250)
                for (int sample = 0; sample < blockSize; ++sample)
                {
                    const auto output = buffer.getSample (0, sample);
                    outputEnergy += output * output;
                }
        }
        return 10.0 * std::log10 (outputEnergy / inputEnergy);
    };

    require (std::abs (runSignal (0.0)) < 0.05, "Silent sidechain changed the audio");
    require (std::abs (runSignal (0.8) + 6.0) < 0.1, "Loud sidechain did not apply the configured cut");
    processor->releaseResources();
}

}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    try
    {
        verifyDoublePathAndStateReset();
        verifyExternalSidechain();
        for (const double sampleRate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            for (const int blockSize : { 32, 64, 128, 256, 512, 1024, 2048 })
            {
                for (const int channels : { 1, 2 })
                {
                    verifyResponse<float> (sampleRate, blockSize, channels);
                    verifyResponse<double> (sampleRate, blockSize, channels);
                }
            }
        }
        std::cout << "140 format/rate/block/layout combinations and double-path, state and sidechain checks passed\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
