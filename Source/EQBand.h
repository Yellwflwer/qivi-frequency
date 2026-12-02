#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <cmath>

namespace FilterType
{
    enum
    {
        Bell = 0,
        LowShelf,
        LowCut,
        HighShelf,
        HighCut,
        Notch,
        BandPass,
        TiltShelf,
        FlatTilt,
        AllPass,
        NumTypes
    };

    inline juce::StringArray getNames()
    {
        return {
            "Bell",
            "Low Shelf",
            "Low Cut",
            "High Shelf",
            "High Cut",
            "Notch",
            "Band Pass",
            "Tilt Shelf",
            "Flat Tilt",
            "All Pass"
        };
    }

    inline bool hasGain(int type) noexcept
    {
        return (type == Bell ||
                type == LowShelf ||
                type == HighShelf ||
                type == TiltShelf ||
                type == FlatTilt ||
                type == LowCut ||
                type == HighCut);
    }
}

namespace FilterSlope
{
    enum
    {
        Slope6dB = 0,
        Slope12dB,
        Slope18dB,
        Slope24dB,
        Slope30dB,
        Slope36dB,
        Slope48dB,
        Slope72dB,
        Slope96dB,
        Brickwall,
        NumSlopes
    };

    inline juce::StringArray getNames()
    {
        return {
            "6 dB/oct",
            "12 dB/oct",
            "18 dB/oct",
            "24 dB/oct",
            "30 dB/oct",
            "36 dB/oct",
            "48 dB/oct",
            "72 dB/oct",
            "96 dB/oct",
            "Brickwall"
        };
    }

    inline int getDbValue(int slopeIndex)
    {
        switch (slopeIndex)
        {
            case Slope6dB:   return 6;
            case Slope12dB:  return 12;
            case Slope18dB:  return 18;
            case Slope24dB:  return 24;
            case Slope30dB:  return 30;
            case Slope36dB:  return 36;
            case Slope48dB:  return 48;
            case Slope72dB:  return 72;
            case Slope96dB:  return 96;
            case Brickwall:  return 144;
            default:         return 12;
        }
    }
}

namespace StereoPlacement
{
    enum Type : int
    {
        Stereo = 0,
        Mid = 1,
        Side = 2,
        Left = 3,
        Right = 4,
        NumPlacements = 5
    };

    inline juce::StringArray getNames()
    {
        return { "Stereo", "Mid", "Side", "Left", "Right" };
    }

    inline juce::Colour getPlacementColour(int stereoPlacement) noexcept
    {
        switch (stereoPlacement)
        {
            case Mid:   return juce::Colour(0xfff87171); // Coral Red
            case Side:  return juce::Colour(0xfffbbf24); // Golden Amber
            case Left:  return juce::Colour(0xfff8fafc); // Silver White
            case Right: return juce::Colour(0xffa78bfa); // Violet
            case Stereo:
            default:    return juce::Colour(0xff38bdf8); // Cyan
        }
    }

    inline juce::String getShortName(int stereoPlacement) noexcept
    {
        switch (stereoPlacement)
        {
            case Mid:   return "Mid";
            case Side:  return "Side";
            case Left:  return "Left";
            case Right: return "Right";
            case Stereo:
            default:    return "ST";
        }
    }

    inline juce::String getBadgeLetter(int stereoPlacement) noexcept
    {
        switch (stereoPlacement)
        {
            case Mid:   return "M";
            case Side:  return "S";
            case Left:  return "L";
            case Right: return "R";
            case Stereo:
            default:    return "";
        }
    }
}

namespace PhaseMode
{
    enum
    {
        ZeroLatency = 0,
        NaturalPhase,
        LinearPhase,
        NumModes
    };

    inline juce::StringArray getNames()
    {
        return { "Zero Latency", "Natural Phase", "Linear Phase" };
    }
}

namespace LinearPhaseResolution
{
    enum
    {
        Low = 0,
        Medium,
        High,
        VeryHigh,
        Maximum,
        NumResolutions
    };

    inline juce::StringArray getNames()
    {
        return { "Low", "Medium", "High", "Very High", "Maximum" };
    }

    inline int getFftSize(int resolution)
    {
        switch (resolution)
        {
            case Low:       return 2048;  // Order 11, minimal latency
            case Medium:    return 4096;  // Order 12, balanced (default)
            case High:      return 8192;  // Order 13, great low-end resolution
            case VeryHigh:  return 16384; // Order 14, high precision
            case Maximum:   return 32768; // Order 15, maximum mastering precision
            default:        return 4096;
        }
    }

    inline int getFftOrder(int resolution)
    {
        switch (resolution)
        {
            case Low:       return 11;
            case Medium:    return 12;
            case High:      return 13;
            case VeryHigh:  return 14;
            case Maximum:   return 15;
            default:        return 12;
        }
    }
}

