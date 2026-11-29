#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
    constexpr int legacyBandCount = 24;
    constexpr double kPi = 3.1415926535897932384626433832795;

    ProQ3AudioProcessor::BiquadCoeffs makeDetectorBandpass (double hz, double q, double sampleRate) noexcept
    {
        const auto frequency = juce::jlimit (10.0, 0.495 * sampleRate, hz);
        const auto detectorQ = juce::jlimit (0.35, 12.0, q * 0.7071067811865475);
        const auto w0 = 2.0 * kPi * frequency / sampleRate;
        const auto alpha = std::sin (w0) / (2.0 * detectorQ);
        const auto invA0 = 1.0 / (1.0 + alpha);
        return { alpha * invA0, 0.0, -alpha * invA0, -2.0 * std::cos (w0) * invA0, (1.0 - alpha) * invA0 };
    }

    double filterDetectorSample (const ProQ3AudioProcessor::BiquadCoeffs& c,
                                 ProQ3AudioProcessor::BiquadState& state, double input) noexcept
    {
        const double output = c.b0 * input + state.z1L;
        state.z1L = c.b1 * input - c.a1 * output + state.z2L;
        state.z2L = c.b2 * input - c.a2 * output;
        return output;
    }

    double updateDetectorEnvelope (double sample, bool rms, double attack, double release, double& history) noexcept
    {
        const double level = rms ? sample * sample : std::abs (sample);
        const auto coefficient = level > history ? attack : release;
        history = coefficient * history + (1.0 - coefficient) * level;
        return history > (rms ? 1.0e-12 : 1.0e-6) ? (rms ? 10.0 : 20.0) * std::log10 (history) : -100.0;
    }

    // Número de seções de 2ª ordem em cascata de acordo com o Slope do Pro-Q 3
    // 0: 6 dB/oct, 1: 12 dB/oct, 2: 18, 3: 24, 4: 30, 5: 36, 6: 48, 7: 72, 8: 96, 9: Brickwall
    int getNumSectionsForSlopeIndex (int slopeIndex) noexcept
    {
        switch (slopeIndex)
        {
            case ProQ3AudioProcessor::kSlope6dB:       return 1;
            case ProQ3AudioProcessor::kSlope12dB:      return 1;
            case ProQ3AudioProcessor::kSlope18dB:      return 2;
            case ProQ3AudioProcessor::kSlope24dB:      return 2;
            case ProQ3AudioProcessor::kSlope30dB:      return 3;
            case ProQ3AudioProcessor::kSlope36dB:      return 3;
            case ProQ3AudioProcessor::kSlope48dB:      return 4;
            case ProQ3AudioProcessor::kSlope72dB:      return 6;
            case ProQ3AudioProcessor::kSlope96dB:      return 8;
            case ProQ3AudioProcessor::kSlopeBrickwall: return 8;
            default:                                   return 1;
        }
    }

    void designCut (const ProQ3AudioProcessor::BandParameters& parameters, double omega,
                    std::array<ProQ3AudioProcessor::BiquadCoeffs, ProQ3AudioProcessor::kMaxCascadedSections>& stages,
                    int& stageCount) noexcept
    {
        using P = ProQ3AudioProcessor;
        constexpr std::array<int, 10> orders { 1, 2, 3, 4, 5, 6, 8, 12, 16, 20 };
        const int index = juce::jlimit (0, static_cast<int> (orders.size()) - 1, parameters.slopeIndex);
        const int order = orders[static_cast<size_t> (index)];
        const bool highPass = parameters.shape == P::kShapeLowCut;
        const double t = std::tan (0.5 * omega);
        const double t2 = t * t;
        const double qScale = index == P::kSlopeBrickwall ? 1.0 : juce::jlimit (0.025, 40.0, parameters.q);

        stageCount = 0;
        if ((order & 1) != 0)
        {
            const double b0 = (highPass ? 1.0 : t) / (1.0 + t);
            stages[static_cast<size_t> (stageCount++)] = {
                b0, highPass ? -b0 : b0, 0.0, (t - 1.0) / (t + 1.0), 0.0
            };
        }

        // Lowest-Q pairs first keep the intermediate level down in the steeper cuts.
        for (int pair = order / 2 - 1; pair >= 0; --pair)
        {
            const double damping = 2.0 * std::sin (kPi * (2 * pair + 1) / (2.0 * order)) / qScale;
            const double a0 = 1.0 + damping * t + t2;
            const double b0 = (highPass ? 1.0 : t2) / a0;
            stages[static_cast<size_t> (stageCount++)] = {
                b0, (highPass ? -2.0 : 2.0) * b0, b0,
                2.0 * (t2 - 1.0) / a0, (1.0 - damping * t + t2) / a0
            };
        }
    }

}

ProQ3AudioProcessor::ProQ3AudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "ProQ3Parameters", createParameterLayout())
{
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto parameter = [this, i] (const char* suffix)
        {
            return apvts.getRawParameterValue (getBandParamID (i, suffix));
        };
        bandParameterValues[static_cast<size_t> (i)] = {
            parameter ("used"), parameter ("enabled"), parameter ("shape"),
            parameter ("freq"), parameter ("gain"), parameter ("q"),
            parameter ("slope"), parameter ("stereo"), parameter ("gain_q"),
            parameter ("dyn_range"), parameter ("dyn_enabled"), parameter ("dyn_auto"),
            parameter ("dyn_thresh"), parameter ("dyn_ext_sc"),
            parameter ("dynx_enabled"),
            parameter ("dynx_det_free"),
            parameter ("dynx_rms"),
            parameter ("dynx_det_freq"),
            parameter ("dynx_det_q"),
            parameter ("dynx_above_range"),
            parameter ("dynx_below_range"),
            parameter ("dynx_above_ratio"),
            parameter ("dynx_below_ratio"),
            parameter ("dynx_attack"),
            parameter ("dynx_release"),
            parameter ("dynx_knee"),
            parameter ("dynx_det_channel"),
            parameter ("dynx_rel_mix"),
            parameter ("dynx_rel_channel"),
            parameter ("dynx_rel_sc"),
            parameter ("dynx_rel_filter"),
            parameter ("dynx_rel_freq"),
            parameter ("dynx_rel_q"), parameter ("dynx_onset")
        };
        currentDynamicGainDb[static_cast<size_t> (i)].store (0.0f, std::memory_order_relaxed);
        currentDetectorLevelDb[static_cast<size_t> (i)].store (-100.0f, std::memory_order_relaxed);
    }

    stateA = apvts.copyState();
    stateB = stateA.createCopy();

    for (const auto& parameterState : stateA)
    {
        const auto id = parameterState.getProperty ("id").toString();
        if (id == "global_output_width" || id.contains ("_dynx_") || (id.startsWith ("band") && id.substring (4, 6).getIntValue() > legacyBandCount))
            newParameterDefaults.appendChild (parameterState.createCopy(), nullptr);
    }
}

ProQ3AudioProcessor::~ProQ3AudioProcessor() = default;

juce::String ProQ3AudioProcessor::getBandParamID (int bandIndex, const juce::String& suffix)
{
    return "band" + juce::String (bandIndex + 1).paddedLeft ('0', 2) + "_" + suffix;
}

bool ProQ3AudioProcessor::doesShapeSupportGain (int shape) noexcept
{
    // Manual Pro-Q 3 p. 11: "The gain knob sets the gain in dB... This setting is only used for Bell, Shelving and Tilt filter types."
    return (shape == kShapeBell
         || shape == kShapeLowShelf
         || shape == kShapeHighShelf
         || shape == kShapeTiltShelf
         || shape == kShapeFlatTilt);
}

bool ProQ3AudioProcessor::doesShapeSupportDynamics (int shape) noexcept
{
    // Manual Pro-Q 3 p. 11 & p. 13: "any of Pro-Q's bands (with Bell or Shelf shapes) can be made dynamic, at any slope"
    // "Note that this setting is only available for Bell and Shelving filter types" (Bell, Low Shelf, High Shelf, Tilt Shelf).
    return (shape == kShapeBell
         || shape == kShapeLowShelf
         || shape == kShapeHighShelf
         || shape == kShapeTiltShelf);
}

bool ProQ3AudioProcessor::doesShapeSupportQ (int shape, int slopeIndex) noexcept
{
    // Manual Pro-Q 3 p. 11: "The Q cannot be adjusted when a 6 dB/octave Notch is used" (e Flat Tilt usa inclinação plana em todo o espectro)
    if (shape == kShapeFlatTilt)
        return false;
    if (shape == kShapeNotch && slopeIndex == kSlope6dB)
        return false;
    if ((shape == kShapeLowCut || shape == kShapeHighCut) && (slopeIndex == kSlopeBrickwall || slopeIndex == kSlope6dB))
        return false;
    return true;
}

juce::StringArray ProQ3AudioProcessor::getDetectorChannels()
{
    return { "Follow band", "Stereo", "Left", "Right", "Mid", "Side" };
}

