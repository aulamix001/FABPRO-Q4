#include "PluginProcessor.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <unordered_set>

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

void verifyTrackOverview()
{
    auto local = std::make_unique<ProQ3AudioProcessor>();
    auto remote = std::make_unique<ProQ3AudioProcessor>();
    remote->setSpectrumInstanceAlias ("Audit Track");
    const auto peers = local->getSpectrumPeers();
    require (peers.size() == 1 && peers.front().name == "Audit Track",
             "Track Overview did not register the other instance");
    const auto peerId = peers.front().id;
    const auto slot = remote->activateFirstFreeBand (1500.0f, 6.0f, 1.0f,
                                                     ProQ3AudioProcessor::kShapeBell);
    require (slot >= 0, "Track Overview fixture could not add a band");

    ProQ3AudioProcessor::OverviewCurve curve;
    require (local->readOverviewCurve (peerId, curve), "Track Overview could not read a peer");
    require (*std::max_element (curve.common.begin(), curve.common.end()) > 5.0f,
             "Track Overview did not read the peer's bell boost");
    require (local->withOverviewTrack (peerId, [slot] (auto& processor)
    {
        auto band = processor.getBandParameters (slot);
        band.gainDb = -6.0;
        processor.applyBandParameters (slot, band);
    }), "Track Overview could not edit the other instance");
    require (remote->getBandParameters (slot).gainDb < -5.9,
             "Track Overview did not apply the change to the peer");
    require (local->readOverviewCurve (peerId, curve)
                 && *std::min_element (curve.common.begin(), curve.common.end()) < -5.0f,
             "Track Overview curve did not reflect the edit");
    remote.reset();
    require (local->getSpectrumPeers().empty() && ! local->readOverviewCurve (peerId, curve),
             "Track Overview retained a destroyed instance");
}

void verifySplitEq()
{
    using Processor = ProQ3AudioProcessor;
    const auto measure = [] (Processor::SignalTarget target, float gain)
    {
        constexpr int blockSize = 256;
        auto processor = std::make_unique<Processor>();
        auto layout = processor->getBusesLayout();
        layout.inputBuses.set (1, juce::AudioChannelSet::disabled());
        require (processor->setBusesLayout (layout), "Split EQ layout rejected");
        for (int slot = 0; slot < Processor::kMaxBands; ++slot)
            setParameter (*processor, Processor::getBandParamID (slot, "used"), 0.0f);
        const auto slot = processor->activateFirstFreeBand (1000.0f, gain, 1.0f, Processor::kShapeBell);
        require (slot >= 0, "Split EQ fixture could not add a band");
        setParameter (*processor, "split_eq", 1.0f);
        setParameter (*processor, Processor::getBandParamID (slot, "signal_target"), static_cast<float> (target));
        processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        processor->prepareToPlay (48000.0, blockSize);
        juce::AudioBuffer<double> audio (2, blockSize);
        juce::MidiBuffer midi;
        double error = 0.0;
        for (int block = 0; block < 48; ++block)
        {
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const auto value = 0.1 * std::sin ((block * blockSize + sample)
                                                   * juce::MathConstants<double>::twoPi / 48.0);
                audio.setSample (0, sample, value);
                audio.setSample (1, sample, value);
            }
            processor->processBlock (audio, midi);
            for (int sample = 0; sample < blockSize; ++sample)
                error = juce::jmax (error, std::abs (audio.getSample (0, sample) -
                                                     0.1 * std::sin ((block * blockSize + sample)
                                                        * juce::MathConstants<double>::twoPi / 48.0)));
        }
        return error;
    };
    require (measure (Processor::SignalTarget::transient, 0.0f) < 1.0e-12,
             "Split EQ unity-gain paths did not reconstruct the input");
    require (measure (Processor::SignalTarget::transient, 9.0f) > 0.01,
             "Split EQ transient path did not process audio");
    require (measure (Processor::SignalTarget::tonal, 9.0f) > 0.10,
             "Split EQ tonal path did not process audio");
}