inline double parseNoteOrFrequency(const juce::String& text, double fallbackFreq = 1000.0)
{
    juce::String t = text.trim();
    if (t.isEmpty())
        return fallbackFreq;

    // Check for note pattern: e.g. A4, C#4, Db2, F#3, Bb2, C-1
    juce::juce_wchar first = t[0];
    if ((first >= 'A' && first <= 'G') || (first >= 'a' && first <= 'g'))
    {
        int semitone = 0;
        char noteChar = static_cast<char>(std::toupper(static_cast<unsigned char>(first)));
        switch (noteChar)
        {
            case 'C': semitone = 0; break;
            case 'D': semitone = 2; break;
            case 'E': semitone = 4; break;
            case 'F': semitone = 5; break;
            case 'G': semitone = 7; break;
            case 'A': semitone = 9; break;
            case 'B': semitone = 11; break;
            default: break;
        }

        int idx = 1;
        if (t.length() > idx)
        {
            juce::juce_wchar acc = t[idx];
            if (acc == '#' || acc == 's' || acc == 'S')
            {
                semitone += 1;
                idx++;
            }
            else if (acc == 'b' || acc == 'B')
            {
                semitone -= 1;
                idx++;
            }
        }

        juce::String rest = t.substring(idx).trim();
        if (rest.isNotEmpty() && (rest[0] == '-' || rest[0] == '+' || (rest[0] >= '0' && rest[0] <= '9')))
        {
            int octave = rest.getIntValue();
            int midiNote = (octave + 1) * 12 + semitone;
            if (midiNote >= 0 && midiNote <= 135)
            {
                double freq = 440.0 * std::pow(2.0, (midiNote - 69.0) / 12.0);
                return juce::jlimit(10.0, 30000.0, freq);
            }
        }
    }

    // Check frequency units: kHz / k / Hz
    juce::String lower = t.toLowerCase().removeCharacters(" ");
    if (lower.endsWith("khz"))
    {
        double val = lower.dropLastCharacters(3).getDoubleValue();
        if (val > 0.0)
            return juce::jlimit(10.0, 30000.0, val * 1000.0);
    }
    else if (lower.endsWith("k"))
    {
        double val = lower.dropLastCharacters(1).getDoubleValue();
        if (val > 0.0)
            return juce::jlimit(10.0, 30000.0, val * 1000.0);
    }
    else if (lower.endsWith("hz"))
    {
        double val = lower.dropLastCharacters(2).getDoubleValue();
        if (val > 0.0)
            return juce::jlimit(10.0, 30000.0, val);
    }

    double val = t.getDoubleValue();
    if (val > 0.0)
        return juce::jlimit(10.0, 30000.0, val);

    return juce::jlimit(10.0, 30000.0, fallbackFreq);
}

struct BandParameters
{
    bool isUsed = false;        // Band exists on the graph (true = exists, false = deleted / empty slot)
    bool isBypassed = false;    // Temporary power bypass (true = bypassed, false = active)
    bool enabled = false;       // Active in DSP: isUsed && !isBypassed

    int filterType = FilterType::Bell;
    float frequency = 1000.0f;
    float gainDb = 0.0f;
    float q = 1.0f;
    int slope = FilterSlope::Slope12dB;
    int stereoPlacement = StereoPlacement::Stereo;
    bool gainQInteraction = false;

    bool isActive() const noexcept { return isUsed && !isBypassed; }
};

class EQBandDSP
{
public:
    static constexpr size_t maxStages = 16; // Supports up to Brickwall (20th-order = 10 biquads) + Peak filter

    // 64-bit Double-Precision Transposed Direct Form II Biquad (zero heap allocations, rock-solid at 10Hz @ 192kHz)
    struct DoubleBiquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        inline void reset() noexcept
        {
            z1 = 0.0;
            z2 = 0.0;
        }

        inline void setCoeffs4(const std::array<double, 4>& c) noexcept
        {
            const double invA0 = (std::abs(c[2]) > 1e-18) ? (1.0 / c[2]) : 1.0;
            b0 = c[0] * invA0;
            b1 = c[1] * invA0;
            b2 = 0.0;
            a1 = c[3] * invA0;
            a2 = 0.0;
        }

        inline void setCoeffs6(const std::array<double, 6>& c) noexcept
        {
            const double invA0 = (std::abs(c[3]) > 1e-18) ? (1.0 / c[3]) : 1.0;
            b0 = c[0] * invA0;
            b1 = c[1] * invA0;
            b2 = c[2] * invA0;
            a1 = c[4] * invA0;
            a2 = c[5] * invA0;
        }