juce::AudioProcessorValueTreeState::ParameterLayout ProQ3AudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve (kMaxBands * 14 + 16);

    juce::NormalisableRange<float> freqRange (10.0f, 30000.0f,
        [] (float start, float end, float norm) -> float
        {
            return start * std::pow (end / start, norm);
        },
        [] (float start, float end, float val) -> float
        {
            return std::log (juce::jlimit (start, end, val) / start) / std::log (end / start);
        },
        [] (float start, float end, float val) -> float
        {
            return juce::jlimit (start, end, val);
        });

    juce::NormalisableRange<float> qRange (0.025f, 40.0f,
        [] (float start, float end, float norm) -> float
        {
            return start * std::pow (end / start, norm);
        },
        [] (float start, float end, float val) -> float
        {
            return std::log (juce::jlimit (start, end, val) / start) / std::log (end / start);
        },
        [] (float start, float end, float val) -> float
        {
            return juce::jlimit (start, end, val);
        });

    juce::NormalisableRange<float> gainRange (-30.0f, 30.0f, 0.01f);
    juce::NormalisableRange<float> dynRange  (-30.0f, 30.0f, 0.01f);
    juce::NormalisableRange<float> threshRange (-60.0f, 0.0f, 0.1f);

    const juce::StringArray shapeChoices {
        "Bell", "Low Shelf", "Low Cut", "High Shelf", "High Cut",
        "Notch", "Band Pass", "Tilt Shelf", "Flat Tilt"
    };

    const juce::StringArray slopeChoices {
        "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct",
        "30 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct",
        "96 dB/oct", "Brickwall"
    };

    const juce::StringArray stereoChoices {
        "Stereo", "Left", "Right", "Mid", "Side"
    };

    const std::array<float, legacyBandCount> defaultFreqs {
        1000.0f, 100.0f, 250.0f, 500.0f, 2000.0f, 4000.0f, 8000.0f, 12000.0f,
        50.0f,   80.0f,  160.0f, 320.0f, 640.0f,  1250.0f, 2500.0f, 5000.0f,
        10000.0f, 16000.0f, 40.0f, 125.0f, 800.0f, 1600.0f, 3150.0f, 6300.0f
    };

    const auto appendBand = [&] (int i)
    {
        const juce::String prefix = "Band " + juce::String (i + 1) + " ";
        const bool defaultUsed = (i == 0);

        // IDs originais preservados 100% intactos
        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { getBandParamID (i, "used"), 1 },
            prefix + "Used",
            defaultUsed));

        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { getBandParamID (i, "enabled"), 1 },
            prefix + "Enabled",
            true));

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { getBandParamID (i, "shape"), 1 },
            prefix + "Shape",
            shapeChoices,
            0)); // Bell padrão

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { getBandParamID (i, "freq"), 1 },
            prefix + "Frequency",
            freqRange,
            i < legacyBandCount ? defaultFreqs[static_cast<size_t> (i)] : 1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { getBandParamID (i, "gain"), 1 },
            prefix + "Gain",
            gainRange,
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { getBandParamID (i, "q"), 1 },
            prefix + "Q",
            qRange,
            1.0f));

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { getBandParamID (i, "slope"), 1 },
            prefix + "Slope",
            slopeChoices,
            1)); // 12 dB/oct padrão

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { getBandParamID (i, "stereo"), 1 },
            prefix + "Stereo Placement",
            stereoChoices,
            0)); // Stereo padrão

        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { getBandParamID (i, "gain_q"), 1 },
            prefix + "Gain-Q Interaction",
            false));

        // Novos parâmetros de EQ Dinâmico e Sidechain (Manual Pro-Q 3 p. 13-14)
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { getBandParamID (i, "dyn_range"), 1 },
            prefix + "Dynamic Range",
            dynRange,
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));

        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { getBandParamID (i, "dyn_enabled"), 1 },
            prefix + "Dynamics Enabled",
            true));

        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { getBandParamID (i, "dyn_auto"), 1 },
            prefix + "Dynamic Auto Threshold",
            true));

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { getBandParamID (i, "dyn_thresh"), 1 },
            prefix + "Dynamic Threshold",
            threshRange,
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));

        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { getBandParamID (i, "dyn_ext_sc"), 1 },
            prefix + "External Side Chain",
            false));
    };

    for (int i = 0; i < legacyBandCount; ++i)
        appendBand (i);

    // Controles globais da barra inferior
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "global_output_gain", 1 },
        "Output Level",
        juce::NormalisableRange<float> (-36.0f, 36.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "global_gain_scale", 1 },
        "Gain Scale",
        juce::NormalisableRange<float> (0.0f, 200.0f, 1.0f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "global_bypass", 1 },
        "Global Bypass",
        false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "global_phase_invert", 1 },
        "Phase Invert",
        false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "global_auto_gain", 1 },
        "Auto Gain",
        false));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "display_range", 1 },
        "Display Range",
        juce::StringArray { "3 dB", "6 dB", "12 dB", "30 dB" },
        2)); // 12 dB padrão

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "processing_mode", 1 },
        "Processing Mode",
        juce::StringArray { "Zero Latency", "Natural Phase", "Linear Phase" },
        0)); // Zero Latency padrão

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "analyzer_pre", 1 },
        "Analyzer Pre-EQ",
        true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "analyzer_post", 1 },
        "Analyzer Post-EQ",
        true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "analyzer_sc", 1 },
        "Analyzer External Sidechain",
        false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "piano_display", 1 },
        "Piano Display",
        false));

    // Append new band parameters after the original global parameters.
    for (int i = legacyBandCount; i < kMaxBands; ++i)
        appendBand (i);

    // Append dynamics controls after all existing host parameters.
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto prefix = "Band " + juce::String (i + 1) + " ";
        const auto addSwitch = [&] (const char* suffix, const char* name)
        {
            params.push_back (std::make_unique<juce::AudioParameterBool> (
                juce::ParameterID { getBandParamID (i, suffix), 2 }, prefix + name, false));
        };
        const auto addControl = [&] (const char* suffix, const char* name,
                                     juce::NormalisableRange<float> range, float initial, const char* unit)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { getBandParamID (i, suffix), 2 }, prefix + name, range, initial,
                juce::AudioParameterFloatAttributes().withLabel (unit)));
        };
        auto detectorRange = juce::NormalisableRange<float> (20.0f, 30000.0f, 0.1f);
        detectorRange.setSkewForCentre (1000.0f);
        addSwitch ("dynx_enabled", "Advanced Dynamics");
        addSwitch ("dynx_det_free", "Independent Detector");
        addSwitch ("dynx_rms", "RMS Detector");
        addControl ("dynx_det_freq", "Detector Frequency", detectorRange, 1000.0f, "Hz");
        addControl ("dynx_det_q", "Detector Q", { 0.025f, 40.0f, 0.001f }, 1.0f, "");
        addControl ("dynx_above_range", "Above Range", { -30.0f, 30.0f, 0.01f }, -6.0f, "dB");
        addControl ("dynx_below_range", "Below Range", { -30.0f, 30.0f, 0.01f }, 0.0f, "dB");
        addControl ("dynx_above_ratio", "Above Ratio", { 0.0f, 200.0f, 0.1f }, 100.0f, "%");
        addControl ("dynx_below_ratio", "Below Ratio", { 0.0f, 200.0f, 0.1f }, 100.0f, "%");
        addControl ("dynx_attack", "Attack", { 0.1f, 300.0f, 0.1f }, 10.0f, "ms");
        addControl ("dynx_release", "Release", { 1.0f, 2000.0f, 0.1f }, 100.0f, "ms");
        addControl ("dynx_knee", "Knee", { 0.0f, 24.0f, 0.01f }, 6.0f, "dB");
    }

    const auto channels = getDetectorChannels();
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto prefix = "Band " + juce::String (i + 1) + " ";
        const auto addRoute = [&] (const char* suffix, const char* name, int initial)
        {
            params.push_back (std::make_unique<juce::AudioParameterChoice> (
                juce::ParameterID { getBandParamID (i, suffix), 2 }, prefix + name, channels, initial));
        };
        const auto addSwitch = [&] (const char* suffix, const char* name)
        {
            params.push_back (std::make_unique<juce::AudioParameterBool> (
                juce::ParameterID { getBandParamID (i, suffix), 2 }, prefix + name, false));
        };
        const auto addControl = [&] (const char* suffix, const char* name,
                                     juce::NormalisableRange<float> range, float initial, const char* unit)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { getBandParamID (i, suffix), 2 }, prefix + name, range, initial,
                juce::AudioParameterFloatAttributes().withLabel (unit)));
        };

        addRoute ("dynx_det_channel", "Detector Channel", 0);
        addRoute ("dynx_rel_channel", "Reference Channel", 1);
        addSwitch ("dynx_rel_sc", "Reference Sidechain");
        addSwitch ("dynx_rel_filter", "Filter Reference");
        addControl ("dynx_rel_mix", "Relative Mix", { 0.0f, 100.0f, 0.1f }, 0.0f, "%");
        auto referenceFrequency = juce::NormalisableRange<float> (20.0f, 30000.0f, 0.1f);
        referenceFrequency.setSkewForCentre (1000.0f);
        addControl ("dynx_rel_freq", "Reference Frequency", referenceFrequency, 1000.0f, "Hz");
        addControl ("dynx_rel_q", "Reference Q", { 0.025f, 40.0f, 0.001f }, 1.0f, "");
    }

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "global_output_width", 3 }, "Output Width",
        juce::NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    for (int i = 0; i < kMaxBands; ++i)
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { getBandParamID (i, "dynx_onset"), 3 },
            "Band " + juce::String (i + 1) + " Onset",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));

    return { params.begin(), params.end() };
}

