from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_minimum_recording_is_two_seconds_in_active_and_default_configs():
    for name in ("sdkconfig", "sdkconfig.defaults"):
        assert "CONFIG_NUCLEA_MIN_RECORDING_MS=2000" in (ROOT / name).read_text()
    menu = (ROOT / "main/Kconfig.projbuild").read_text().split("config NUCLEA_MIN_RECORDING_MS", 1)[1].split("config ", 1)[0]
    assert "default 2000" in menu


def test_recorder_uses_confirmed_adaptive_activity_instead_of_fixed_threshold():
    source = (ROOT / "main/audio_recorder.cc").read_text()
    assert "activity_.Configure(wake_dbfs, noise_dbfs" in source
    assert "activity_.Observe(rms_dbfs, count)" in source
    assert "rms_dbfs >= static_cast<float>(CONFIG_NUCLEA_SILENCE_DBFS)" not in source


def test_wake_level_and_noise_are_preserved_across_start_cue_and_cancellation():
    app = (ROOT / "main/app_main.cc").read_text()
    assert "PcmRmsDbfs(audio_window, kWindowSamples)" in app
    assert "noise_dbfs = ambient_noise.Dbfs();" in app
    assert app.count("wake_dbfs, noise_dbfs") == 2
    assert "!upload_worker.Busy() && !recorder.IsRecording() && recording_start_at == 0" in app
    assert app.index("if (NowMs() < playback_cooldown_until) continue;") < app.index("ambient_noise.Observe")


def test_activity_cases_are_compiled_into_the_firmware():
    source = (ROOT / "main/CMakeLists.txt").read_text()
    assert '"../tools/recording_activity_tests.cc"' in source
