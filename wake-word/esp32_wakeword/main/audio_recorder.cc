#include "audio_recorder.h"
#include "recording_window.h"

#include <algorithm>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "sdkconfig.h"

namespace {
constexpr const char* kTag = "AUDIO_RECORDER";
static_assert(CONFIG_NUCLEA_MIN_RECORDING_MS <= CONFIG_NUCLEA_MAX_RECORDING_MS,
              "Base recording duration cannot exceed maximum duration");
static_assert(CONFIG_NUCLEA_MAX_RECORDING_MS <= 12000,
              "Recording cannot exceed twelve seconds");
}

AudioRecorder::~AudioRecorder() {
    heap_caps_free(samples_);
}

esp_err_t AudioRecorder::Init() {
    if (!esp_psram_is_initialized()) {
        ESP_LOGE(kTag, "PSRAM nao inicializada");
        return ESP_ERR_INVALID_STATE;
    }
    capacity_ = (kSampleRate * CONFIG_NUCLEA_MAX_RECORDING_MS) / 1000;
    samples_ = static_cast<int16_t*>(
        heap_caps_malloc(capacity_ * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (samples_ == nullptr) return ESP_ERR_NO_MEM;
    ESP_LOGI(kTag, "Buffer PSRAM pronto: %u bytes",
             static_cast<unsigned>(capacity_ * sizeof(int16_t)));
    return ESP_OK;
}

esp_err_t AudioRecorder::Start(const int16_t* pre_roll, size_t pre_roll_samples, int64_t /*now_ms*/,
                              float wake_dbfs, float noise_dbfs) {
    if (samples_ == nullptr || pre_roll == nullptr) return ESP_ERR_INVALID_STATE;
    sample_count_ = std::min(pre_roll_samples, capacity_);
    std::memcpy(samples_, pre_roll + (pre_roll_samples - sample_count_),
                sample_count_ * sizeof(int16_t));
    last_activity_sample_ = sample_count_;
    activity_.Configure(wake_dbfs, noise_dbfs, CONFIG_NUCLEA_SILENCE_DBFS);
    recording_ = true;
    ESP_LOGI(kTag, "Atividade adaptativa: wake=%.1f ambiente=%.1f on=%.1f off=%.1f dBFS confirmacao=100ms",
             static_cast<double>(wake_dbfs), static_cast<double>(noise_dbfs),
             static_cast<double>(activity_.OnDbfs()), static_cast<double>(activity_.OffDbfs()));
    return ESP_OK;
}

RecordingResult AudioRecorder::Append(const int16_t* samples, size_t count, float rms_dbfs,
                                      int64_t /*now_ms*/) {
    if (!recording_ || samples == nullptr) return RecordingResult::kBufferFull;
    if (count == 0) return RecordingResult::kContinue;
    const auto step = AdvanceRecording(
        sample_count_, count, activity_.Observe(rms_dbfs, count),
        last_activity_sample_, (kSampleRate * CONFIG_NUCLEA_MIN_RECORDING_MS) / 1000,
        (kSampleRate * CONFIG_NUCLEA_SILENCE_MS) / 1000, capacity_);
    std::memcpy(samples_ + sample_count_, samples, step.copied * sizeof(int16_t));
    sample_count_ += step.copied;
    last_activity_sample_ = step.last_activity;
    if (step.finished) {
        recording_ = false;
        return step.maximum ? RecordingResult::kMaximumDuration : RecordingResult::kSilence;
    }
    return RecordingResult::kContinue;
}

void AudioRecorder::Reset() {
    activity_.Reset();
    recording_ = false;
    sample_count_ = 0;
    last_activity_sample_ = 0;
}
