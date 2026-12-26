from pathlib import Path

MAIN = Path(__file__).resolve().parents[1] / "main"


def test_busy_request_disables_new_wakeword_and_does_not_cancel():
    app = (MAIN / "app_main.cc").read_text()
    assert "upload_worker.Interruptible()" not in app
    assert "upload_worker.Cancel();" not in app
    assert "restart_pending" not in app
    guarded = app.split("if (upload_worker.Busy()) {", 1)[1].split("}", 1)[0]
    assert "filled = samples_since_inference = 0;" in guarded
    assert "gate.ResetConfirmation();" in guarded
    assert "continue;" in guarded
    assert app.index("capture.ReadPcm16") < app.index("if (upload_worker.Busy()) {") < app.index("detector.Infer")


def test_wake_display_is_scheduled_before_start_sound_or_recording():
    app = (MAIN / "app_main.cc").read_text().split("if (gate.Accept(score, now)) {", 1)[1]
    assert app.count("display.Wake();") == 1
    assert app.index("display.Wake();") < app.index("upload_worker.StartCue(RecordingCue::kOn)")
    assert app.index("display.Wake();") < app.index("recorder.Start(")


def test_cancellation_wakes_socket_without_cross_thread_client_cleanup():
    source = (MAIN / "upload_cancellation.cc").read_text()
    assert "shutdown(socket_, SHUT_RDWR)" in source
    assert "esp_http_client_cleanup" not in source
    assert "close(socket_" not in source
    assert "xSemaphoreTake" in source


def test_uploader_checks_cancel_before_parsing_and_releases_socket_before_cleanup():
    source = (MAIN / "audio_uploader.cc").read_text()
    assert "HTTP_EVENT_ON_CONNECTED" in source
    assert "HTTP_EVENT_DISCONNECTED" in source
    assert "PublishSocket(esp_http_client_get_socket" in source
    assert "cancellation->Cancelled()" in source
    assert source.rindex("DetachSocket()") < source.rindex("esp_http_client_cleanup(client)")


def test_consumer_stop_is_nonblocking_and_does_not_consume_producer_ack():
    source = (MAIN / "audio_speaker.h").read_text()
    assert "void RequestStop() { abort_ = true; }" in source
    worker = (MAIN / "audio_upload_worker.cc").read_text()
    assert "cancellation_.Cancel();" in worker
    assert "speaker_.RequestStop();" in worker
    assert "cancellation_.Reset();" in worker


def test_inference_runs_on_other_core_than_speaker_and_upload():
    source = (MAIN / "app_main.cc").read_text()
    assert '"nuclea", CONFIG_ESP_MAIN_TASK_STACK_SIZE' in source
    assert "nullptr, 4, nullptr, 1)" in source
