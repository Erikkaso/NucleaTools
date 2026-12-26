#pragma once
#include <cmath>
#include <cstdint>

// Conditioning for a small speaker on the MAX98357A: a 2nd-order high-pass
// removes bass the driver cannot reproduce (it only wastes amplifier headroom
// and distorts), then a peak limiter holds the boosted signal under a ceiling
// instead of letting it clip at full scale.
class SpeakerDsp {
public:
    struct Config {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;  // Normalized biquad.
        float pre_gain = 1;     // Volume and boost, applied before the filter.
        float ceiling = 32768;  // Limiter output ceiling, in PCM16 units.
        float release = 0;      // Per-sample coefficient toward unity gain.
    };

    // RBJ high-pass, Q = 0.707. highpass_hz == 0 disables the filter.
    static Config MakeConfig(int sample_rate, int highpass_hz, int volume_percent,
                             int boost_db, int ceiling_dbfs, int release_ms) {
        Config config;
        if (highpass_hz > 0) {
            const float w0 = 2.0f * float(M_PI) * highpass_hz / sample_rate;
            const float cosine = std::cos(w0);
            const float alpha = std::sin(w0) / (2.0f * 0.70710678f);
            const float a0 = 1.0f + alpha;
            config.b0 = (1.0f + cosine) / 2.0f / a0;
            config.b1 = -(1.0f + cosine) / a0;
            config.b2 = config.b0;
            config.a1 = -2.0f * cosine / a0;
            config.a2 = (1.0f - alpha) / a0;
        }
        config.pre_gain = volume_percent / 100.0f * std::pow(10.0f, boost_db / 20.0f);
        config.ceiling = 32767.0f * std::pow(10.0f, ceiling_dbfs / 20.0f);
        config.release = std::exp(-1000.0f / (float(release_ms) * sample_rate));
        return config;
    }

    constexpr SpeakerDsp() = default;
    constexpr explicit SpeakerDsp(const Config& config) : config_(config) {}
    constexpr void Reset() { x1_ = x2_ = y1_ = y2_ = 0; gain_ = min_gain_ = 1; }
    // Smallest limiter gain since Reset(); 1 means the limiter never engaged.
    constexpr float MinGain() const { return min_gain_; }

    constexpr int16_t Process(int16_t input) {
        const float x = input * config_.pre_gain;
        const float y = config_.b0 * x + config_.b1 * x1_ + config_.b2 * x2_ -
                        config_.a1 * y1_ - config_.a2 * y2_;
        x2_ = x1_; x1_ = x;
        y2_ = y1_; y1_ = y;
        const float magnitude = y < 0 ? -y : y;
        const float target = magnitude > config_.ceiling ? config_.ceiling / magnitude : 1.0f;
        // Instant attack keeps every sample under the ceiling; release recovers smoothly.
        gain_ = target < gain_ ? target : target + (gain_ - target) * config_.release;
        if (gain_ < min_gain_) min_gain_ = gain_;
        const float output = y * gain_;
        const float rounded = output < 0 ? output - 0.5f : output + 0.5f;
        return rounded >= 32767.0f ? 32767 : rounded <= -32768.0f ? -32768 : int16_t(rounded);
    }

private:
    Config config_;
    float x1_ = 0, x2_ = 0, y1_ = 0, y2_ = 0;
    float gain_ = 1, min_gain_ = 1;
};
