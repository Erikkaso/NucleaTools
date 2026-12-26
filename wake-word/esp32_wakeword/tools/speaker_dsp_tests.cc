#include "speaker_dsp.h"

namespace {
// MakeConfig(24000, 150, 100, 6, -3, 80), precomputed: std::cos/exp are not constexpr.
constexpr SpeakerDsp::Config kDefault{0.97261390f, -1.94522780f, 0.97261390f,
                                      -1.94447766f, 0.94597794f, 1.99526231f,
                                      23197.26f, 0.99947930f};

// One 600 Hz cycle at 24 kHz, amplitude 4000 (about -18 dBFS): typical speech level.
constexpr int16_t kSine[40] = {0, 626, 1236, 1816, 2351, 2828, 3236, 3564, 3804, 3951, 4000, 3951, 3804, 3564, 3236, 2828, 2351, 1816, 1236, 626, 0, -626, -1236, -1816, -2351, -2828, -3236, -3564, -3804, -3951, -4000, -3951, -3804, -3564, -3236, -2828, -2351, -1816, -1236, -626};

constexpr int Abs(int value) { return value < 0 ? -value : value; }

constexpr bool FullScaleNeverExceedsCeiling() {
    SpeakerDsp dsp(kDefault);
    for (int n = 0; n < 4800; ++n) {
        const int16_t input = (n / 20) % 2 ? 32767 : -32768;  // 600 Hz square, clipped TTS.
        if (Abs(dsp.Process(input)) > 23198) return false;
    }
    return dsp.MinGain() < 0.5f;
}
constexpr bool QuietSpeechIsBoostedWithoutLimiting() {
    SpeakerDsp dsp(kDefault);
    int peak = 0;
    for (int n = 0; n < 4800; ++n) {
        const int output = Abs(dsp.Process(kSine[n % 40]));
        if (n > 2400 && output > peak) peak = output;
    }
    return dsp.MinGain() == 1.0f && peak > 7600 && peak < 8400;
}
constexpr bool DcAndRumbleAreRemoved() {
    SpeakerDsp dsp(kDefault);
    int16_t output = 0;
    for (int n = 0; n < 4800; ++n) output = dsp.Process(8000);
    return Abs(output) < 50;
}
constexpr bool GainRecoversAfterPeak() {
    SpeakerDsp dsp(kDefault);
    for (int n = 0; n < 240; ++n) dsp.Process((n / 20) % 2 ? 32767 : -32768);
    int peak = 0;
    for (int n = 0; n < 9600; ++n) {
        const int output = Abs(dsp.Process(kSine[n % 40]));
        if (n > 7200 && output > peak) peak = output;
    }
    return peak > 7600;
}
constexpr bool BypassKeepsSamples() {
    SpeakerDsp dsp;
    return dsp.Process(32767) == 32767 && dsp.Process(-32768) == -32768 &&
           dsp.Process(1234) == 1234;
}
}

static_assert(FullScaleNeverExceedsCeiling(), "limiter must hold peaks under the ceiling");
static_assert(QuietSpeechIsBoostedWithoutLimiting(), "boost must reach quiet speech untouched");
static_assert(DcAndRumbleAreRemoved(), "high-pass must remove DC");
static_assert(GainRecoversAfterPeak(), "limiter must release after a peak");
static_assert(BypassKeepsSamples(), "default DSP must be transparent");