void verifyCutFilters()
{
    using Processor = ProQ3AudioProcessor;
    auto processor = std::make_unique<Processor>();
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set (1, juce::AudioChannelSet::disabled());
    require (processor->setBusesLayout (layout), "Cut test layout rejected");
    processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    setParameter (*processor, "band01_used", 1.0f);
    setParameter (*processor, "band01_enabled", 1.0f);

    constexpr std::array<int, 10> orders { 1, 2, 3, 4, 5, 6, 8, 12, 16, 20 };
    constexpr auto pi = juce::MathConstants<double>::pi;
    constexpr int blockSize = 128;
    juce::AudioBuffer<double> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double maximumBrickwallDb = -120.0;
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        for (const bool highPass : { false, true })
        {
            setParameter (*processor, "band01_shape", highPass ? Processor::kShapeLowCut : Processor::kShapeHighCut);
            for (const auto normalizedCutoff : { 1000.0 / sampleRate, std::min (0.479, 29000.0 / sampleRate) })
            {
                setParameter (*processor, "band01_freq", static_cast<float> (sampleRate * normalizedCutoff));
                for (size_t slope = 0; slope < orders.size(); ++slope)
                {
                    setParameter (*processor, "band01_q", slope == 9 ? 40.0f : 1.0f);
                    setParameter (*processor, "band01_slope", static_cast<float> (slope));
                    processor->prepareToPlay (sampleRate, blockSize);
                    const auto parameters = processor->getBandParameters (0);
                    const auto response = processor->makeBandResponse (parameters);
                    const double t = std::tan (pi * parameters.freqHz / sampleRate);
                    const auto frequency = [&] (double factor) { return sampleRate * std::atan (factor * t) / pi; };
                    const auto expected = [highPass, order = orders[slope]] (double factor)
                    {
                        return -10.0 * std::log10 (1.0 + std::pow (highPass ? 1.0 / factor : factor, 2 * order));
                    };
                    const std::array<double, 3> factors { 0.8, 1.0, 1.25 };
                    std::array<std::complex<double>, 3> actual {};
                    std::array<std::complex<double>, 3> phase { 1.0, 1.0, 1.0 };
                    std::array<std::complex<double>, 3> rotation {};
                    for (size_t j = 0; j < factors.size(); ++j)
                        rotation[j] = std::polar (1.0, -2.0 * pi * frequency (factors[j]) / sampleRate);
                    for (int block = 0; block < 64; ++block)
                    {
                        buffer.clear();
                        if (block == 0)
                            buffer.setSample (0, 0, 1.0);
                        processor->processBlock (buffer, midi);
                        for (int sample = 0; sample < blockSize; ++sample)
                        {
                            const double output = buffer.getSample (0, sample);
                            require (std::isfinite (output), "Non-finite cut impulse");
                            for (size_t j = 0; j < factors.size(); ++j)
                            {
                                actual[j] += output * phase[j];
                                phase[j] *= rotation[j];
                            }
                        }
                    }
                    for (size_t j = 0; j < factors.size(); ++j)
                    {
                        const double measured = 20.0 * std::log10 (std::abs (actual[j]));
                        require (std::abs (measured - expected (factors[j])) < 0.02,
                                 "Cut order or response disagrees with its prototype");
                        require (std::abs (measured - response.magnitudeDbAtFrequency (frequency (factors[j]))) < 0.02,
                                 "Displayed cut disagrees with audio output");
                    }
                    if (slope == 9)
                    {
                        for (int point = 0; point <= 256; ++point)
                        {
                            const double hz = 10.0 * std::pow (0.498 * sampleRate / 10.0, point / 256.0);
                            maximumBrickwallDb = std::max (maximumBrickwallDb, response.magnitudeDbAtFrequency (hz));
                        }
                    }
                }
            }
        }
    }
    require (maximumBrickwallDb < 0.001, "Brickwall has unexpected passband gain");
    std::cout << "120 cut impulse cases passed; maximum Brickwall graph gain "
              << maximumBrickwallDb << " dB\n";
    processor->releaseResources();
}