const juce::String ProQ3AudioProcessor::getName() const { return JucePlugin_Name; }
bool ProQ3AudioProcessor::acceptsMidi() const { return false; }
bool ProQ3AudioProcessor::producesMidi() const { return false; }
bool ProQ3AudioProcessor::isMidiEffect() const { return false; }
double ProQ3AudioProcessor::getTailLengthSeconds() const { return 0.0; }
int ProQ3AudioProcessor::getNumPrograms() { return 1; }
int ProQ3AudioProcessor::getCurrentProgram() { return 0; }
void ProQ3AudioProcessor::setCurrentProgram (int) {}
const juce::String ProQ3AudioProcessor::getProgramName (int) { return "Default"; }
void ProQ3AudioProcessor::changeProgramName (int, const juce::String&) {}

void ProQ3AudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate.store (sampleRate > 0.0 ? sampleRate : 44100.0, std::memory_order_relaxed);

    for (size_t i = 0; i < dspBands.size(); ++i)
        resetBandDsp (i);

    outputWidth.reset (currentSampleRate.load (std::memory_order_relaxed), 0.020);
    outputWidth.setCurrentAndTargetValue (0.01 * outputWidthValue->load (std::memory_order_relaxed));

    soloBandPassState.reset();
    auditionDetector.reset();
    lastAuditionBand = -1;
}

void ProQ3AudioProcessor::resetBandDsp (size_t bandIndex) noexcept
{
    auto& band = dspBands[bandIndex];
    for (auto& state : band.states)
        state.reset();

    band.dynState.reset();
    currentDynamicGainDb[bandIndex].store (0.0f, std::memory_order_relaxed);
    currentDetectorLevelDb[bandIndex].store (-100.0f, std::memory_order_relaxed);
}

void ProQ3AudioProcessor::releaseResources() {}

