#include "recording_activity.h"
#include "recording_window.h"

namespace {
constexpr bool QuietRoomAndFarVoice() {
    RecordingActivity activity;
    activity.Configure(-40, -60, -32);
    if (activity.OnDbfs() != -50 || activity.OffDbfs() != -53) return false;
    for (int n = 0; n < 4; ++n)
        if (activity.Observe(-45, 320)) return false;
    return activity.Observe(-45, 320) && !activity.Observe(-60, 320);
}
constexpr bool NoiseAndClicksDoNotExtend() {
    RecordingActivity activity;
    activity.Configure(-20, -35, -32);
    if (activity.OnDbfs() != -27 || activity.OffDbfs() != -30) return false;
    for (int n = 0; n < 500; ++n) {
        const float db = n % 20 == 0 ? -15 : -35;
        if (activity.Observe(db, 320)) return false;
    }
    return true;
}
constexpr bool HysteresisDoesNotLatchNoise() {
    RecordingActivity activity;
    activity.Configure(-20, -35, -32);
    for (int n = 0; n < 5; ++n) activity.Observe(-20, 320);
    if (!activity.Observe(-29, 320)) return false;
    if (activity.Observe(-31, 320)) return false;
    return !activity.Observe(-29, 320);
}
constexpr bool SamplesNotCallsDetermineConfirmation() {
    RecordingActivity activity;
    activity.Configure(-20, -60, -32);
    if (activity.Observe(-20, 1599)) return false;
    if (!activity.Observe(-20, 1)) return false;
    activity.Reset();
    return !activity.Observe(-20, 320) && !activity.Observe(-20, 0);
}
constexpr bool NoiseFloorResistsShortSpeech() {
    AmbientNoise noise;
    for (int i = 0; i < 100; ++i) noise.Observe(-55);
    for (int i = 0; i < 50; ++i) noise.Observe(-20);
    if (noise.Dbfs() != -55) return false;
    for (int i = 0; i < 100; ++i) noise.Observe(-35);
    return noise.Dbfs() == -35;
}
constexpr bool NoiseEndsAtThreeSeconds() {
    RecordingActivity activity;
    activity.Configure(-20, -35, -32);
    size_t count = 0, last = 0;
    while (count < 192000) {
        auto step = AdvanceRecording(count, 320, activity.Observe(-34, 320),
                                     last, 48000, 24000, 192000);
        count += step.copied;
        last = step.last_activity;
        if (step.finished) return count == 48000 && !step.maximum;
    }
    return false;
}
constexpr bool RealSpeechKeepsTwelveSecondLimit() {
    RecordingActivity activity;
    activity.Configure(-20, -40, -32);
    size_t count = 0, last = 0;
    while (count < 192000) {
        auto step = AdvanceRecording(count, 320, activity.Observe(-21, 320),
                                     last, 48000, 24000, 192000);
        count += step.copied;
        last = step.last_activity;
        if (step.finished) return count == 192000 && step.maximum;
    }
    return false;
}
static_assert(QuietRoomAndFarVoice(), "Wakeword level must support a quiet/distant voice");
static_assert(NoiseAndClicksDoNotExtend(), "Ambient noise and isolated spikes must not renew recording");
static_assert(HysteresisDoesNotLatchNoise(), "Hysteresis must release and require fresh confirmation");
static_assert(SamplesNotCallsDetermineConfirmation(), "Activity must require 100ms of actual PCM");
static_assert(NoiseFloorResistsShortSpeech(), "Noise floor must use a robust rolling percentile");
static_assert(NoiseEndsAtThreeSeconds(), "Background noise must not extend the base duration");
static_assert(RealSpeechKeepsTwelveSecondLimit(), "Adaptive activity cannot exceed the recording maximum");
}