void verifyOutputWidth()
{
    using Processor = ProQ3AudioProcessor;
    auto processor = std::make_unique<Processor>();
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set (1, juce::AudioChannelSet::disabled());
    require (processor->setBusesLayout (layout), "Width test layout rejected");
    processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    processor->prepareToPlay (48000.0, 256);
    juce::AudioBuffer<double> buffer (2, 256);
    juce::MidiBuffer midi;

    const auto process = [&]
    {
        buffer.clear();
        std::fill_n (buffer.getWritePointer (0), buffer.getNumSamples(), 0.5);
        processor->processBlock (buffer, midi);
    };
    process();
    require (std::abs (buffer.getSample (0, 0) - 0.5) < 1.0e-12 &&
             std::abs (buffer.getSample (1, 0)) < 1.0e-12, "Default width changed stereo output");
    setParameter (*processor, "global_output_width", 0.0f);
    process();
    require (buffer.getSample (0, 0) > 0.49, "Width automation jumped at the start of a block");
    for (int i = 0; i < 4; ++i)
        process();
    require (std::abs (buffer.getSample (0, 0) - 0.25) < 1.0e-12 &&
             std::abs (buffer.getSample (1, 0) - 0.25) < 1.0e-12, "Width 0% is not Mid only");
    setParameter (*processor, "global_output_width", 200.0f);
    for (int i = 0; i < 5; ++i)
        process();
    require (std::abs (buffer.getSample (0, 0) - 0.25) < 1.0e-12 &&
             std::abs (buffer.getSample (1, 0) + 0.25) < 1.0e-12, "Width 200% is not Side only");

    auto oldState = processor->apvts.copyState();
    auto width = oldState.getChildWithProperty ("id", "global_output_width");
    oldState.removeChild (width, nullptr);
    juce::MemoryBlock oldStateBytes;
    Processor::copyXmlToBinary (*oldState.createXml(), oldStateBytes);
    processor->setStateInformation (oldStateBytes.getData(), static_cast<int> (oldStateBytes.getSize()));
    require (std::abs (processor->apvts.getRawParameterValue ("global_output_width")->load() - 100.0f) < 0.01f,
             "Legacy state inherited a non-neutral width");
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

void verifyAdvancedDynamics()
{
    using Processor = ProQ3AudioProcessor;
    auto processor = std::make_unique<Processor>();
    processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    const auto setBand = [&] (const char* suffix, float value)
    {
        setParameter (*processor, Processor::getBandParamID (0, suffix), value);
    };
    setBand ("used", 1.0f);
    setBand ("enabled", 1.0f);
    setBand ("freq", 1000.0f);
    setBand ("gain", 0.0f);
    setBand ("dyn_range", 0.0f);
    setBand ("dyn_auto", 0.0f);
    setBand ("dyn_thresh", -24.0f);
    setBand ("dyn_ext_sc", 1.0f);
    setBand ("dynx_enabled", 1.0f);
    setBand ("dynx_det_free", 1.0f);
    setBand ("dynx_det_freq", 6000.0f);
    setBand ("dynx_det_q", 18.0f);
    setBand ("dynx_above_range", -5.0f);
    setBand ("dynx_below_range", 4.0f);

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 96;
    juce::AudioBuffer<double> buffer (4, blockSize);
    juce::MidiBuffer midi;
    const auto measure = [&] (double sidechainHz, double leftAmplitude = 0.75, double rightAmplitude = 0.75)
    {
        processor->prepareToPlay (sampleRate, blockSize);
        double inputPower = 0.0;
        double outputPower = 0.0;
        for (int block = 0; block < 500; ++block)
        {
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const double phase = juce::MathConstants<double>::twoPi * (block * blockSize + sample) / sampleRate;
                const double main = 0.1 * std::sin (1000.0 * phase);
                const double sidechainTone = std::sin (sidechainHz * phase);
                buffer.setSample (0, sample, main);
                buffer.setSample (1, sample, main);
                buffer.setSample (2, sample, leftAmplitude * sidechainTone);
                buffer.setSample (3, sample, rightAmplitude * sidechainTone);
                if (block >= 450)
                    inputPower += main * main;
            }
            processor->processBlock (buffer, midi);
            if (block >= 450)
                for (int sample = 0; sample < blockSize; ++sample)
                {
                    const double output = buffer.getSample (0, sample);
                    outputPower += output * output;
                }
        }
        return 10.0 * std::log10 (outputPower / inputPower);
    };
    require (std::abs (measure (6000.0) + 5.0) < 0.1, "Independent detector did not trigger the above cut");
    require (std::abs (measure (1000.0) - 4.0) < 0.1, "Off-detector signal did not use the below region");
    setBand ("dynx_rms", 1.0f);
    require (std::abs (measure (6000.0) + 5.0) < 0.1, "RMS detector did not trigger the above cut");
    setBand ("dynx_above_ratio", 0.0f);
    require (std::abs (measure (6000.0)) < 0.1, "Zero above ratio did not suppress modulation");
    setBand ("dyn_enabled", 0.0f);
    require (std::abs (measure (1000.0)) < 0.1, "Dynamic bypass applied the advanced below region");
    processor->setDetectorAuditionBand (0);
    const double inBandAudition = measure (6000.0);
    require (std::abs (inBandAudition - 20.0 * std::log10 (7.5)) < 0.1,
             "Detector audition did not route the selected sidechain");
    require (inBandAudition - measure (1000.0) > 30.0, "Detector audition was not frequency selective");
    processor->setDetectorAuditionBand (-1);
    require (std::abs (measure (1000.0)) < 0.1, "Disabling audition did not restore the main signal");

    setBand ("dyn_enabled", 1.0f);
    setBand ("dynx_above_ratio", 100.0f);
    setBand ("dynx_rms", 0.0f);
    setBand ("dynx_det_channel", 2.0f); // Left
    require (std::abs (measure (6000.0, 0.02, 0.75) - 4.0) < 0.1,
             "Detector ignored its Left channel routing");
    setBand ("dynx_rel_mix", 100.0f);
    require (std::abs (measure (6000.0, 0.02, 0.75) + 5.0) < 0.1,
             "Relative mode did not use the main-input reference");
    setBand ("dynx_rel_sc", 1.0f);
    setBand ("dynx_rel_channel", 3.0f); // Right
    require (std::abs (measure (6000.0, 0.02, 0.75) - 4.0) < 0.1,
             "Relative mode ignored its independent Right sidechain reference");
    setBand ("dynx_rel_filter", 1.0f);
    setBand ("dynx_rel_freq", 1000.0f);
    setBand ("dynx_rel_q", 18.0f);
    require (std::abs (measure (6000.0, 0.02, 0.75) + 5.0) < 0.1,
             "Reference filtering did not reject the 6 kHz sidechain tone");
    processor->releaseResources();
}