bool ProQ3AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainIn  = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != mainOut)
        return false;

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    // Barramento Sidechain opcional (pode estar desabilitado, mono ou estéreo no Studio One)
    if (layouts.inputBuses.size() > 1)
    {
        const auto scIn = layouts.getChannelSet (true, 1);
        if (! scIn.isDisabled()
            && scIn != juce::AudioChannelSet::mono()
            && scIn != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

ProQ3AudioProcessor::BandParameters ProQ3AudioProcessor::getBandParameters (int bandIndex) const noexcept
{
    BandParameters bp;
    if (bandIndex < 0 || bandIndex >= kMaxBands)
        return bp;

    const auto& values = bandParameterValues[static_cast<size_t> (bandIndex)];
    const auto getVal = [] (const std::atomic<float>* value, float fallback)
    {
        return value != nullptr ? value->load (std::memory_order_relaxed) : fallback;
    };

    bp.used           = getVal (values.used, 0.0f) >= 0.5f;
    bp.enabled        = getVal (values.enabled, 1.0f) >= 0.5f;
    bp.shape          = static_cast<int> (std::lround (getVal (values.shape, 0.0f)));
    bp.freqHz         = getVal (values.freqHz, 1000.0f);
    bp.gainDb         = getVal (values.gainDb, 0.0f);
    bp.q              = getVal (values.q, 1.0f);
    bp.slopeIndex     = static_cast<int> (std::lround (getVal (values.slopeIndex, 1.0f)));
    bp.stereoMode     = static_cast<int> (std::lround (getVal (values.stereoMode, 0.0f)));
    bp.gainQInter     = getVal (values.gainQInter, 0.0f) >= 0.5f;
    bp.dynRangeDb     = getVal (values.dynRangeDb, 0.0f);
    bp.dynEnabled     = getVal (values.dynEnabled, 1.0f) >= 0.5f;
    bp.dynAutoThresh  = getVal (values.dynAutoThresh, 1.0f) >= 0.5f;
    bp.dynThresholdDb = getVal (values.dynThresholdDb, -18.0f);
    bp.dynExtSidechain = getVal (values.dynExtSidechain, 0.0f) >= 0.5f;

    bp.advanced = getVal (values.advanced, 0.0f) >= 0.5f;
    if (bp.advanced)
    {
        bp.independentDetector = getVal (values.independentDetector, 0.0f) >= 0.5f;
        bp.rmsDetector = getVal (values.rmsDetector, 0.0f) >= 0.5f;
        bp.detectorHz = getVal (values.detectorHz, 1000.0f);
        bp.detectorQ = getVal (values.detectorQ, 1.0f);
        bp.aboveRange = getVal (values.aboveRange, -6.0f);
        bp.belowRange = getVal (values.belowRange, 0.0f);
        bp.aboveRatio = getVal (values.aboveRatio, 100.0f);
        bp.belowRatio = getVal (values.belowRatio, 100.0f);
        bp.attackMs = getVal (values.attackMs, 10.0f);
        bp.releaseMs = getVal (values.releaseMs, 100.0f);
        bp.kneeDb = getVal (values.kneeDb, 6.0f);
        bp.detectorChannel = static_cast<int> (getVal (values.detectorChannel, 0.0f));
        bp.relativeMix = getVal (values.relativeMix, 0.0f);
        bp.relativeChannel = static_cast<int> (getVal (values.relativeChannel, 1.0f));
        bp.relativeSidechain = getVal (values.relativeSidechain, 0.0f) >= 0.5f;
        bp.relativeFilter = getVal (values.relativeFilter, 0.0f) >= 0.5f;
        bp.relativeFrequency = getVal (values.relativeFrequency, 1000.0f);
        bp.relativeQ = getVal (values.relativeQ, 1.0f);
        bp.onsetMix = 0.01 * getVal (values.onsetMix, 0.0f);
    }
    return bp;
}

void ProQ3AudioProcessor::prepareBandDetector (const BandParameters& bp,
                                                BandDynamicState& state,
                                                double sampleRate) noexcept
{
    const bool independent = bp.advanced && bp.independentDetector;
    state.detectorBpCoeffs = makeDetectorBandpass (independent ? bp.detectorHz : bp.freqHz,
                                                   independent ? bp.detectorQ : bp.q, sampleRate);
    const bool relative = bp.advanced && bp.relativeMix > 0.0;
    if (relative != state.relativeWasActive)
    {
        state.relativeState.reset();
        state.relativeEnvelope = 0.0;
        state.relativeAutoReady = false;
        state.relativeWasActive = relative;
    }
    if (relative)
        state.relativeCoeffs = bp.relativeFilter ? makeDetectorBandpass (bp.relativeFrequency, bp.relativeQ, sampleRate)
                                                 : BiquadCoeffs {};

    const double freqScale = juce::jlimit (0.35, 2.5, std::sqrt (1000.0 / juce::jmax (20.0, bp.freqHz)));
    const double attackSec  = bp.advanced ? 0.001 * bp.attackMs : 0.0035 * freqScale;
    const double releaseSec = bp.advanced ? 0.001 * bp.releaseMs : 0.0550 * freqScale;

    state.attackCoeff = std::exp (-1.0 / juce::jmax (1.0, attackSec * sampleRate));
    state.releaseCoeff = std::exp (-1.0 / juce::jmax (1.0, releaseSec * sampleRate));

    const bool onset = bp.advanced && bp.onsetMix > 0.0;
    if (onset != state.onsetWasActive)
    {
        state.onsetFastLevel = 0.0;
        state.onsetSlowLevel = 0.0;
        state.onsetWasActive = onset;
    }
    if (onset)
    {
        state.onsetFastCoeff = std::exp (-1.0 / (0.003 * sampleRate));
        state.onsetSlowCoeff = std::exp (-1.0 / (0.080 * sampleRate));
    }

    state.autoReferenceCoeff = std::exp (-1.0 / juce::jmax (1.0, 0.35 * sampleRate));
}

double ProQ3AudioProcessor::processDynamicEnvelopeSample (const BandParameters& bp,
                                                          BandDynamicState& dynState,
                                                          double detectorInputSample,
                                                          double relativeInputSample) noexcept
{
    const double filtered = filterDetectorSample (dynState.detectorBpCoeffs, dynState.detectorBpState,
                                                   detectorInputSample);
    const auto attCoeff = dynState.attackCoeff;
    const auto relCoeff = dynState.releaseCoeff;
    const bool rms = bp.advanced && bp.rmsDetector;
    if (rms != dynState.tracksRms)
    {
        const auto convert = [rms] (double level) { return rms ? level * level : std::sqrt (level); };
        dynState.fastEnvLin = convert (dynState.fastEnvLin);
        dynState.relativeEnvelope = convert (dynState.relativeEnvelope);
        dynState.tracksRms = rms;
    }

    const double detectorDb = updateDetectorEnvelope (filtered, rms, attCoeff, relCoeff, dynState.fastEnvLin);
    const double slowCoeff = dynState.autoReferenceCoeff;
    const double absolute = std::abs (filtered);
    if (absolute > 1.0e-5)
        dynState.slowAutoRefLin = slowCoeff * dynState.slowAutoRefLin + (1.0 - slowCoeff) * absolute;

    double envDb = detectorDb;
    if (dynState.relativeWasActive)
    {
        const double reference = filterDetectorSample (dynState.relativeCoeffs, dynState.relativeState,
                                                        relativeInputSample);
        const double referenceDb = updateDetectorEnvelope (reference, rms, attCoeff, relCoeff,
                                                           dynState.relativeEnvelope);
        // Fade out normalization near digital silence and bound its boost when the reference is absent.
        const double audibility = juce::jlimit (0.0, 1.0, (detectorDb + 90.0) / 20.0);
        envDb -= audibility * (bp.relativeMix * 0.01) * juce::jmax (-60.0, referenceDb);
        if (audibility > 0.0)
        {
            dynState.relativeAutoLevelDb = dynState.relativeAutoReady
                                         ? slowCoeff * dynState.relativeAutoLevelDb + (1.0 - slowCoeff) * envDb
                                         : envDb;
            dynState.relativeAutoReady = true;
        }
    }
    if (dynState.onsetWasActive)
    {
        auto& fast = dynState.onsetFastLevel;
        auto& slow = dynState.onsetSlowLevel;
        fast += (1.0 - dynState.onsetFastCoeff) * (absolute - fast);
        slow += (1.0 - dynState.onsetSlowCoeff) * (absolute - slow);
        const double onsetPart = juce::jmax (0.0, fast - slow) / juce::jmax (1.0e-6, fast);
        const double emphasis = 1.0 - bp.onsetMix * (1.0 - onsetPart);
        envDb = juce::jmax (-100.0, envDb + 20.0 * std::log10 (juce::jmax (1.0e-5, emphasis)));
    }
    dynState.detectorLevelDb = envDb;

    // Se a forma não suporta dinâmica (ex: Flat Tilt, Low/High Cut, Notch, Band Pass),
    // ou se o botão de Bypass Dynamics estiver desligado, ou se a faixa dinâmica for 0 dB:
    // o ganho dinâmico aplicado pelo DSP é exatamente 0.0 dB (banda puramente estática)
    if (! doesShapeSupportDynamics (bp.shape) || ! bp.dynEnabled || (! bp.advanced && std::abs (bp.dynRangeDb) < 1.0e-4))
    {
        dynState.smoothedGainModDb *= 0.90;
        if (std::abs (dynState.smoothedGainModDb) < 1.0e-4)
            dynState.smoothedGainModDb = 0.0;
        return dynState.smoothedGainModDb;
    }

    // Determina o limiar efetivo em dB (Auto vs Manual)
    double effectiveThreshDb = bp.dynThresholdDb;
    if (bp.dynAutoThresh)
    {
        // No modo Auto Threshold (Manual p. 14: "the threshold is constantly adjusting to the level of the current, band-limited trigger signal"),
        // ancora o limiar 4.5 dB abaixo do nível médio recente (com piso em -48 dB)
        const double autoRefDb = (dynState.slowAutoRefLin > 1.0e-5)
                                    ? (20.0 * std::log10 (dynState.slowAutoRefLin))
                                    : -48.0;
        effectiveThreshDb = dynState.relativeWasActive && dynState.relativeAutoReady
                          ? juce::jlimit (-54.0, 48.0, dynState.relativeAutoLevelDb - 4.5)
                          : juce::jlimit (-54.0, -3.0, autoRefDb - 4.5);
    }

    const double overDb = envDb - effectiveThreshDb;
    double targetModDb;
    if (bp.advanced)
    {
        const auto applyRegion = [knee = bp.kneeDb] (double distance, double range, double ratio)
        {
            const double halfKnee = knee * 0.5;
            double amount = juce::jmax (0.0, distance);
            if (knee > 0.0 && distance > -halfKnee && distance < halfKnee)
            {
                const double offset = distance + halfKnee;
                amount = offset * offset / (2.0 * knee);
            }

            return std::copysign (juce::jmin (std::abs (range), amount * (ratio * 0.01)), range);
        };
        targetModDb = applyRegion (overDb, bp.aboveRange, bp.aboveRatio)
                    + applyRegion (-overDb, bp.belowRange, bp.belowRatio);
    }
    else
    {
        // Soft knee de 6 dB (Manual p. 14: "a soft knee is used internally by the dynamic EQ algorithm, so it can start triggering a little bit below the selected threshold value")
        const double kneeWidthDb = 6.0;
        const double fullRangeSpanDb = 12.0; // 12 dB acima do limiar atinge ~100% da faixa dinâmica configurada

        double normTrigger = 0.0;
        if (overDb <= -0.5 * kneeWidthDb)
        {
            normTrigger = 0.0;
        }
        else if (overDb < 0.5 * kneeWidthDb)
        {
            const double t = (overDb + 0.5 * kneeWidthDb) / kneeWidthDb;
            const double softDb = 0.5 * kneeWidthDb * t * t;
            normTrigger = softDb / fullRangeSpanDb;
        }
        else
        {
            normTrigger = overDb / fullRangeSpanDb;
        }

        // Saturação suave assintótica em [0.0, 1.0] para preservar naturalidade musical
        normTrigger = juce::jlimit (0.0, 1.0, normTrigger / (1.0 + 0.35 * juce::jmax (0.0, normTrigger - 0.65)));

        targetModDb = bp.dynRangeDb * normTrigger;
    }
    const double modSmooth = (std::abs (targetModDb) > std::abs (dynState.smoothedGainModDb)) ? attCoeff : relCoeff;
    dynState.smoothedGainModDb = modSmooth * dynState.smoothedGainModDb + (1.0 - modSmooth) * targetModDb;

    return dynState.smoothedGainModDb;
}

void ProQ3AudioProcessor::computeFilterCascadeCoeffs (const BandParameters& params,
                                                      double sampleRate,
                                                      double gainScale,
                                                      double dynamicGainOffsetDb,
                                                      std::array<BiquadCoeffs, kMaxCascadedSections>& outCoeffs,
                                                      int& outNumSections) noexcept
{
    outNumSections = getNumSectionsForSlopeIndex (params.slopeIndex);
    for (auto& c : outCoeffs)
        c = BiquadCoeffs {};

    if (! params.used || ! params.enabled || sampleRate <= 0.0)
        return;

    const double nyquist = 0.498 * sampleRate;
    const double f0 = juce::jlimit (10.0, nyquist, params.freqHz);
    const double w0 = 2.0 * kPi * f0 / sampleRate;
    if (params.shape == kShapeLowCut || params.shape == kShapeHighCut)
    {
        designCut (params, w0, outCoeffs, outNumSections);
        return;
    }

    const double cosW0 = std::cos (w0);
    const double sinW0 = std::sin (w0);

    // Compensação de cramping perto de Nyquist (Pro-Q 3 Zero Latency analog magnitude matching)
    const double nyquistRatio = f0 / (0.5 * sampleRate);
    const double crampComp = 1.0 / std::sqrt (juce::jmax (0.15, 1.0 - 0.65 * nyquistRatio * nyquistRatio));

    // Q=1.0 no Pro-Q 3 corresponde a 1/sqrt(2) = 0.70710678 (Manual p. 11)
    double effectiveQ = juce::jlimit (0.025, 40.0, params.q) * 0.7071067811865475;

    // Soma o ganho estático escalado por Gain Scale ao ganho dinâmico instantâneo (se o tipo suportar dinâmica)
    const double staticGainDb = doesShapeSupportGain (params.shape) ? (params.gainDb * gainScale) : 0.0;
    const double dynGainDb    = (doesShapeSupportDynamics (params.shape) && params.dynEnabled) ? dynamicGainOffsetDb : 0.0;
    const double totalGainDb  = juce::jlimit (-45.0, 45.0, staticGainDb + dynGainDb);

    // Gain-Q interaction (Manual p. 11: afeta Bell)
    if (params.gainQInter && params.shape == kShapeBell)
    {
        const double gainFactor = 1.0 + 0.035 * std::abs (totalGainDb);
        effectiveQ = juce::jlimit (0.018, 40.0, effectiveQ * gainFactor);
    }

    if (params.slopeIndex == kSlope6dB)
        effectiveQ *= 0.55;
    else if (params.slopeIndex == kSlopeBrickwall)
        effectiveQ = juce::jmax (effectiveQ, 1.25);

    const double qComp = effectiveQ * crampComp;
    BiquadCoeffs section;

    switch (params.shape)
    {
        case kShapeBell:
        {
            if (std::abs (totalGainDb) < 1.0e-5)
                return;
            const double sectionGainDb = totalGainDb / static_cast<double> (outNumSections);
            const double A = std::pow (10.0, sectionGainDb / 40.0);
            const double alpha = sinW0 / (2.0 * qComp);

            const double b0 = 1.0 + alpha * A;
            const double b1 = -2.0 * cosW0;
            const double b2 = 1.0 - alpha * A;
            const double a0 = 1.0 + alpha / A;
            const double a1 = -2.0 * cosW0;
            const double a2 = 1.0 - alpha / A;
            const double invA0 = 1.0 / a0;

            section.b0 = b0 * invA0;
            section.b1 = b1 * invA0;
            section.b2 = b2 * invA0;
            section.a1 = a1 * invA0;
            section.a2 = a2 * invA0;
            break;
        }

        case kShapeLowShelf:
        {
            if (std::abs (totalGainDb) < 1.0e-5)
                return;
            const double sectionGainDb = totalGainDb / static_cast<double> (outNumSections);
            const double A = std::pow (10.0, sectionGainDb / 40.0);
            const double sqrtA = std::sqrt (A);
            const double alpha = sinW0 / (2.0 * qComp);

            const double b0 =      A * ((A + 1.0) - (A - 1.0) * cosW0 + 2.0 * sqrtA * alpha);
            const double b1 =  2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
            const double b2 =      A * ((A + 1.0) - (A - 1.0) * cosW0 - 2.0 * sqrtA * alpha);
            const double a0 =           (A + 1.0) + (A - 1.0) * cosW0 + 2.0 * sqrtA * alpha;
            const double a1 = -2.0 *     ((A - 1.0) + (A + 1.0) * cosW0);
            const double a2 =           (A + 1.0) + (A - 1.0) * cosW0 - 2.0 * sqrtA * alpha;
            const double invA0 = 1.0 / a0;

            section.b0 = b0 * invA0;
            section.b1 = b1 * invA0;
            section.b2 = b2 * invA0;
            section.a1 = a1 * invA0;
            section.a2 = a2 * invA0;
            break;
        }

        case kShapeHighShelf:
        {
            if (std::abs (totalGainDb) < 1.0e-5)
                return;
            const double sectionGainDb = totalGainDb / static_cast<double> (outNumSections);
            const double A = std::pow (10.0, sectionGainDb / 40.0);
            const double sqrtA = std::sqrt (A);
            const double alpha = sinW0 / (2.0 * qComp);

            const double b0 =      A * ((A + 1.0) + (A - 1.0) * cosW0 + 2.0 * sqrtA * alpha);
            const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
            const double b2 =      A * ((A + 1.0) + (A - 1.0) * cosW0 - 2.0 * sqrtA * alpha);
            const double a0 =           (A + 1.0) - (A - 1.0) * cosW0 + 2.0 * sqrtA * alpha;
            const double a1 =  2.0 *     ((A - 1.0) - (A + 1.0) * cosW0);
            const double a2 =           (A + 1.0) - (A - 1.0) * cosW0 - 2.0 * sqrtA * alpha;
            const double invA0 = 1.0 / a0;

            section.b0 = b0 * invA0;
            section.b1 = b1 * invA0;
            section.b2 = b2 * invA0;
            section.a1 = a1 * invA0;
            section.a2 = a2 * invA0;
            break;
        }

        case kShapeNotch:
        {
            const double alpha = sinW0 / (2.0 * qComp);
            const double b0 =  1.0;
            const double b1 = -2.0 * cosW0;
            const double b2 =  1.0;
            const double a0 =  1.0 + alpha;
            const double a1 = -2.0 * cosW0;
            const double a2 =  1.0 - alpha;
            const double invA0 = 1.0 / a0;

            section.b0 = b0 * invA0;
            section.b1 = b1 * invA0;
            section.b2 = b2 * invA0;
            section.a1 = a1 * invA0;
            section.a2 = a2 * invA0;
            break;
        }

        case kShapeBandPass:
        {
            const double alpha = sinW0 / (2.0 * qComp);
            const double b0 =  alpha;
            const double b1 =  0.0;
            const double b2 = -alpha;
            const double a0 =  1.0 + alpha;
            const double a1 = -2.0 * cosW0;
            const double a2 =  1.0 - alpha;
            const double invA0 = 1.0 / a0;

            section.b0 = b0 * invA0;
            section.b1 = b1 * invA0;
            section.b2 = b2 * invA0;
            section.a1 = a1 * invA0;
            section.a2 = a2 * invA0;
            break;
        }

        case kShapeTiltShelf:
        case kShapeFlatTilt:
        {
            // Tilt Shelf inclina graves e agudos simetricamente em torno de f0;
            // Flat Tilt usa Q ultralargo fixo (0.28) para uma inclinação linear em todo o espectro audível (Manual p. 1 & p. 11)
            if (std::abs (totalGainDb) < 1.0e-5)
                return;
            const double tiltQ = (params.shape == kShapeFlatTilt) ? 0.28 : qComp;
            const double sectionGainDb = totalGainDb / static_cast<double> (outNumSections);
            const double A = std::pow (10.0, sectionGainDb / 20.0); // Metade para baixo em LF, metade para cima em HF
            const double sqrtA = std::sqrt (A);
            const double alpha = sinW0 / (2.0 * tiltQ);

            const double b0 =      sqrtA * ((A + 1.0) + (A - 1.0) * cosW0 + 2.0 * sqrtA * alpha);
            const double b1 = -2.0 * sqrtA * ((A - 1.0) + (A + 1.0) * cosW0);
            const double b2 =      sqrtA * ((A + 1.0) + (A - 1.0) * cosW0 - 2.0 * sqrtA * alpha);
            const double a0 =     (1.0 / sqrtA) * (A * ((A + 1.0) - (A - 1.0) * cosW0 + 2.0 * sqrtA * alpha));
            const double a1 =  2.0 * (1.0 / sqrtA) * (A * ((A - 1.0) - (A + 1.0) * cosW0));
            const double a2 =     (1.0 / sqrtA) * (A * ((A + 1.0) - (A - 1.0) * cosW0 - 2.0 * sqrtA * alpha));
            const double invA0 = 1.0 / a0;

            section.b0 = b0 * invA0;
            section.b1 = b1 * invA0;
            section.b2 = b2 * invA0;
            section.a1 = a1 * invA0;
            section.a2 = a2 * invA0;
            break;
        }

        default:
            break;
    }

    for (int s = 0; s < outNumSections; ++s)
        outCoeffs[static_cast<size_t> (s)] = section;
}

void ProQ3AudioProcessor::updateSoloFilter (double sr) noexcept
{
    const double f0 = juce::jlimit (10.0, 0.495 * sr, static_cast<double> (soloFrequencyHz.load (std::memory_order_relaxed)));
    const double q  = juce::jlimit (0.1, 40.0, static_cast<double> (soloBandwidthQ.load (std::memory_order_relaxed)));
    const double w0 = 2.0 * kPi * f0 / sr;
    const double alpha = std::sin (w0) / (2.0 * q);
    const double invA0 = 1.0 / (1.0 + alpha);

    soloBandPassCoeffs.b0 =  alpha * invA0;
    soloBandPassCoeffs.b1 =  0.0;
    soloBandPassCoeffs.b2 = -alpha * invA0;
    soloBandPassCoeffs.a1 = (-2.0 * std::cos (w0)) * invA0;
    soloBandPassCoeffs.a2 = (1.0 - alpha) * invA0;
}

ProQ3AudioProcessor::BandResponse ProQ3AudioProcessor::makeBandResponse (BandParameters parameters,
                                                                       double dynamicGainDb) const noexcept
{
    BandResponse response;
    if (! parameters.used)
        return response;

    response.sampleRate = currentSampleRate.load (std::memory_order_relaxed);
    response.repeatedSections = parameters.shape != kShapeLowCut && parameters.shape != kShapeHighCut;
    const double gainScale = apvts.getRawParameterValue ("global_gain_scale")->load (std::memory_order_relaxed) * 0.01;
    parameters.enabled = true;
    computeFilterCascadeCoeffs (parameters, response.sampleRate, gainScale, dynamicGainDb,
                                response.coefficients, response.sections);
    return response;
}

double ProQ3AudioProcessor::BandResponse::magnitudeDbAtFrequency (double freqHz) const noexcept
{
    if (sections == 0)
        return 0.0;

    const double sr = sampleRate;
    const double clampedFreq = juce::jlimit (10.0, 0.498 * sr, freqHz);
    const double w = 2.0 * kPi * clampedFreq / sr;

    const std::complex<double> z1 (std::cos (-w), std::sin (-w));
    const auto z2 = z1 * z1;

    double magnitude = 1.0;
    const int distinctSections = repeatedSections ? 1 : sections;
    for (int i = 0; i < distinctSections; ++i)
    {
        const auto& c = coefficients[static_cast<size_t> (i)];
        const std::complex<double> num = c.b0 + c.b1 * z1 + c.b2 * z2;
        const std::complex<double> den = 1.0 + c.a1 * z1 + c.a2 * z2;
        magnitude *= std::abs (num / den);
    }
    const double db = 20.0 * std::log10 (juce::jmax (1.0e-30, magnitude));
    return juce::jmax (-120.0, repeatedSections ? sections * db : db);
}

double ProQ3AudioProcessor::getBandMagnitudeDbAtFrequency (int bandIndex, double freqHz, bool includeDynamicGain) const noexcept
{
    if (bandIndex < 0 || bandIndex >= kMaxBands)
        return 0.0;

    return makeBandResponse (getBandParameters (bandIndex),
                             includeDynamicGain ? getBandDynamicGainDb (bandIndex) : 0.0f)
        .magnitudeDbAtFrequency (freqHz);
}

double ProQ3AudioProcessor::getTotalMagnitudeDbAtFrequency (double freqHz, bool includeDynamicGain) const noexcept
{
    double totalDb = 0.0;
    for (int i = 0; i < kMaxBands; ++i)
    {
        const BandParameters bp = getBandParameters (i);
        if (! bp.used || ! bp.enabled)
            continue;
        totalDb += getBandMagnitudeDbAtFrequency (i, freqHz, includeDynamicGain);
    }
    return totalDb;
}

double ProQ3AudioProcessor::getChannelMagnitudeDbAtFrequency (double freqHz, int targetStereoMode, bool includeDynamicGain) const noexcept
{
    double totalDb = 0.0;
    for (int i = 0; i < kMaxBands; ++i)
    {
        const BandParameters bp = getBandParameters (i);
        if (! bp.used || ! bp.enabled)
            continue;
        if (bp.stereoMode == 0 || bp.stereoMode == targetStereoMode)
            totalDb += getBandMagnitudeDbAtFrequency (i, freqHz, includeDynamicGain);
    }
    return totalDb;
}

void ProQ3AudioProcessor::loadFactoryPreset (FactoryPreset preset)
{
    const auto presetIndex = static_cast<int> (preset);
    if (! juce::isPositiveAndBelow (presetIndex, static_cast<int> (FactoryPreset::count)))
        return;

    undoManager.beginNewTransaction ("Load Preset");
    for (int i = 0; i < kMaxBands; ++i)
        if (getBandParameters (i).used)
            apvts.getParameter (getBandParamID (i, "used"))->setValueNotifyingHost (0.0f);

    switch (preset)
    {
        case FactoryPreset::flat:
            activateFirstFreeBand (1000.0f, 0.0f, 1.0f, kShapeBell);
            break;
        case FactoryPreset::deEsser:
            activateFirstFreeBand (6000.0f, 0.0f, 3.0f, kShapeBell, -6.0f);
            break;
        case FactoryPreset::masteringTilt:
            activateFirstFreeBand (1000.0f, 1.5f, 1.0f, kShapeFlatTilt);
            break;
        case FactoryPreset::empty:
            setSelectedBandIndex (-1);
            break;
        case FactoryPreset::count:
            break;
    }

    stateResetPending.store (true, std::memory_order_release);
}

int ProQ3AudioProcessor::activateFirstFreeBand (float freqHz, float gainDb, float qValue, int shape, float dynRangeDb)
{
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto bp = getBandParameters (i);
        if (! bp.used)
        {
            undoManager.beginNewTransaction ("Create EQ Band " + juce::String (i + 1));

            auto setParam = [this] (const juce::String& id, float plainValue)
            {
                if (auto* p = apvts.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
            };

            setParam (getBandParamID (i, "enabled"), 1.0f);
            setParam (getBandParamID (i, "shape"), static_cast<float> (juce::jlimit (0, 8, shape)));
            setParam (getBandParamID (i, "freq"), juce::jlimit (10.0f, 30000.0f, freqHz));
            setParam (getBandParamID (i, "gain"), juce::jlimit (-30.0f, 30.0f, gainDb));
            setParam (getBandParamID (i, "q"), juce::jlimit (0.025f, 40.0f, qValue));
            setParam (getBandParamID (i, "slope"), 1.0f); // 12 dB/oct
            setParam (getBandParamID (i, "stereo"), 0.0f);
            setParam (getBandParamID (i, "dyn_range"), juce::jlimit (-30.0f, 30.0f, dynRangeDb));
            setParam (getBandParamID (i, "dyn_enabled"), 1.0f);
            setParam (getBandParamID (i, "dyn_auto"), 1.0f);
            setParam (getBandParamID (i, "gain_q"), 0.0f);
            setParam (getBandParamID (i, "dyn_thresh"), -18.0f);
            setParam (getBandParamID (i, "dyn_ext_sc"), 0.0f);
            for (const auto& child : newParameterDefaults)
            {
                const auto id = child.getProperty ("id").toString();
                if (id.startsWith (getBandParamID (i, "dynx_")))
                    if (auto* param = apvts.getParameter (id))
                        param->setValueNotifyingHost (param->getDefaultValue());
            }
            bandResetPending[static_cast<size_t> (i)].store (true, std::memory_order_release);
            setParam (getBandParamID (i, "used"), 1.0f);

            setSelectedBandIndex (i);
            return i;
        }
    }
    return -1;
}

void ProQ3AudioProcessor::deactivateBand (int bandIndex)
{
    if (bandIndex < 0 || bandIndex >= kMaxBands)
        return;

    undoManager.beginNewTransaction ("Delete EQ Band " + juce::String (bandIndex + 1));

    auto setParam = [this] (const juce::String& id, float plainValue)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
    };

    setParam (getBandParamID (bandIndex, "used"), 0.0f);
    setParam (getBandParamID (bandIndex, "gain"), 0.0f);
    setParam (getBandParamID (bandIndex, "dyn_range"), 0.0f);

    bandResetPending[static_cast<size_t> (bandIndex)].store (true, std::memory_order_release);

    int nextSel = -1;
    for (int i = 0; i < kMaxBands; ++i)
    {
        if (i != bandIndex && getBandParameters (i).used)
        {
            nextSel = i;
            break;
        }
    }
    setSelectedBandIndex (nextSel);
}

void ProQ3AudioProcessor::setSoloBandIndex (int idx, float soloFreqHz, float soloQ) noexcept
{
    soloFrequencyHz.store (soloFreqHz, std::memory_order_relaxed);
    soloBandwidthQ.store (soloQ, std::memory_order_relaxed);
    soloBandIndex.store (idx, std::memory_order_relaxed);
}

void ProQ3AudioProcessor::toggleABState()
{
    if (! currentIsB)
    {
        stateA = apvts.copyState();
        apvts.replaceState (stateB.createCopy());
        currentIsB = true;
        stateResetPending.store (true, std::memory_order_release);
    }
    else
    {
        stateB = apvts.copyState();
        apvts.replaceState (stateA.createCopy());
        currentIsB = false;
        stateResetPending.store (true, std::memory_order_release);
    }
}

void ProQ3AudioProcessor::copyActiveToInactiveState()
{
    if (! currentIsB)
        stateB = apvts.copyState();
    else
        stateA = apvts.copyState();
}

void ProQ3AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    processAudio (buffer);
}

