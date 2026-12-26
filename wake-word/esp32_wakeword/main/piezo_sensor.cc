#include "piezo_sensor.h"
#ifdef CONFIG_NUCLEA_PIEZO_ENABLED
#include "device_pins.h"
#include "driver/gpio.h"
#include <algorithm>
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "knock_detector.h"
#include "sustained_motion.h"

namespace {
constexpr const char* kTag = "PIEZO";
constexpr int kSampleMs = 20;  // ShakeDetector treats gaps above 100 ms as lost samples.
#ifdef CONFIG_NUCLEA_PIEZO_PULLDOWN
constexpr bool kPulldown = true;
#else
constexpr bool kPulldown = false;
#endif
constexpr int kBurstSamples = 64;  // About 2-3 ms; covers several cycles of the disc's ringing.
}

esp_err_t PiezoSensor::Start(RobotDisplay* display) {
    if (adc_) return ESP_OK;
    display_ = display;
    adc_unit_t unit = ADC_UNIT_1;
    ESP_RETURN_ON_ERROR(adc_oneshot_io_to_channel(DevicePins::kPiezo, &unit, &channel_), kTag,
                        "GPIO sem canal ADC");
    // ADC2 conflicts with Wi-Fi; only ADC1 pins (GPIO 1-10) are usable.
    if (unit != ADC_UNIT_1) return ESP_ERR_NOT_SUPPORTED;
    adc_oneshot_unit_init_cfg_t unit_config = {};
    unit_config.unit_id = unit;
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_config, &adc_), kTag, "ADC unit");
    adc_oneshot_chan_cfg_t channel_config = {};
    channel_config.atten = ADC_ATTEN_DB_12;
    channel_config.bitwidth = ADC_BITWIDTH_DEFAULT;
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(adc_, channel_, &channel_config), kTag, "ADC canal");
    // A floating pin picks up the I2S clocks; the internal pull-down shunts that noise
    // and the ADC still sees a knock, unlike a digital input that needs ~1.4 V.
    gpio_pullup_dis(static_cast<gpio_num_t>(DevicePins::kPiezo));
    if (kPulldown) gpio_pulldown_en(static_cast<gpio_num_t>(DevicePins::kPiezo));
    else gpio_pulldown_dis(static_cast<gpio_num_t>(DevicePins::kPiezo));
    if (xTaskCreatePinnedToCore(Entry, "piezo", 3072, this, 2, nullptr, 0) != pdPASS)
        return ESP_ERR_NO_MEM;
#ifdef CONFIG_NUCLEA_PIEZO_KNOCK_MODE
    ESP_LOGI(kTag, "GPIO %d (ADC), pull-down=%d, limiar=%d, modo batidas: %d em %d ms",
             DevicePins::kPiezo, int(kPulldown), CONFIG_NUCLEA_PIEZO_THRESHOLD,
             CONFIG_NUCLEA_PIEZO_KNOCKS, CONFIG_NUCLEA_PIEZO_KNOCK_WINDOW_MS);
#else
    ESP_LOGI(kTag, "GPIO %d (ADC), limiar=%d, modo chacoalho: minimo %d ms continuos, %d batidas/100ms",
             DevicePins::kPiezo, CONFIG_NUCLEA_PIEZO_THRESHOLD,
             CONFIG_NUCLEA_PIEZO_SHAKE_BUCKETS * 100, CONFIG_NUCLEA_PIEZO_MIN_PULSES);
#endif
    return ESP_OK;
}

// Peak-to-peak ADC counts over a short burst; DC offset cancels out.
unsigned PiezoSensor::Amplitude() {
    int low = 4095, high = 0;
    for (int i = 0; i < kBurstSamples; ++i) {
        int raw = 0;
        if (adc_oneshot_read(adc_, channel_, &raw) != ESP_OK) continue;
        low = std::min(low, raw);
        high = std::max(high, raw);
    }
    return high > low ? static_cast<unsigned>(high - low) : 0;
}

void PiezoSensor::Entry(void* context) { static_cast<PiezoSensor*>(context)->Run(); }

void PiezoSensor::Run() {
#ifdef CONFIG_NUCLEA_PIEZO_KNOCK_MODE
    KnockDetector knocks(CONFIG_NUCLEA_PIEZO_KNOCKS, CONFIG_NUCLEA_PIEZO_KNOCK_WINDOW_MS);
#else
    SustainedMotion motion(CONFIG_NUCLEA_PIEZO_SHAKE_BUCKETS, CONFIG_NUCLEA_PIEZO_MIN_PULSES);
#endif
    unsigned second_pulses = 0, second_strong = 0, second_peak = 0;
    unsigned total_pulses = 0, quiet_seconds = 0;
    int64_t report_at = esp_timer_get_time() / 1000 + 1000;
    // The first reads after power-up are garbage and would count as a knock.
    const int64_t warm_until = esp_timer_get_time() / 1000 + 1500;
    TickType_t wake = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(kSampleMs));
        const int amplitude = static_cast<int>(Amplitude());
        const int64_t now = esp_timer_get_time() / 1000;
        const int count = amplitude >= CONFIG_NUCLEA_PIEZO_THRESHOLD && now >= warm_until ? 1 : 0;
#ifdef CONFIG_NUCLEA_PIEZO_KNOCK_MODE
        const unsigned before = knocks.Knocks();
        const bool strong = knocks.Observe(count > 0, now);
        if (strong) {
            ESP_LOGI(kTag, "Batidas confirmadas (%d em ate %d ms)",
                     CONFIG_NUCLEA_PIEZO_KNOCKS, CONFIG_NUCLEA_PIEZO_KNOCK_WINDOW_MS);
            display_->Shake();
        } else if (knocks.Knocks() > before) {
            ESP_LOGI(kTag, "Batida %u/%d", knocks.Knocks(), CONFIG_NUCLEA_PIEZO_KNOCKS);
        }
#else
        const bool strong = motion.Observe(static_cast<unsigned>(count), now);
        if (strong) {
            ESP_LOGI(kTag, "Chacoalho confirmado");
            display_->Shake();
        }
#endif
        second_pulses += count;
        second_peak = std::max(second_peak, static_cast<unsigned>(amplitude));
        total_pulses += count;
        second_strong += strong;
        if (now >= report_at) {
            // Only report activity, so a quiet sensor does not flood the monitor.
            if (second_pulses) {
                ESP_LOGI(kTag, "amostras acima do limiar=%u amplitude max=%u (limiar %d) forte=%u", second_pulses,
                         second_peak, CONFIG_NUCLEA_PIEZO_THRESHOLD, second_strong);
                quiet_seconds = 0;
            } else if (++quiet_seconds % 5 == 0) {
                ESP_LOGI(kTag, "ativo; sem batidas ha %us (total=%u, amplitude max no periodo=%u)",
                         quiet_seconds, total_pulses, second_peak);
            }
            second_pulses = second_strong = second_peak = 0;
            report_at = now + 1000;
        }
    }
}
#endif