void verifyOnsetEnvelope()
{
    using Processor = ProQ3AudioProcessor;
    auto processor = std::make_unique<Processor>();
    processor->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    const auto setBand = [&] (const char* suffix, float value)
    {
        setParameter (*processor, Processor::getBandParamID (0, suffix), value);
    };
    setBand ("used", 1.0f);
    setBand ("enabled", 1.0f);
    setBand ("freq", 1000.0f);
    setBand ("dynx_enabled", 1.0f);
    setBand ("dyn_auto", 0.0f);
    setBand ("dyn_thresh", -24.0f);
    setBand ("dyn_ext_sc", 1.0f);
    setBand ("dynx_above_range", -6.0f);
    setBand ("dynx_below_range", 0.0f);

    constexpr double rate = 48000.0;
    constexpr int blockSize = 48;
    juce::AudioBuffer<double> audio (4, blockSize);
    juce::MidiBuffer midi;
    const auto measure = [&] (float onset)
    {
        setBand ("dynx_onset", onset);
        processor->prepareToPlay (rate, blockSize);
        double strongestAttack = 0.0;
        double tailGain = 0.0;
        double lateAttack = 0.0;
        for (int block = 0; block < 1600; ++block)
        {
            const bool active = (block >= 100 && block < 950) || block >= 1450;
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const double sine = std::sin (juce::MathConstants<double>::twoPi * sample / blockSize);
                audio.setSample (0, sample, 0.1 * sine);
                audio.setSample (1, sample, 0.1 * sine);
                audio.setSample (2, sample, active ? 0.8 * sine : 0.0);
                audio.setSample (3, sample, active ? 0.8 * sine : 0.0);
            }
            processor->processBlock (audio, midi);
            const double gain = processor->getBandDynamicGainDb (0);
            if (block >= 100 && block < 180)
                strongestAttack = std::min (strongestAttack, gain);
            if (block == 900)
                tailGain = gain;
            if (block >= 1450 && block < 1530)
                lateAttack = std::min (lateAttack, gain);
        }
        return std::array<double, 3> { strongestAttack, tailGain, lateAttack };
    };

    const auto baseline = measure (0.0f);
    const auto focused = measure (100.0f);
    require (baseline[1] < -5.9, "0% Onset altered steady-state dynamic processing");
    require (focused[0] < -4.0 && focused[2] < -4.0, "100% Onset failed to detect repeated attacks");
    require (std::abs (focused[1]) < 0.1, "100% Onset continued reducing the sustained signal");
    std::cout << "Onset baseline sustained " << baseline[1] << " dB; focused attack "
              << focused[0] << " dB; focused sustained " << focused[1] << " dB\n";
    processor->releaseResources();
}

