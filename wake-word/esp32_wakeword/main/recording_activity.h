#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

inline float PcmRmsDbfs(const int16_t* samples, size_t count) {
    if (!samples || !count) return -120.0f;
    int64_t energy = 0;
    for (size_t i = 0; i < count; ++i)
        energy += static_cast<int64_t>(samples[i]) * samples[i];
    return energy ? 10.0f * std::log10(static_cast<float>(energy) /
                                     (static_cast<float>(count) * 32768.0f * 32768.0f)) : -120.0f;
}

class AmbientNoise {
public:
    constexpr void Observe(float dbfs) {
        if (!(dbfs >= -120 && dbfs <= 0)) return;
        levels_[next_] = static_cast<uint8_t>(std::clamp(dbfs, -100.0f, 0.0f) + 100);
        next_ = (next_ + 1) % kCapacity;
        if (count_ < kCapacity) ++count_;
    }
    constexpr float Dbfs() const {
        if (count_ < 25) return -60;
        uint8_t histogram[101] = {};
        for (size_t i = 0; i < count_; ++i) ++histogram[levels_[i]];
        const size_t rank = (count_ + 4) / 5;
        size_t accumulated = 0;
        for (size_t i = 0; i < 101; ++i) {
            accumulated += histogram[i];
            if (accumulated >= rank) return static_cast<float>(i) - 100;
        }
        return -60;
    }
private:
    static constexpr size_t kCapacity = 100;  // Two seconds of 20-ms idle frames.
    uint8_t levels_[kCapacity] = {};
    size_t next_ = 0, count_ = 0;
};

// An energy gate for extending recordings, not a speech classifier or wakeword gate.
class RecordingActivity {
public:
    constexpr void Configure(float wake_dbfs, float noise_dbfs, float fallback_dbfs) {
        float threshold = Valid(wake_dbfs) ? wake_dbfs - 10 : fallback_dbfs;
        if (Valid(noise_dbfs)) threshold = std::max(threshold, noise_dbfs + 8);
        if (!(threshold >= -120 && threshold <= 8)) threshold = -32;
        on_dbfs_ = std::clamp(threshold, -65.0f, 0.0f);
        off_dbfs_ = on_dbfs_ - 3;
        Reset();
    }
    constexpr void Reset() { confirmed_samples_ = 0; active_ = false; }
    constexpr float OnDbfs() const { return on_dbfs_; }
    constexpr float OffDbfs() const { return off_dbfs_; }
    constexpr bool Observe(float dbfs, size_t samples) {
        if (!samples) return false;
        if (!(dbfs >= -120 && dbfs <= 0) || dbfs < off_dbfs_) {
            Reset();
            return false;
        }
        if (active_) return true;
        if (dbfs < on_dbfs_) {
            confirmed_samples_ = 0;
            return false;
        }
        confirmed_samples_ += std::min(samples, kConfirmSamples - confirmed_samples_);
        active_ = confirmed_samples_ == kConfirmSamples;
        return active_;
    }
private:
    static constexpr bool Valid(float value) { return value >= -100 && value <= 0; }
    static constexpr size_t kConfirmSamples = 1600;  // 100 ms at 16 kHz.
    float on_dbfs_ = -32, off_dbfs_ = -35;
    size_t confirmed_samples_ = 0;
    bool active_ = false;
};