void ProQ3AudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&)
{
    processAudio (buffer);
}

template <typename Sample>
void ProQ3AudioProcessor::processAudio (juce::AudioBuffer<Sample>& buffer)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainBus = getBusBuffer (buffer, true, 0);
    const int numMainChannels = mainBus.getNumChannels();
    const int numSamples      = buffer.getNumSamples();

    if (numSamples <= 0 || numMainChannels <= 0)
        return;

    const double sr = currentSampleRate.load (std::memory_order_relaxed);
    const double gainScale = static_cast<double> (gainScaleValue->load (std::memory_order_relaxed)) * 0.01;
    const bool globalBypass = bypassValue->load (std::memory_order_relaxed) >= 0.5f;
    const bool phaseInvert  = phaseInvertValue->load (std::memory_order_relaxed) >= 0.5f;
    const bool autoGain     = autoGainValue->load (std::memory_order_relaxed) >= 0.5f;
    const float outGainDb   = outputGainValue->load (std::memory_order_relaxed);

    Sample* leftChannel  = mainBus.getWritePointer (0);
    Sample* rightChannel = (numMainChannels > 1) ? mainBus.getWritePointer (1) : nullptr;

    // Barramento auxiliar External Side Chain (Bus 1)
    const Sample* scLeft  = nullptr;
    const Sample* scRight = nullptr;
    if (getBusCount (true) > 1)
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        if (scBus.getNumChannels() > 0)
        {
            scLeft  = scBus.getReadPointer (0);
            scRight = (scBus.getNumChannels() > 1) ? scBus.getReadPointer (1) : scLeft;
        }
    }

    // Captura de sinal Pre-EQ e Sidechain para o Spectrum Analyzer
    for (int s = 0; s < numSamples; ++s)
    {
        const auto monoPre = (rightChannel != nullptr) ? 0.5f * (leftChannel[s] + rightChannel[s]) : leftChannel[s];
        preFftFifo.pushSample (static_cast<float> (monoPre));

        if (scLeft != nullptr)
        {
            const auto monoSc = (scRight != nullptr) ? 0.5f * (scLeft[s] + scRight[s]) : scLeft[s];
            sidechainFftFifo.pushSample (static_cast<float> (monoSc));
        }
    }

    const bool resetState = stateResetPending.exchange (false, std::memory_order_acquire);
    for (size_t i = 0; i < dspBands.size(); ++i)
    {
        const bool resetBand = bandResetPending[i].load (std::memory_order_relaxed)
                            && bandResetPending[i].exchange (false, std::memory_order_acquire);
        if (resetState || resetBand)
            resetBandDsp (i);
    }

    if (resetState)
        soloBandPassState.reset();

    const auto detectorInput = [=] (const BandParameters& bp, int channel, bool useExternal, int sample)
    {
        const int route = channel > 0 ? channel - 1 : (useExternal ? 0 : bp.stereoMode);
        const double left = static_cast<double> (useExternal ? scLeft[sample] : leftChannel[sample]);
        const auto* rightSource = useExternal ? scRight : rightChannel;
        if (rightSource == nullptr)
            return channel > 0 && route == 4 ? 0.0 : left;
        if (route == 1)
            return left;

        const double right = static_cast<double> (rightSource[sample]);
        if (route == 2)
            return right;

        return 0.5 * (left + (route == 4 ? -right : right));
    };

    const int auditionBand = detectorAuditionBand.load (std::memory_order_relaxed);
    const bool auditionSelected = ! globalBypass && juce::isPositiveAndBelow (auditionBand, kMaxBands);
    const auto auditionParameters = auditionSelected ? getBandParameters (auditionBand) : BandParameters {};
    const bool audition = auditionSelected && auditionParameters.used
                        && auditionParameters.advanced && doesShapeSupportDynamics (auditionParameters.shape);
    const int activeAuditionBand = audition ? auditionBand : -1;
    if (activeAuditionBand != lastAuditionBand || resetState)
    {
        auditionDetector.reset();
        lastAuditionBand = activeAuditionBand;
    }

    if (audition)
    {
        prepareBandDetector (auditionParameters, auditionDetector, sr);
        const auto& coeffs = auditionDetector.detectorBpCoeffs;
        auto& filterState = auditionDetector.detectorBpState;
        const bool external = auditionParameters.dynExtSidechain && scLeft != nullptr;
        for (int sample = 0; sample < numSamples; ++sample)
        {
            const double input = detectorInput (auditionParameters, auditionParameters.detectorChannel,
                                                external, sample);
            const double filtered = filterDetectorSample (coeffs, filterState, input);
            leftChannel[sample] = static_cast<Sample> (filtered);
            if (rightChannel != nullptr)
                rightChannel[sample] = static_cast<Sample> (filtered);
        }
    }
    else if (! globalBypass)
    {
        const int activeSolo = soloBandIndex.load (std::memory_order_relaxed);

        if (activeSolo >= 0 && activeSolo < kMaxBands)
        {
            updateSoloFilter (sr);
            const auto& c = soloBandPassCoeffs;
            auto& st = soloBandPassState;

            for (int s = 0; s < numSamples; ++s)
            {
                const double xL = static_cast<double> (leftChannel[s]);
                const double yL = c.b0 * xL + st.z1L;
                st.z1L = c.b1 * xL - c.a1 * yL + st.z2L;
                st.z2L = c.b2 * xL - c.a2 * yL;
                leftChannel[s] = static_cast<Sample> (yL);

                if (rightChannel != nullptr)
                {
                    const double xR = static_cast<double> (rightChannel[s]);
                    const double yR = c.b0 * xR + st.z1R;
                    st.z1R = c.b1 * xR - c.a1 * yR + st.z2R;
                    st.z2R = c.b2 * xR - c.a2 * yR;
                    rightChannel[s] = static_cast<Sample> (yR);
                }
            }
        }
        else
        {
            // Processamento das bandas (com EQ Dinâmico e Sidechain interno/externo)
            for (int b = 0; b < kMaxBands; ++b)
            {
                const BandParameters bp = getBandParameters (b);
                auto& chain = dspBands[static_cast<size_t> (b)];

                if (! bp.used || ! bp.enabled)
                {
                    currentDynamicGainDb[static_cast<size_t> (b)].store (0.0f, std::memory_order_relaxed);
                    currentDetectorLevelDb[static_cast<size_t> (b)].store (-100.0f, std::memory_order_relaxed);
                    continue;
                }

                const bool hasDynamicRange = doesShapeSupportDynamics (bp.shape)
                                          && (bp.advanced || std::abs (bp.dynRangeDb) > 1.0e-4);
                double lastModDb = 0.0;

                // Se a banda tem alcance dinâmico configurado (ou se está no modo manual monitorando o detector),
                // roda o detector sample-a-sample sobre a fonte selecionada (Main Input ou External Sidechain)
                if (hasDynamicRange || ! bp.dynAutoThresh)
                {
                    prepareBandDetector (bp, chain.dynState, sr);

                    // Legacy mode ties external sidechain to manual threshold.
                    const bool useExtSc = (bp.advanced || ! bp.dynAutoThresh) && bp.dynExtSidechain && (scLeft != nullptr);

                    const bool relativeExternal = bp.relativeSidechain && scLeft != nullptr;

                    for (int s = 0; s < numSamples; ++s)
                    {
                        const double reference = chain.dynState.relativeWasActive
                            ? detectorInput (bp, bp.relativeChannel, relativeExternal, s) : 0.0;
                        lastModDb = processDynamicEnvelopeSample (bp, chain.dynState,
                            detectorInput (bp, bp.detectorChannel, useExtSc, s), reference);

                        // Atualiza coeficientes do filtro a cada 16 amostras para transições dinâmicas livres de zipper noise
                        if ((s & 15) == 0)
                            computeFilterCascadeCoeffs (bp, sr, gainScale, lastModDb, chain.coeffs, chain.activeSections);

                        const int numSec = chain.activeSections;
                        for (int sec = 0; sec < numSec; ++sec)
                        {
                            const auto& c = chain.coeffs[static_cast<size_t> (sec)];
                            auto& st      = chain.states[static_cast<size_t> (sec)];

                            if (rightChannel == nullptr || bp.stereoMode == 0)
                            {
                                const double xL = static_cast<double> (leftChannel[s]);
                                const double yL = c.b0 * xL + st.z1L;
                                st.z1L = c.b1 * xL - c.a1 * yL + st.z2L;
                                st.z2L = c.b2 * xL - c.a2 * yL;
                                leftChannel[s] = static_cast<Sample> (yL);

                                if (rightChannel != nullptr)
                                {
                                    const double xR = static_cast<double> (rightChannel[s]);
                                    const double yR = c.b0 * xR + st.z1R;
                                    st.z1R = c.b1 * xR - c.a1 * yR + st.z2R;
                                    st.z2R = c.b2 * xR - c.a2 * yR;
                                    rightChannel[s] = static_cast<Sample> (yR);
                                }
                            }
                            else if (bp.stereoMode == 1)
                            {
                                const double xL = static_cast<double> (leftChannel[s]);
                                const double yL = c.b0 * xL + st.z1L;
                                st.z1L = c.b1 * xL - c.a1 * yL + st.z2L;
                                st.z2L = c.b2 * xL - c.a2 * yL;
                                leftChannel[s] = static_cast<Sample> (yL);
                            }
                            else if (bp.stereoMode == 2)
                            {
                                const double xR = static_cast<double> (rightChannel[s]);
                                const double yR = c.b0 * xR + st.z1R;
                                st.z1R = c.b1 * xR - c.a1 * yR + st.z2R;
                                st.z2R = c.b2 * xR - c.a2 * yR;
                                rightChannel[s] = static_cast<Sample> (yR);
                            }
                            else if (bp.stereoMode == 3)
                            {
                                const double l = static_cast<double> (leftChannel[s]);
                                const double r = static_cast<double> (rightChannel[s]);
                                const double mid  = 0.5 * (l + r);
                                const double side = 0.5 * (l - r);

                                const double yMid = c.b0 * mid + st.z1L;
                                st.z1L = c.b1 * mid - c.a1 * yMid + st.z2L;
                                st.z2L = c.b2 * mid - c.a2 * yMid;

                                leftChannel[s]  = static_cast<Sample> (yMid + side);
                                rightChannel[s] = static_cast<Sample> (yMid - side);
                            }
                            else if (bp.stereoMode == 4)
                            {
                                const double l = static_cast<double> (leftChannel[s]);
                                const double r = static_cast<double> (rightChannel[s]);
                                const double mid  = 0.5 * (l + r);
                                const double side = 0.5 * (l - r);

                                const double ySide = c.b0 * side + st.z1R;
                                st.z1R = c.b1 * side - c.a1 * ySide + st.z2R;
                                st.z2R = c.b2 * side - c.a2 * ySide;

                                leftChannel[s]  = static_cast<Sample> (mid + ySide);
                                rightChannel[s] = static_cast<Sample> (mid - ySide);
                            }
                        }
                    }

                    currentDynamicGainDb[static_cast<size_t> (b)].store (static_cast<float> (lastModDb), std::memory_order_relaxed);
                    currentDetectorLevelDb[static_cast<size_t> (b)].store (static_cast<float> (chain.dynState.detectorLevelDb), std::memory_order_relaxed);
                }
                else
                {
                    // Banda estática pura
                    currentDynamicGainDb[static_cast<size_t> (b)].store (0.0f, std::memory_order_relaxed);
                    currentDetectorLevelDb[static_cast<size_t> (b)].store (-100.0f, std::memory_order_relaxed);

                    if (doesShapeSupportGain (bp.shape) && std::abs (bp.gainDb) < 1.0e-5)
                        continue;

                    computeFilterCascadeCoeffs (bp, sr, gainScale, 0.0, chain.coeffs, chain.activeSections);
                    const int numSec = chain.activeSections;

                    for (int sec = 0; sec < numSec; ++sec)
                    {
                        const auto& c = chain.coeffs[static_cast<size_t> (sec)];
                        auto& st      = chain.states[static_cast<size_t> (sec)];

                        if (rightChannel == nullptr || bp.stereoMode == 0)
                        {
                            for (int s = 0; s < numSamples; ++s)
                            {
                                const double xL = static_cast<double> (leftChannel[s]);
                                const double yL = c.b0 * xL + st.z1L;
                                st.z1L = c.b1 * xL - c.a1 * yL + st.z2L;
                                st.z2L = c.b2 * xL - c.a2 * yL;
                                leftChannel[s] = static_cast<Sample> (yL);

                                if (rightChannel != nullptr)
                                {
                                    const double xR = static_cast<double> (rightChannel[s]);
                                    const double yR = c.b0 * xR + st.z1R;
                                    st.z1R = c.b1 * xR - c.a1 * yR + st.z2R;
                                    st.z2R = c.b2 * xR - c.a2 * yR;
                                    rightChannel[s] = static_cast<Sample> (yR);
                                }
                            }
                        }
                        else if (bp.stereoMode == 1)
                        {
                            for (int s = 0; s < numSamples; ++s)
                            {
                                const double xL = static_cast<double> (leftChannel[s]);
                                const double yL = c.b0 * xL + st.z1L;
                                st.z1L = c.b1 * xL - c.a1 * yL + st.z2L;
                                st.z2L = c.b2 * xL - c.a2 * yL;
                                leftChannel[s] = static_cast<Sample> (yL);
                            }
                        }
                        else if (bp.stereoMode == 2)
                        {
                            for (int s = 0; s < numSamples; ++s)
                            {
                                const double xR = static_cast<double> (rightChannel[s]);
                                const double yR = c.b0 * xR + st.z1R;
                                st.z1R = c.b1 * xR - c.a1 * yR + st.z2R;
                                st.z2R = c.b2 * xR - c.a2 * yR;
                                rightChannel[s] = static_cast<Sample> (yR);
                            }
                        }
                        else if (bp.stereoMode == 3)
                        {
                            for (int s = 0; s < numSamples; ++s)
                            {
                                const double l = static_cast<double> (leftChannel[s]);
                                const double r = static_cast<double> (rightChannel[s]);
                                const double mid  = 0.5 * (l + r);
                                const double side = 0.5 * (l - r);

                                const double yMid = c.b0 * mid + st.z1L;
                                st.z1L = c.b1 * mid - c.a1 * yMid + st.z2L;
                                st.z2L = c.b2 * mid - c.a2 * yMid;

                                leftChannel[s]  = static_cast<Sample> (yMid + side);
                                rightChannel[s] = static_cast<Sample> (yMid - side);
                            }
                        }
                        else if (bp.stereoMode == 4)
                        {
                            for (int s = 0; s < numSamples; ++s)
                            {
                                const double l = static_cast<double> (leftChannel[s]);
                                const double r = static_cast<double> (rightChannel[s]);
                                const double mid  = 0.5 * (l + r);
                                const double side = 0.5 * (l - r);

                                const double ySide = c.b0 * side + st.z1R;
                                st.z1R = c.b1 * side - c.a1 * ySide + st.z2R;
                                st.z2R = c.b2 * side - c.a2 * ySide;

                                leftChannel[s]  = static_cast<Sample> (mid + ySide);
                                rightChannel[s] = static_cast<Sample> (mid - ySide);
                            }
                        }
                    }
                }
            }
        }

        // Auto-Gain inteligente com ponderação estática + dinâmica (Manual Pro-Q 3 p. 1 & p. 29)
        double autoMakeupDb = 0.0;
        if (autoGain)
        {
            for (int b = 0; b < kMaxBands; ++b)
            {
                const BandParameters bp = getBandParameters (b);
                if (bp.used && bp.enabled && doesShapeSupportGain (bp.shape))
                {
                    const double dynMod = static_cast<double> (currentDynamicGainDb[static_cast<size_t> (b)].load (std::memory_order_relaxed));
                    autoMakeupDb -= (bp.gainDb * gainScale + 0.5 * dynMod) * 0.25 / std::sqrt (juce::jmax (0.25, bp.q));
                }
            }
            autoMakeupDb = juce::jlimit (-18.0, 18.0, autoMakeupDb);
        }

        if (rightChannel != nullptr)
        {
            const double targetWidth = 0.01 * outputWidthValue->load (std::memory_order_relaxed);
            outputWidth.setTargetValue (targetWidth);
            if (outputWidth.isSmoothing() || targetWidth < 1.0 || targetWidth > 1.0)
            {
                for (int sample = 0; sample < numSamples; ++sample)
                {
                    const double width = outputWidth.getNextValue();
                    const double left = leftChannel[sample];
                    const double right = rightChannel[sample];
                    const double mid = 0.5 * (left + right) * std::min (1.0, 2.0 - width);
                    const double side = 0.5 * (left - right) * std::min (1.0, width);
                    leftChannel[sample] = static_cast<Sample> (mid + side);
                    rightChannel[sample] = static_cast<Sample> (mid - side);
                }
            }
        }

        auto linearGain = juce::Decibels::decibelsToGain (static_cast<Sample> (outGainDb + autoMakeupDb));
        if (phaseInvert)
            linearGain = -linearGain;

        if (std::abs (linearGain - 1.0f) > 1.0e-5f)
            mainBus.applyGain (linearGain);
    }

    Sample peakL = 0;
    Sample peakR = 0;

    for (int s = 0; s < numSamples; ++s)
    {
        const Sample l = leftChannel[s];
        const Sample r = (rightChannel != nullptr) ? rightChannel[s] : l;

        peakL = juce::jmax (peakL, std::abs (l));
        peakR = juce::jmax (peakR, std::abs (r));

        postFftFifo.pushSample (static_cast<float> (0.5f * (l + r)));
    }

    const float newDbL = static_cast<float> (juce::Decibels::gainToDecibels (peakL, Sample (-100)));
    const float newDbR = static_cast<float> (juce::Decibels::gainToDecibels (peakR, Sample (-100)));

    const float prevL = outputPeakDbL.load (std::memory_order_relaxed);
    const float prevR = outputPeakDbR.load (std::memory_order_relaxed);

    outputPeakDbL.store (newDbL > prevL ? newDbL : prevL * 0.92f + newDbL * 0.08f, std::memory_order_relaxed);
    outputPeakDbR.store (newDbR > prevR ? newDbR : prevR * 0.92f + newDbR * 0.08f, std::memory_order_relaxed);
}