        inline double processSample(double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    EQBandDSP() noexcept = default;
    EQBandDSP(const EQBandDSP&) noexcept = default;
    EQBandDSP& operator=(const EQBandDSP&) noexcept = default;

    void prepare(const juce::dsp::ProcessSpec& spec) noexcept
    {
        sampleRate = spec.sampleRate > 0.0 ? spec.sampleRate : 44100.0;
        numChannels = spec.numChannels;
        numActiveStages = 0;
        hasInitializedSmoothers = false;

        smoothFreq.reset(sampleRate, 0.015);   // 15 ms zipper-free frequency glide
        smoothGainDb.reset(sampleRate, 0.015); // 15 ms zipper-free gain glide
        smoothQ.reset(sampleRate, 0.015);      // 15 ms zipper-free Q glide

        smoothFreq.setCurrentAndTargetValue(1000.0);
        smoothGainDb.setCurrentAndTargetValue(0.0);
        smoothQ.setCurrentAndTargetValue(1.0);

        reset();
    }

    void reset() noexcept
    {
        for (auto& stage : stagesLeft)
            stage.reset();

        for (auto& stage : stagesRight)
            stage.reset();
    }

    bool needsUpdate(const BandParameters& params) const noexcept
    {
        if (params.enabled != currentParams.enabled) return true;
        if (!params.enabled) return false;
        return params.filterType != currentParams.filterType
            || std::abs(params.frequency - currentParams.frequency) > 0.01f
            || std::abs(params.gainDb - currentParams.gainDb) > 0.01f
            || std::abs(params.q - currentParams.q) > 0.001f
            || params.slope != currentParams.slope
            || params.stereoPlacement != currentParams.stereoPlacement
            || params.gainQInteraction != currentParams.gainQInteraction;
    }

    void updateCoefficients(const BandParameters& params) noexcept
    {
        if (!needsUpdate(params) && (!params.enabled || numActiveStages > 0))
            return;

        if (!params.enabled || sampleRate <= 0.0)
        {
            if (currentParams.enabled)
                reset();
            currentParams = params;
            numActiveStages = 0;
            hasInitializedSmoothers = false;
            return;
        }

        const bool topologyChanged = (!hasInitializedSmoothers ||
                                      !currentParams.enabled ||
                                      params.filterType != currentParams.filterType ||
                                      params.slope != currentParams.slope ||
                                      params.stereoPlacement != currentParams.stereoPlacement ||
                                      params.gainQInteraction != currentParams.gainQInteraction);

        const double maxSafeFreq = std::max(20.0, sampleRate * 0.495);
        const double targetFreq = juce::jlimit(10.0, maxSafeFreq, static_cast<double>(params.frequency));
        const double targetQ = juce::jlimit(0.05, 30.0, static_cast<double>(params.q));
        const double targetGainDb = static_cast<double>(params.gainDb);

        currentParams = params;

        if (topologyChanged)
        {
            reset();
            smoothFreq.setCurrentAndTargetValue(targetFreq);
            smoothGainDb.setCurrentAndTargetValue(targetGainDb);
            smoothQ.setCurrentAndTargetValue(targetQ);
            hasInitializedSmoothers = true;
            computeStages(targetFreq, targetGainDb, targetQ);
        }
        else
        {
            smoothFreq.setTargetValue(targetFreq);
            smoothGainDb.setTargetValue(targetGainDb);
            smoothQ.setTargetValue(targetQ);

            if (numActiveStages == 0)
                computeStages(smoothFreq.getCurrentValue(), smoothGainDb.getCurrentValue(), smoothQ.getCurrentValue());
        }
    }

    void process(juce::dsp::ProcessContextReplacing<float>& context) noexcept
    {
        if (!currentParams.enabled || numActiveStages == 0)
            return;

        const bool isSmoothing = smoothFreq.isSmoothing() || smoothGainDb.isSmoothing() || smoothQ.isSmoothing();

        // Skip processing for flat 0 dB gain on gain-based filters when settled (0% CPU)
        // Reset delay lines so stale state never clicks when gain is moved away from 0 dB later
        if (!isSmoothing && std::abs(currentParams.gainDb) < 0.001f &&
            (currentParams.filterType == FilterType::Bell ||
             currentParams.filterType == FilterType::LowShelf ||
             currentParams.filterType == FilterType::HighShelf ||
             currentParams.filterType == FilterType::TiltShelf ||
             currentParams.filterType == FilterType::FlatTilt))
        {
            reset();
            return;
        }

        auto& block = context.getOutputBlock();
        const size_t numChans = block.getNumChannels();
        const size_t numSamples = block.getNumSamples();

        if (numChans == 0 || numSamples == 0)
            return;

        auto* ch0 = block.getChannelPointer(0);
        auto* ch1 = numChans > 1 ? block.getChannelPointer(1) : nullptr;

        if (!isSmoothing)
        {
            processRange(ch0, ch1, 0, numSamples);
        }
        else
        {
            constexpr size_t smoothStep = 32;
            size_t offset = 0;
            while (offset < numSamples)
            {
                const size_t chunk = std::min(smoothStep, numSamples - offset);
                if (chunk > 1)
                {
                    smoothFreq.skip(static_cast<int>(chunk - 1));
                    smoothGainDb.skip(static_cast<int>(chunk - 1));
                    smoothQ.skip(static_cast<int>(chunk - 1));
                }
                const double curFreq = smoothFreq.getNextValue();
                const double curGain = smoothGainDb.getNextValue();
                const double curQ = smoothQ.getNextValue();
                computeStages(curFreq, curGain, curQ);
                processRange(ch0, ch1, offset, chunk);
                offset += chunk;
            }
        }

        // Single block-level sanitization & recovery
        bool badFound = false;
        for (size_t i = 0; i < numSamples; ++i)
        {
            if (std::isnan(ch0[i]) || std::isinf(ch0[i])) { ch0[i] = 0.0f; badFound = true; }
        }
        if (ch1 != nullptr)
        {
            for (size_t i = 0; i < numSamples; ++i)
            {
                if (std::isnan(ch1[i]) || std::isinf(ch1[i])) { ch1[i] = 0.0f; badFound = true; }
            }
        }
        if (badFound)
            reset();
    }

    // Dedicated Band Solo (Audition) processor:
    // Isolates the chosen placement cleanly without inverted bleed:
    // - Mid: outputs filtered Mid (0.5*(L+R)) to BOTH L & R
    // - Side: outputs filtered Side (0.5*(L-R)) to BOTH L & R
    // - Left: outputs filtered Left to L, mutes R
    // - Right: outputs filtered Right to R, mutes L
    // - Stereo: outputs filtered stereo
    void processSolo(juce::dsp::ProcessContextReplacing<float>& context) noexcept
    {
        if (!currentParams.isUsed || numActiveStages == 0)
            return;

        auto& block = context.getOutputBlock();
        const size_t numChans = block.getNumChannels();
        const size_t numSamples = block.getNumSamples();

        if (numChans == 0 || numSamples == 0)
            return;

        auto* ch0 = block.getChannelPointer(0);
        auto* ch1 = numChans > 1 ? block.getChannelPointer(1) : nullptr;
        const bool isSmoothing = smoothFreq.isSmoothing() || smoothGainDb.isSmoothing() || smoothQ.isSmoothing();

        if (!isSmoothing)
        {
            processSoloRange(ch0, ch1, 0, numSamples);
        }
        else
        {
            constexpr size_t smoothStep = 32;
            size_t offset = 0;
            while (offset < numSamples)
            {
                const size_t chunk = std::min(smoothStep, numSamples - offset);
                if (chunk > 1)
                {
                    smoothFreq.skip(static_cast<int>(chunk - 1));
                    smoothGainDb.skip(static_cast<int>(chunk - 1));
                    smoothQ.skip(static_cast<int>(chunk - 1));
                }
                const double curFreq = smoothFreq.getNextValue();
                const double curGain = smoothGainDb.getNextValue();
                const double curQ = smoothQ.getNextValue();
                computeStages(curFreq, curGain, curQ);
                processSoloRange(ch0, ch1, offset, chunk);
                offset += chunk;
            }
        }

        // Block-level sanitization for solo mode
        bool badFound = false;
        for (size_t i = 0; i < numSamples; ++i)
        {
            if (std::isnan(ch0[i]) || std::isinf(ch0[i])) { ch0[i] = 0.0f; badFound = true; }
        }
        if (ch1 != nullptr)
        {
            for (size_t i = 0; i < numSamples; ++i)
            {
                if (std::isnan(ch1[i]) || std::isinf(ch1[i])) { ch1[i] = 0.0f; badFound = true; }
            }
        }
        if (badFound)
            reset();
    }

    static float calculateAnalogMagnitude(double freq, const BandParameters& params)
    {
        if (!params.enabled)
            return 1.0f;

        freq = std::max(0.0, freq);

        double f0 = juce::jlimit(5.0, 40000.0, static_cast<double>(params.frequency));
        double w = freq / f0;
        double w2 = w * w;

        float q = juce::jlimit(0.05f, 30.0f, params.q);
        if (params.gainQInteraction && params.filterType == FilterType::Bell)
            q *= (1.0f + 0.02f * std::abs(params.gainDb));

        switch (params.filterType)
        {
            case FilterType::Bell:
            {
                if (std::abs(params.gainDb) < 0.001f)
                    return 1.0f;
                double A2 = std::pow(10.0, params.gainDb / 20.0);
                double A = std::sqrt(A2);
                double invQ = 1.0 / q;
                double term1 = (1.0 - w2);
                double term1Sq = term1 * term1;
                double num = term1Sq + w2 * (A * invQ) * (A * invQ);
                double den = term1Sq + w2 * (invQ / A) * (invQ / A);
                if (den <= 1e-12) return static_cast<float>(A2);
                double val = std::sqrt(num / den);
                if (std::isnan(val) || std::isinf(val)) return 1.0f;
                return static_cast<float>(juce::jlimit(1e-7, 100.0, val));
            }

            case FilterType::LowCut:
            {
                double qScale = q;
                double mag = 1.0;
                auto hp1 = [w2]() {
                    if (w2 <= 1e-12) return 0.0;
                    if (w2 >= 1e12) return 1.0;
                    return std::sqrt(w2 / (1.0 + w2));
                };
                auto hp2 = [w2](double qVal) {
                    if (w2 <= 1e-12) return 0.0;
                    if (w2 >= 1e12) return 1.0;
                    double den = (1.0 - w2) * (1.0 - w2) + w2 / (qVal * qVal);
                    return den > 1e-12 ? std::sqrt((w2 * w2) / den) : 0.0;
                };

                switch (params.slope)
                {
                    case FilterSlope::Slope6dB:
                        mag *= hp1();
                        break;
                    case FilterSlope::Slope12dB:
                        mag *= hp2(0.70710678 * qScale);
                        break;
                    case FilterSlope::Slope18dB:
                        mag *= hp1() * hp2(1.0 * qScale);
                        break;
                    case FilterSlope::Slope24dB:
                        mag *= hp2(0.5411961 * qScale) * hp2(1.306563 * qScale);
                        break;
                    case FilterSlope::Slope30dB:
                        mag *= hp1() * hp2(0.618034 * qScale) * hp2(1.618034 * qScale);
                        break;
                    case FilterSlope::Slope36dB:
                        mag *= hp2(0.517638 * qScale) * hp2(0.707107 * qScale) * hp2(1.931852 * qScale);
                        break;
                    case FilterSlope::Slope48dB:
                        mag *= hp2(0.509795 * qScale) * hp2(0.601344 * qScale) * hp2(0.899976 * qScale) * hp2(2.562915 * qScale);
                        break;
                    case FilterSlope::Slope72dB:
                    {
                        static const double qVals[6] = { 0.504314, 0.541196, 0.627725, 0.820678, 1.306563, 3.830649 };
                        for (int k = 0; k < 6; ++k) mag *= hp2(qVals[k]);
                        break;
                    }
                    case FilterSlope::Slope96dB:
                    {
                        static const double qVals[8] = { 0.502419, 0.519842, 0.560838, 0.637735, 0.779774, 1.064998, 1.724744, 5.101149 };
                        for (int k = 0; k < 8; ++k) mag *= hp2(qVals[k]);
                        break;
                    }
                    case FilterSlope::Brickwall:
                    default:
                    {
                        static const double qVals[10] = {
                            0.50155, 0.51421, 0.54120, 0.58641, 0.65754,
                            0.76988, 0.95694, 1.30656, 2.14183, 6.37317
                        };
                        for (int k = 0; k < 10; ++k) mag *= hp2(qVals[k]);
                        break;
                    }
                }

                if (std::abs(params.gainDb) > 0.001f)
                {
                    double A2 = std::pow(10.0, params.gainDb / 20.0);
                    double A = std::sqrt(A2);
                    double invQ = 1.0 / q;
                    double term1 = (1.0 - w2);
                    double term1Sq = term1 * term1;
                    double num = term1Sq + w2 * (A * invQ) * (A * invQ);
                    double den = term1Sq + w2 * (invQ / A) * (invQ / A);
                    if (den > 1e-12)
                        mag *= std::sqrt(num / den);
                    else
                        mag *= A2;
                }

                if (std::isnan(mag) || std::isinf(mag)) return 1.0f;
                return static_cast<float>(juce::jlimit(1e-7, 100.0, mag));
            }

            case FilterType::HighCut:
            {
                double qScale = q;
                double mag = 1.0;
                auto lp1 = [w2]() {
                    if (w2 <= 1e-12) return 1.0;
                    if (w2 >= 1e12) return 0.0;
                    return 1.0 / std::sqrt(1.0 + w2);
                };
                auto lp2 = [w2](double qVal) {
                    if (w2 <= 1e-12) return 1.0;
                    if (w2 >= 1e12) return 0.0;
                    double den = (1.0 - w2) * (1.0 - w2) + w2 / (qVal * qVal);
                    return den > 1e-12 ? 1.0 / std::sqrt(den) : 0.0;
                };

                switch (params.slope)
                {
                    case FilterSlope::Slope6dB:
                        mag *= lp1();
                        break;
                    case FilterSlope::Slope12dB:
                        mag *= lp2(0.70710678 * qScale);
                        break;
                    case FilterSlope::Slope18dB:
                        mag *= lp1() * lp2(1.0 * qScale);
                        break;
                    case FilterSlope::Slope24dB:
                        mag *= lp2(0.5411961 * qScale) * lp2(1.306563 * qScale);
                        break;
                    case FilterSlope::Slope30dB:
                        mag *= lp1() * lp2(0.618034 * qScale) * lp2(1.618034 * qScale);
                        break;
                    case FilterSlope::Slope36dB:
                        mag *= lp2(0.517638 * qScale) * lp2(0.707107 * qScale) * lp2(1.931852 * qScale);
                        break;
                    case FilterSlope::Slope48dB:
                        mag *= lp2(0.509795 * qScale) * lp2(0.601344 * qScale) * lp2(0.899976 * qScale) * lp2(2.562915 * qScale);
                        break;
                    case FilterSlope::Slope72dB:
                    {
                        static const double qVals[6] = { 0.504314, 0.541196, 0.627725, 0.820678, 1.306563, 3.830649 };
                        for (int k = 0; k < 6; ++k) mag *= lp2(qVals[k]);
                        break;
                    }
                    case FilterSlope::Slope96dB:
                    {
                        static const double qVals[8] = { 0.502419, 0.519842, 0.560838, 0.637735, 0.779774, 1.064998, 1.724744, 5.101149 };
                        for (int k = 0; k < 8; ++k) mag *= lp2(qVals[k]);
                        break;
                    }
                    case FilterSlope::Brickwall:
                    default:
                    {
                        static const double qVals[10] = {
                            0.50155, 0.51421, 0.54120, 0.58641, 0.65754,
                            0.76988, 0.95694, 1.30656, 2.14183, 6.37317
                        };
                        for (int k = 0; k < 10; ++k) mag *= lp2(qVals[k]);
                        break;
                    }
                }

                if (std::abs(params.gainDb) > 0.001f)
                {
                    double A2 = std::pow(10.0, params.gainDb / 20.0);
                    double A = std::sqrt(A2);
                    double invQ = 1.0 / q;
                    double term1 = (1.0 - w2);
                    double term1Sq = term1 * term1;
                    double num = term1Sq + w2 * (A * invQ) * (A * invQ);
                    double den = term1Sq + w2 * (invQ / A) * (invQ / A);
                    if (den > 1e-12)
                        mag *= std::sqrt(num / den);
                    else
                        mag *= A2;
                }

                if (std::isnan(mag) || std::isinf(mag)) return 1.0f;
                return static_cast<float>(juce::jlimit(1e-7, 100.0, mag));
            }

            case FilterType::LowShelf:
            {
                if (std::abs(params.gainDb) < 0.001f)
                    return 1.0f;
                double A = std::pow(10.0, params.gainDb / 40.0);
                double invQ = 1.0 / q;
                double num = (A - w2) * (A - w2) + (A * w2) * (invQ * invQ);
                double den = (1.0 - A * w2) * (1.0 - A * w2) + (A * w2) * (invQ * invQ);
                if (den <= 1e-12) return static_cast<float>(A * A);
                return static_cast<float>(A * std::sqrt(num / den));
            }

            case FilterType::HighShelf:
            {
                if (std::abs(params.gainDb) < 0.001f)
                    return 1.0f;
                double A = std::pow(10.0, params.gainDb / 40.0);
                double invQ = 1.0 / q;
                double num = (1.0 - A * w2) * (1.0 - A * w2) + (A * w2) * (invQ * invQ);
                double den = (A - w2) * (A - w2) + (A * w2) * (invQ * invQ);
                if (den <= 1e-12) return static_cast<float>(A * A);
                return static_cast<float>(A * std::sqrt(num / den));
            }

            case FilterType::Notch:
            {
                double term1 = 1.0 - w2;
                double num = term1 * term1;
                double den = num + w2 / (q * q);
                if (den <= 1e-12) return 0.0f;
                return static_cast<float>(std::sqrt(num / den));
            }

            case FilterType::BandPass:
            {
                double term1 = 1.0 - w2;
                double num = w2 / (q * q);
                double den = term1 * term1 + num;
                if (den <= 1e-12) return 0.0f;
                return static_cast<float>(std::sqrt(num / den));
            }

            case FilterType::TiltShelf:
            {
                if (std::abs(params.gainDb) < 0.001f)
                    return 1.0f;
                BandParameters bpLow = params;
                bpLow.filterType = FilterType::LowShelf;
                bpLow.gainDb = -params.gainDb * 0.5f;
                BandParameters bpHigh = params;
                bpHigh.filterType = FilterType::HighShelf;
                bpHigh.gainDb = params.gainDb * 0.5f;
                return calculateAnalogMagnitude(freq, bpLow) * calculateAnalogMagnitude(freq, bpHigh);
            }

            case FilterType::FlatTilt:
            {
                if (std::abs(params.gainDb) < 0.001f)
                    return 1.0f;

                // Exact 3-stage distributed HighShelf cascade around f0 (f0/4, f0, f0*4)
                // with exact -gainDb/2 scalar pivot compensation -> 0.000 dB at f0.
                // Matches computeStages() 1:1 across Zero Latency, Natural Phase, Linear Phase, and UI!
                const double stageGainDb = static_cast<double>(params.gainDb) / 3.0;
                const double tiltQ = juce::jlimit(0.25, 2.0, static_cast<double>(q) * 0.45);
                const double A = std::pow(10.0, stageGainDb / 40.0);
                const double invQ2 = 1.0 / (tiltQ * tiltQ);
                const double stageFreqs[3] = {
                    juce::jlimit(10.0, 30000.0, f0 * 0.25),
                    juce::jlimit(10.0, 30000.0, f0),
                    juce::jlimit(10.0, 30000.0, f0 * 4.0)
                };

                double totalMag = std::pow(10.0, -static_cast<double>(params.gainDb) / 40.0);
                for (int k = 0; k < 3; ++k)
                {
                    const double wk = freq / stageFreqs[k];
                    const double wk2 = wk * wk;
                    const double num = (1.0 - A * wk2) * (1.0 - A * wk2) + (A * wk2) * invQ2;
                    const double den = (A - wk2) * (A - wk2) + (A * wk2) * invQ2;
                    const double stageMag = (den > 1e-12) ? (A * std::sqrt(num / den)) : (A * A);
                    totalMag *= stageMag;
                }
                if (std::isnan(totalMag) || std::isinf(totalMag))
                    return 1.0f;
                return static_cast<float>(juce::jlimit(1e-7, 100.0, totalMag));
            }

            case FilterType::AllPass:
            default:
                return 1.0f;
        }
    }

    static int getAllPassStageCount(int slope) noexcept
    {
        switch (slope)
        {
            case FilterSlope::Slope6dB:
            case FilterSlope::Slope12dB:  return 1;
            case FilterSlope::Slope18dB:
            case FilterSlope::Slope24dB:  return 2;
            case FilterSlope::Slope30dB:
            case FilterSlope::Slope36dB:  return 3;
            case FilterSlope::Slope48dB:  return 4;
            case FilterSlope::Slope72dB:  return 6;
            case FilterSlope::Slope96dB:  return 8;
            case FilterSlope::Brickwall:  return 10;
            default:                      return 1;
        }
    }

    float getMagnitudeForFrequency(double frequency) const
    {
        return calculateAnalogMagnitude(frequency, currentParams);
    }

    const BandParameters& getParams() const noexcept { return currentParams; }

private:
    void computeStages(double freq, double gainDb, double q) noexcept
    {
        numActiveStages = 0;
        if (sampleRate <= 0.0)
            return;

        const double maxSafeFreq = std::max(20.0, sampleRate * 0.495);
        const double clampedFreq = juce::jlimit(10.0, maxSafeFreq, freq);
        double clampedQ = juce::jlimit(0.05, 30.0, q);

        // Analog Gain-Q interaction for Bell filter
        if (currentParams.gainQInteraction && currentParams.filterType == FilterType::Bell)
        {
            clampedQ *= (1.0 + 0.02 * std::abs(gainDb));
        }

        const double gainFactor = std::pow(10.0, gainDb / 20.0);
        const double qScale = clampedQ;

        auto addStage4 = [this](const std::array<double, 4>& c) noexcept
        {
            if (numActiveStages < maxStages)
            {
                stagesLeft[numActiveStages].setCoeffs4(c);
                stagesRight[numActiveStages].setCoeffs4(c);
                numActiveStages++;
            }
        };

        auto addStage6 = [this](const std::array<double, 6>& c) noexcept
        {
            if (numActiveStages < maxStages)
            {
                stagesLeft[numActiveStages].setCoeffs6(c);
                stagesRight[numActiveStages].setCoeffs6(c);
                numActiveStages++;
            }
        };

        using ArrayCoeffs = juce::dsp::IIR::ArrayCoefficients<double>;

        switch (currentParams.filterType)
        {
            case FilterType::Bell:
            {
                addStage6(ArrayCoeffs::makePeakFilter(sampleRate, clampedFreq, clampedQ, gainFactor));
                break;
            }

            case FilterType::LowCut:
            {
                switch (currentParams.slope)
                {
                    case FilterSlope::Slope6dB:
                        addStage4(ArrayCoeffs::makeFirstOrderHighPass(sampleRate, clampedFreq));
                        break;

                    case FilterSlope::Slope12dB:
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.7071067811865475 * clampedQ));
                        break;

                    case FilterSlope::Slope18dB:
                        addStage4(ArrayCoeffs::makeFirstOrderHighPass(sampleRate, clampedFreq));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 1.0 * qScale));
                        break;

                    case FilterSlope::Slope24dB:
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.5411961001461970 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 1.3065629648763766 * qScale));
                        break;

                    case FilterSlope::Slope30dB:
                        addStage4(ArrayCoeffs::makeFirstOrderHighPass(sampleRate, clampedFreq));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.6180339887498949 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 1.6180339887498949 * qScale));
                        break;

                    case FilterSlope::Slope36dB:
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.5176380902050415 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.7071067811865475 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 1.9318516525781366 * qScale));
                        break;

                    case FilterSlope::Slope48dB:
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.5097955791041592 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.6013448869350453 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 0.8999762231364156 * qScale));
                        addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, 2.5629154477415055 * qScale));
                        break;

                    case FilterSlope::Slope72dB:
                    {
                        static constexpr double qVals[6] = {
                            0.5043144802900765, 0.5411961001461970, 0.6277250085686217,
                            0.8206787908286603, 1.3065629648763766, 3.8306487877701944
                        };
                        for (int k = 0; k < 6; ++k)
                            addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, qVals[k]));
                        break;
                    }

                    case FilterSlope::Slope96dB:
                    {
                        static constexpr double qVals[8] = {
                            0.5024192861881557, 0.5198421004224355, 0.5608384772765115, 0.6377346909270577,
                            0.7797735580597517, 1.0649980550900733, 1.7247448713915890, 5.1011486186891550
                        };
                        for (int k = 0; k < 8; ++k)
                            addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, qVals[k]));
                        break;
                    }

                    case FilterSlope::Brickwall:
                    default:
                    {
                        static constexpr double qVals[10] = {
                            0.5015459684546086, 0.5142075544542068, 0.5411961001461970, 0.5864134572110790, 0.6575435133282909,
                            0.7698780930654173, 0.9569403357322089, 1.3065629648763766, 2.1418288016866127, 6.3731741226681040
                        };
                        for (int k = 0; k < 10; ++k)
                            addStage6(ArrayCoeffs::makeHighPass(sampleRate, clampedFreq, qVals[k]));
                        break;
                    }
                }

                if (std::abs(gainDb) > 0.01)
                {
                    addStage6(ArrayCoeffs::makePeakFilter(sampleRate, clampedFreq, clampedQ, gainFactor));
                }
                else if (numActiveStages < maxStages)
                {
                    stagesLeft[numActiveStages].reset();
                    stagesRight[numActiveStages].reset();
                }
                break;
            }

            case FilterType::HighCut:
            {
                switch (currentParams.slope)
                {
                    case FilterSlope::Slope6dB:
                        addStage4(ArrayCoeffs::makeFirstOrderLowPass(sampleRate, clampedFreq));
                        break;

                    case FilterSlope::Slope12dB:
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.7071067811865475 * clampedQ));
                        break;

                    case FilterSlope::Slope18dB:
                        addStage4(ArrayCoeffs::makeFirstOrderLowPass(sampleRate, clampedFreq));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 1.0 * qScale));
                        break;

                    case FilterSlope::Slope24dB:
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.5411961001461970 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 1.3065629648763766 * qScale));
                        break;

                    case FilterSlope::Slope30dB:
                        addStage4(ArrayCoeffs::makeFirstOrderLowPass(sampleRate, clampedFreq));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.6180339887498949 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 1.6180339887498949 * qScale));
                        break;

                    case FilterSlope::Slope36dB:
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.5176380902050415 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.7071067811865475 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 1.9318516525781366 * qScale));
                        break;

                    case FilterSlope::Slope48dB:
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.5097955791041592 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.6013448869350453 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 0.8999762231364156 * qScale));
                        addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, 2.5629154477415055 * qScale));
                        break;

                    case FilterSlope::Slope72dB:
                    {
                        static constexpr double qVals[6] = {
                            0.5043144802900765, 0.5411961001461970, 0.6277250085686217,
                            0.8206787908286603, 1.3065629648763766, 3.8306487877701944
                        };
                        for (int k = 0; k < 6; ++k)
                            addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, qVals[k]));
                        break;
                    }

                    case FilterSlope::Slope96dB:
                    {
                        static constexpr double qVals[8] = {
                            0.5024192861881557, 0.5198421004224355, 0.5608384772765115, 0.6377346909270577,
                            0.7797735580597517, 1.0649980550900733, 1.7247448713915890, 5.1011486186891550
                        };
                        for (int k = 0; k < 8; ++k)
                            addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, qVals[k]));
                        break;
                    }

                    case FilterSlope::Brickwall:
                    default:
                    {
                        static constexpr double qVals[10] = {
                            0.5015459684546086, 0.5142075544542068, 0.5411961001461970, 0.5864134572110790, 0.6575435133282909,
                            0.7698780930654173, 0.9569403357322089, 1.3065629648763766, 2.1418288016866127, 6.3731741226681040
                        };
                        for (int k = 0; k < 10; ++k)
                            addStage6(ArrayCoeffs::makeLowPass(sampleRate, clampedFreq, qVals[k]));
                        break;
                    }
                }

                if (std::abs(gainDb) > 0.01)
                {
                    addStage6(ArrayCoeffs::makePeakFilter(sampleRate, clampedFreq, clampedQ, gainFactor));
                }
                else if (numActiveStages < maxStages)
                {
                    stagesLeft[numActiveStages].reset();
                    stagesRight[numActiveStages].reset();
                }
                break;
            }

            case FilterType::LowShelf:
                addStage6(ArrayCoeffs::makeLowShelf(sampleRate, clampedFreq, clampedQ, gainFactor));
                break;

            case FilterType::HighShelf:
                addStage6(ArrayCoeffs::makeHighShelf(sampleRate, clampedFreq, clampedQ, gainFactor));
                break;

            case FilterType::Notch:
                addStage6(ArrayCoeffs::makeNotch(sampleRate, clampedFreq, clampedQ));
                break;

            case FilterType::BandPass:
                addStage6(ArrayCoeffs::makeBandPass(sampleRate, clampedFreq, clampedQ));
                break;

            case FilterType::TiltShelf:
            {
                const double halfGain = gainDb * 0.5;
                addStage6(ArrayCoeffs::makeLowShelf(sampleRate, clampedFreq, clampedQ, std::pow(10.0, -halfGain / 20.0)));
                addStage6(ArrayCoeffs::makeHighShelf(sampleRate, clampedFreq, clampedQ, std::pow(10.0, halfGain / 20.0)));
                break;
            }

            case FilterType::FlatTilt:
            {
                // 3-stage distributed HighShelf cascade at (f0/4, f0, f0*4) + exact -gainDb/2 pivot gain
                // Matches calculateAnalogMagnitude() 1:1 with exact 0.000 dB pivot at f0
                const double stageGainLinear = std::pow(10.0, (gainDb / 3.0) / 20.0);
                const double pivotScale = std::pow(10.0, -gainDb / 40.0);
                const double tiltQ = juce::jlimit(0.25, 2.0, clampedQ * 0.45);
                const double f1 = juce::jlimit(10.0, maxSafeFreq, clampedFreq * 0.25);
                const double f2 = juce::jlimit(10.0, maxSafeFreq, clampedFreq);
                const double f3 = juce::jlimit(10.0, maxSafeFreq, clampedFreq * 4.0);

                auto c1 = ArrayCoeffs::makeHighShelf(sampleRate, f1, tiltQ, stageGainLinear);
                c1[0] *= pivotScale;
                c1[1] *= pivotScale;
                c1[2] *= pivotScale;
                addStage6(c1);
                addStage6(ArrayCoeffs::makeHighShelf(sampleRate, f2, tiltQ, stageGainLinear));
                addStage6(ArrayCoeffs::makeHighShelf(sampleRate, f3, tiltQ, stageGainLinear));
                break;
            }

            case FilterType::AllPass:
            {
                const int numStages = getAllPassStageCount(currentParams.slope);
                for (int s = 0; s < numStages; ++s)
                    addStage6(ArrayCoeffs::makeAllPass(sampleRate, clampedFreq, clampedQ));
                break;
            }

            default:
                break;
        }
    }

    inline void processRange(float* ch0, float* ch1, size_t offset, size_t count) noexcept
    {
        const size_t stagesToProcess = std::min(numActiveStages, maxStages);
        const size_t end = offset + count;

        switch (currentParams.stereoPlacement)
        {
            case StereoPlacement::Left:
            {
                for (size_t s = 0; s < stagesToProcess; ++s)
                {
                    auto& st = stagesLeft[s];
                    for (size_t i = offset; i < end; ++i)
                        ch0[i] = static_cast<float>(st.processSample(static_cast<double>(ch0[i])));
                }
                break;
            }

            case StereoPlacement::Right:
            {
                if (ch1 != nullptr)
                {
                    for (size_t s = 0; s < stagesToProcess; ++s)
                    {
                        auto& st = stagesRight[s];
                        for (size_t i = offset; i < end; ++i)
                            ch1[i] = static_cast<float>(st.processSample(static_cast<double>(ch1[i])));
                    }
                }
                break;
            }

            case StereoPlacement::Mid:
            {
                if (ch1 != nullptr)
                {
                    for (size_t i = offset; i < end; ++i)
                    {
                        double mid = 0.5 * (static_cast<double>(ch0[i]) + static_cast<double>(ch1[i]));
                        const double side = 0.5 * (static_cast<double>(ch0[i]) - static_cast<double>(ch1[i]));
                        for (size_t s = 0; s < stagesToProcess; ++s)
                            mid = stagesLeft[s].processSample(mid);
                        ch0[i] = static_cast<float>(mid + side);
                        ch1[i] = static_cast<float>(mid - side);
                    }
                }
                else
                {
                    for (size_t s = 0; s < stagesToProcess; ++s)
                    {
                        auto& st = stagesLeft[s];
                        for (size_t i = offset; i < end; ++i)
                            ch0[i] = static_cast<float>(st.processSample(static_cast<double>(ch0[i])));
                    }
                }
                break;
            }

            case StereoPlacement::Side:
            {
                if (ch1 != nullptr)
                {
                    for (size_t i = offset; i < end; ++i)
                    {
                        const double mid = 0.5 * (static_cast<double>(ch0[i]) + static_cast<double>(ch1[i]));
                        double side = 0.5 * (static_cast<double>(ch0[i]) - static_cast<double>(ch1[i]));
                        for (size_t s = 0; s < stagesToProcess; ++s)
                            side = stagesRight[s].processSample(side);
                        ch0[i] = static_cast<float>(mid + side);
                        ch1[i] = static_cast<float>(mid - side);
                    }
                }
                break;
            }

            case StereoPlacement::Stereo:
            default:
            {
                for (size_t s = 0; s < stagesToProcess; ++s)
                {
                    auto& stL = stagesLeft[s];
                    for (size_t i = offset; i < end; ++i)
                        ch0[i] = static_cast<float>(stL.processSample(static_cast<double>(ch0[i])));

                    if (ch1 != nullptr)
                    {
                        auto& stR = stagesRight[s];
                        for (size_t i = offset; i < end; ++i)
                            ch1[i] = static_cast<float>(stR.processSample(static_cast<double>(ch1[i])));
                    }
                }
                break;
            }
        }
    }

    inline void processSoloRange(float* ch0, float* ch1, size_t offset, size_t count) noexcept
    {
        const size_t stagesToProcess = std::min(numActiveStages, maxStages);
        const size_t end = offset + count;

        switch (currentParams.stereoPlacement)
        {
            case StereoPlacement::Mid:
            {
                for (size_t i = offset; i < end; ++i)
                {
                    double mid = (ch1 != nullptr)
                        ? (0.5 * (static_cast<double>(ch0[i]) + static_cast<double>(ch1[i])))
                        : static_cast<double>(ch0[i]);
                    for (size_t s = 0; s < stagesToProcess; ++s)
                        mid = stagesLeft[s].processSample(mid);
                    const float out = static_cast<float>(mid);
                    ch0[i] = out;
                    if (ch1 != nullptr) ch1[i] = out;
                }
                break;
            }

            case StereoPlacement::Side:
            {
                if (ch1 != nullptr)
                {
                    for (size_t i = offset; i < end; ++i)
                    {
                        double side = 0.5 * (static_cast<double>(ch0[i]) - static_cast<double>(ch1[i]));
                        for (size_t s = 0; s < stagesToProcess; ++s)
                            side = stagesLeft[s].processSample(side);
                        const float out = static_cast<float>(side);
                        ch0[i] = out;
                        ch1[i] = out;
                    }
                }
                else
                {
                    for (size_t i = offset; i < end; ++i)
                        ch0[i] = 0.0f;
                }
                break;
            }

            case StereoPlacement::Left:
            {
                for (size_t s = 0; s < stagesToProcess; ++s)
                {
                    auto& st = stagesLeft[s];
                    for (size_t i = offset; i < end; ++i)
                        ch0[i] = static_cast<float>(st.processSample(static_cast<double>(ch0[i])));
                }
                if (ch1 != nullptr)
                {
                    for (size_t i = offset; i < end; ++i)
                        ch1[i] = 0.0f;
                }
                break;
            }

            case StereoPlacement::Right:
            {
                if (ch1 != nullptr)
                {
                    for (size_t s = 0; s < stagesToProcess; ++s)
                    {
                        auto& st = stagesRight[s];
                        for (size_t i = offset; i < end; ++i)
                            ch1[i] = static_cast<float>(st.processSample(static_cast<double>(ch1[i])));
                    }
                }
                for (size_t i = offset; i < end; ++i)
                    ch0[i] = 0.0f;
                break;
            }

            case StereoPlacement::Stereo:
            default:
            {
                for (size_t s = 0; s < stagesToProcess; ++s)
                {
                    auto& stL = stagesLeft[s];
                    for (size_t i = offset; i < end; ++i)
                        ch0[i] = static_cast<float>(stL.processSample(static_cast<double>(ch0[i])));

                    if (ch1 != nullptr)
                    {
                        auto& stR = stagesRight[s];
                        for (size_t i = offset; i < end; ++i)
                            ch1[i] = static_cast<float>(stR.processSample(static_cast<double>(ch1[i])));
                    }
                }
                break;
            }
        }
    }

    std::array<DoubleBiquad, maxStages> stagesLeft;
    std::array<DoubleBiquad, maxStages> stagesRight;
    size_t numActiveStages = 0;

    double sampleRate = 44100.0;
    uint32_t numChannels = 2;
    BandParameters currentParams;

    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> smoothFreq;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothGainDb;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> smoothQ;
    bool hasInitializedSmoothers = false;
};
