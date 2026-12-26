#pragma once
#include "esp_err.h"
#include "robot_display.h"
#include "sdkconfig.h"

#ifdef CONFIG_NUCLEA_PIEZO_ENABLED
#include "esp_adc/adc_oneshot.h"

// Samples the piezo with the ADC every 20 ms and measures the peak-to-peak
// amplitude of a short burst, so noise on the pin does not look like a knock
// (edge counting could not tell them apart). Logs amplitude for calibration.
class PiezoSensor {
public:
    esp_err_t Start(RobotDisplay* display);
private:
    static void Entry(void* context);
    void Run();
    unsigned Amplitude();
    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_channel_t channel_ = ADC_CHANNEL_0;
    RobotDisplay* display_ = nullptr;
};
#else
class PiezoSensor {
public:
    esp_err_t Start(RobotDisplay*) { return ESP_OK; }
};
#endif