bool ProQ3AudioProcessor::pullNextPreFftBlock (std::vector<float>& destMagnitudesDb)
{
    if (! preFftFifo.nextBlockReady.load (std::memory_order_acquire))
        return false;

    hannWindow.multiplyWithWindowingTable (preFftFifo.fftWorkspace.data(), static_cast<size_t> (kFftSize));
    forwardFft.performFrequencyOnlyForwardTransform (preFftFifo.fftWorkspace.data());

    const int numBins = kFftSize / 2;
    destMagnitudesDb.resize (static_cast<size_t> (numBins));

    const double sr = currentSampleRate.load (std::memory_order_relaxed);
    for (int i = 1; i < numBins; ++i)
    {
        const double binFreq = (static_cast<double> (i) * sr) / static_cast<double> (kFftSize);
        const double tiltDb  = 4.5 * std::log2 (juce::jmax (20.0, binFreq) / 1000.0);
        const float normMag  = preFftFifo.fftWorkspace[static_cast<size_t> (i)] / static_cast<float> (numBins);
        destMagnitudesDb[static_cast<size_t> (i)] = juce::Decibels::gainToDecibels (normMag, -120.0f) + static_cast<float> (tiltDb);
    }
    destMagnitudesDb[0] = -120.0f;

    preFftFifo.nextBlockReady.store (false, std::memory_order_release);
    return true;
}