void verifyExtendedSlotsAndLegacyState()
{
    auto processor = std::make_unique<ProQ3AudioProcessor>();
    const auto& parameters = processor->getParameters();
    std::unordered_set<juce::uint32> vst3Ids;
    for (auto* parameter : parameters)
    {
        const auto* ranged = dynamic_cast<const juce::RangedAudioParameter*> (parameter);
        require (ranged != nullptr, "Unmanaged plug-in parameter");
        // Matches the JUCE VST3 wrapper's default Studio One-compatible parameter IDs.
        const auto vst3Id = static_cast<juce::uint32> (ranged->getParameterID().hashCode()) & 0x7fffffffu;
        require (vst3Ids.insert (vst3Id).second, "Duplicate VST3 parameter ID");
    }
    const auto* firstGlobal = dynamic_cast<juce::RangedAudioParameter*> (parameters[24 * 14]);
    require (firstGlobal != nullptr && firstGlobal->getParameterID() == "global_output_gain",
             "Original global parameters were reordered");
    require (processor->apvts.getParameter ("band25_used") != nullptr,
             "New slot parameters were not registered");

    setParameter (*processor, "band24_gain", 2.5f);
    auto legacyState = processor->apvts.copyState();
    for (int i = legacyState.getNumChildren(); --i >= 0;)
    {
        const auto id = legacyState.getChild (i).getProperty ("id").toString();
        if (id.contains ("_dynx_") || (id.startsWith ("band") && id.substring (4, 6).getIntValue() >= 25))
            legacyState.removeChild (i, nullptr);
    }
    juce::MemoryBlock legacyBinary;
    juce::AudioProcessor::copyXmlToBinary (*legacyState.createXml(), legacyBinary);

    setParameter (*processor, "band01_used", 1.0f);
    for (int i = 1; i < 32; ++i)
        require (processor->activateFirstFreeBand (1100.0f, 1.0f, 1.0f,
                                                   ProQ3AudioProcessor::kShapeBell) == i,
                 "Could not activate all 32 bands in order");
    require (processor->activateFirstFreeBand (1000.0f, 0.0f, 1.0f,
                                               ProQ3AudioProcessor::kShapeBell) == -1,
             "Allocator accepted a band past the last slot");
    setParameter (*processor, "band01_dynx_enabled", 1.0f);
    setParameter (*processor, "band01_dynx_rel_mix", 75.0f);
    setParameter (*processor, "band01_dynx_onset", 50.0f);
    juce::MemoryBlock extendedBinary;
    processor->getStateInformation (extendedBinary);

    processor->setStateInformation (legacyBinary.getData(), static_cast<int> (legacyBinary.getSize()));
    require (! processor->getBandParameters (0).advanced, "Legacy state inherited advanced mode");
    require (*processor->apvts.getRawParameterValue ("band01_dynx_rel_mix") < 0.001f,
             "Legacy state inherited relative mix");
    require (processor->apvts.getRawParameterValue ("band01_dynx_onset")->load() < 0.001f,
             "Legacy state inherited onset mix");
    require (std::abs (processor->getBandParameters (23).gainDb - 2.5) < 0.001,
             "Legacy band gain was not restored");
    for (int band = 24; band < 32; ++band)
        require (! processor->getBandParameters (band).used,
                 "Legacy state inherited an active extended band");

    processor->setStateInformation (extendedBinary.getData(), static_cast<int> (extendedBinary.getSize()));
    require (processor->getBandParameters (0).advanced, "State lost advanced mode");
    require (std::abs (processor->getBandParameters (0).relativeMix - 75.0) < 0.001,
             "State lost relative mix");
    require (std::abs (processor->getBandParameters (0).onsetMix - 0.5) < 0.001, "State lost onset mix");
    require (processor->getBandParameters (31).used, "Extended state lost slot 32");
    require (std::abs (processor->getBandParameters (31).gainDb - 1.0) < 0.001,
             "Extended state lost slot 32 gain");
}