bool ProQ3AudioProcessor::pullNextPostFftBlock (std::vector<float>& destMagnitudesDb)
{
    if (! postFftFifo.nextBlockReady.load (std::memory_order_acquire))
        return false;

    hannWindow.multiplyWithWindowingTable (postFftFifo.fftWorkspace.data(), static_cast<size_t> (kFftSize));
    forwardFft.performFrequencyOnlyForwardTransform (postFftFifo.fftWorkspace.data());

    const int numBins = kFftSize / 2;
    destMagnitudesDb.resize (static_cast<size_t> (numBins));

    const double sr = currentSampleRate.load (std::memory_order_relaxed);
    for (int i = 1; i < numBins; ++i)
    {
        const double binFreq = (static_cast<double> (i) * sr) / static_cast<double> (kFftSize);
        const double tiltDb  = 4.5 * std::log2 (juce::jmax (20.0, binFreq) / 1000.0);
        const float normMag  = postFftFifo.fftWorkspace[static_cast<size_t> (i)] / static_cast<float> (numBins);
        destMagnitudesDb[static_cast<size_t> (i)] = juce::Decibels::gainToDecibels (normMag, -120.0f) + static_cast<float> (tiltDb);
    }
    destMagnitudesDb[0] = -120.0f;

    postFftFifo.nextBlockReady.store (false, std::memory_order_release);
    return true;
}

bool ProQ3AudioProcessor::pullNextSidechainFftBlock (std::vector<float>& destMagnitudesDb)
{
    if (! sidechainFftFifo.nextBlockReady.load (std::memory_order_acquire))
        return false;

    hannWindow.multiplyWithWindowingTable (sidechainFftFifo.fftWorkspace.data(), static_cast<size_t> (kFftSize));
    forwardFft.performFrequencyOnlyForwardTransform (sidechainFftFifo.fftWorkspace.data());

    const int numBins = kFftSize / 2;
    destMagnitudesDb.resize (static_cast<size_t> (numBins));

    const double sr = currentSampleRate.load (std::memory_order_relaxed);
    for (int i = 1; i < numBins; ++i)
    {
        const double binFreq = (static_cast<double> (i) * sr) / static_cast<double> (kFftSize);
        const double tiltDb  = 4.5 * std::log2 (juce::jmax (20.0, binFreq) / 1000.0);
        const float normMag  = sidechainFftFifo.fftWorkspace[static_cast<size_t> (i)] / static_cast<float> (numBins);
        destMagnitudesDb[static_cast<size_t> (i)] = juce::Decibels::gainToDecibels (normMag, -120.0f) + static_cast<float> (tiltDb);
    }
    destMagnitudesDb[0] = -120.0f;

    sidechainFftFifo.nextBlockReady.store (false, std::memory_order_release);
    return true;
}

bool ProQ3AudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* ProQ3AudioProcessor::createEditor()
{
    return new ProQ3AudioProcessorEditor (*this);
}

void ProQ3AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("selectedBandIndex", selectedBandIndex.load (std::memory_order_relaxed), nullptr);
    state.setProperty ("currentIsB", currentIsB, nullptr);

    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ProQ3AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr)
    {
        if (xmlState->hasTagName (apvts.state.getType()))
        {
            auto newTree = juce::ValueTree::fromXml (*xmlState);
            // A legacy session has no values for the added slots. Seed any
            // absent values before APVTS can inherit them from the loaded instance.
            for (const auto& parameterState : newParameterDefaults)
                if (! newTree.getChildWithProperty ("id", parameterState.getProperty ("id")).isValid())
                    newTree.appendChild (parameterState.createCopy(), nullptr);

            setSelectedBandIndex (static_cast<int> (newTree.getProperty ("selectedBandIndex", 0)));
            currentIsB = static_cast<bool> (newTree.getProperty ("currentIsB", false));
            apvts.replaceState (newTree);
            stateA = apvts.copyState();
            stateB = apvts.copyState();
            stateResetPending.store (true, std::memory_order_release);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ProQ3AudioProcessor();
}