void verifyFactoryPresets()
{
    using Processor = ProQ3AudioProcessor;
    auto processor = std::make_unique<Processor>();
    setParameter (*processor, "band32_used", 1.0f);
    setParameter (*processor, "band01_dyn_ext_sc", 1.0f);
    setParameter (*processor, "global_output_gain", -2.0f);

    require (Processor::getFactoryPresetCount() >= 39, "Original preset collection is missing");
    const auto load = [&] (const juce::String& name)
    {
        for (int i = 0; i < Processor::getFactoryPresetCount(); ++i)
            if (Processor::getFactoryPresetName (i) == name)
            {
                processor->loadFactoryPreset (i);
                return;
            }
        require (false, "Preset missing from the combined collection");
    };
    load ("Dynamic De-Esser 6 kHz");
    auto band = processor->getBandParameters (0);
    require (band.used, "De-esser preset did not activate its band");
    if (std::abs (band.freqHz - 6000.0) >= 0.05 || std::abs (band.dynRangeDb + 6.0) >= 0.001)
        std::cerr << "De-esser loaded " << band.freqHz << " Hz at " << band.dynRangeDb << " dB\n";
    require (std::abs (band.freqHz - 6000.0) < 0.05, "De-esser preset loaded the wrong frequency");
    require (std::abs (band.dynRangeDb + 6.0) < 0.001, "De-esser preset loaded the wrong dynamic range");
    require (band.dynAutoThresh, "De-esser preset did not enable auto threshold");
    require (! band.dynExtSidechain, "De-esser preset did not reset external sidechain");
    require (! processor->getBandParameters (31).used, "Preset did not clear slot 32");
    require (std::abs (*processor->apvts.getRawParameterValue ("global_output_gain") + 2.0f) < 0.001f,
             "Band preset overwrote the output trim");

    load ("Flat Tilt Mastering");
    band = processor->getBandParameters (0);
    require (band.used && band.shape == Processor::kShapeFlatTilt && std::abs (band.gainDb - 1.5) < 0.001,
             "Mastering Tilt preset did not set its processing parameters");

    load ("Clean Slate");
    require (processor->getSelectedBandIndex() == -1, "Clear All Bands retained a selection");
    for (int i = 0; i < Processor::kMaxBands; ++i)
        require (! processor->getBandParameters (i).used, "Clear All Bands retained an active band");

    load ("Flat");
    band = processor->getBandParameters (0);
    require (band.used && band.shape == Processor::kShapeBell && std::abs (band.gainDb) < 0.001,
             "Flat preset did not restore a neutral Bell");
}

void benchmarkProcessor (int instanceCount, bool dynamic)
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 256;
    constexpr int timedBlocks = 500;
    juce::AudioBuffer<float> dry (4, blockSize);
    juce::AudioBuffer<float> audio (4, blockSize);
    dry.clear();
    for (int sample = 0; sample < blockSize; ++sample)
    {
        const auto sine = 0.2f * std::sin (juce::MathConstants<float>::twoPi * 5.0f
                                          * static_cast<float> (sample) / blockSize);
        dry.setSample (0, sample, sine);
        dry.setSample (1, sample, sine);
    }
    juce::MidiBuffer midi;
    std::vector<std::unique_ptr<ProQ3AudioProcessor>> processors;
    for (int index = 0; index < instanceCount; ++index)
    {
        auto processor = std::make_unique<ProQ3AudioProcessor>();
        setParameter (*processor, "band01_used", 0.0f);
        for (int band = 0; band < ProQ3AudioProcessor::kMaxBands; ++band)
        {
            const auto frequency = 240.0f + 55.0f * static_cast<float> (band);
            require (processor->activateFirstFreeBand (frequency, 0.5f, 1.0f,
                                                       ProQ3AudioProcessor::kShapeBell,
                                                       dynamic ? -3.0f : 0.0f) == band,
                     "Could not activate benchmark band");
        }
        processor->prepareToPlay (sampleRate, blockSize);
        processors.push_back (std::move (processor));
    }

    const auto runBlock = [&]
    {
        for (const auto& processor : processors)
        {
            for (int channel = 0; channel < 4; ++channel)
                audio.copyFrom (channel, 0, dry, channel, 0, blockSize);
            processor->processBlock (audio, midi);
        }
    };
    for (int i = 0; i < 100; ++i)
        runBlock();

    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < timedBlocks; ++i)
        runBlock();
    const auto elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();

    require (std::isfinite (audio.getSample (0, blockSize - 1)), "Invalid benchmark output");
    const auto deadlineMs = 1000.0 * blockSize / sampleRate;
    const auto blockMs = 1000.0 * elapsed / timedBlocks;
    std::cout << instanceCount << (dynamic ? " dynamic" : " static")
              << " instance(s), " << blockMs << " ms/block, "
              << blockMs / deadlineMs * 100.0 << "% of block period\n";
}

}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    try
    {
        if (argc == 2 && std::string_view (argv[1]) == "--benchmark")
        {
            for (const int instanceCount : { 1, 8 })
            {
                benchmarkProcessor (instanceCount, false);
                benchmarkProcessor (instanceCount, true);
            }
            return 0;
        }

        verifyExtendedSlotsAndLegacyState();
        verifyFactoryPresets();
        verifyDoublePathAndStateReset();
        verifyExternalSidechain();
        verifyAdvancedDynamics();
        verifyOnsetEnvelope();
        verifyTrackOverview();
        verifySplitEq();
        verifyCutFilters();
        verifyOutputWidth();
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
        std::cout << "140 format/rate/block/layout combinations and double-path, state, slot, preset and sidechain checks passed, including Track Overview and Split EQ\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
