#!/usr/bin/env python3
"""Protect startup ordering, PID ownership, and optional runtime APIs."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
MAIN = (ROOT / "payload/gc_main.c").read_text()


class PidFileContract(unittest.TestCase):
    def test_startup_never_signals_a_pid_loaded_from_disk(self):
        self.assertNotIn("kill(old, SIGTERM)", MAIN)
        self.assertNotIn("Killing prev pid=", MAIN)
        self.assertIn("runtime_instance_acquire_report(PID_PATH", MAIN)

    def test_instance_lock_is_held_and_released_by_its_owner(self):
        instance = (ROOT / "payload/runtime_instance.c").read_text()
        self.assertIn("flock(fd, LOCK_EX | LOCK_NB)", instance)
        self.assertIn("kill(existing_pid, 0)", instance)
        self.assertNotIn("SIGTERM", instance)
        release_start = MAIN.index("static int remove_pid_file_if_owned(void) {")
        release_end = MAIN.index("\n}", release_start)
        self.assertIn("runtime_instance_release(PID_PATH, fd)",
                      MAIN[release_start:release_end])

    def test_pid_lock_is_acquired_before_privileged_runtime_setup(self):
        acquire = MAIN.index("runtime_instance_acquire_report(PID_PATH")
        user_service = MAIN.index("sceUserServiceInitialize(NULL)")
        privilege = MAIN.index("elevate_credentials()")
        self.assertLess(acquire, user_service)
        self.assertLess(acquire, privilege)

    def test_work_directory_is_prepared_before_pid_lock(self):
        prepare = MAIN.index("runtime_workdir_prepare(LOG_DIR")
        acquire = MAIN.index("runtime_instance_acquire_report(PID_PATH")
        self.assertLess(prepare, acquire)

    def test_log_rotation_requires_owned_pid_lock(self):
        acquire = MAIN.index("runtime_instance_acquire_report(PID_PATH")
        reset = MAIN.index("ghostpad_status_log_reset(", acquire)
        self.assertLess(acquire, reset)
        self.assertIn("runtime_log_open_after_lock(LOG_DIR, g_pid_lock_fd", MAIN)
        self.assertNotIn('rename(LOG_PATH, LOG_PATH ".prev")', MAIN)

    def test_file_log_failure_falls_back_to_kernel_log_without_blocking_core(self):
        acquire = MAIN.index("runtime_instance_acquire_report(PID_PATH")
        reset = MAIN.index("ghostpad_status_log_reset(", acquire)
        notification = MAIN.index('ret = notify("SteamController-PS5: starting', reset)
        logger = MAIN[reset:notification]
        self.assertIn('startup_klog_storage("logging", &g_log_open_status)', logger)
        self.assertIn("continuing with kernel and memory diagnostics", logger)
        self.assertNotIn("return 1", logger)
        self.assertIn('klog_printf("%s", buf)', MAIN)

    def test_startup_stages_keep_the_required_order(self):
        acquire = MAIN.index("runtime_instance_acquire_report(PID_PATH")
        positions = [
            acquire,
            MAIN.index("ghostpad_status_log_reset(", acquire),
            MAIN.index('ret = notify("SteamController-PS5: starting'),
            MAIN.index("webui_start(notify_str)"),
            MAIN.index("pthread_create(&g_manager_tid"),
        ]
        self.assertEqual(positions, sorted(positions))

    def test_optional_remote_setting_has_no_elf_symbol_import(self):
        self.assertNotIn("scePadVirtualDeviceGetRemoteSetting(", MAIN)
        self.assertIn('dlopen("libScePad.sprx"', MAIN)
        self.assertIn("runtime_remote_setting_resolve(remote_setting_lookup", MAIN)
        self.assertIn("runtime_remote_setting_poll(", MAIN)
        self.assertIn("vibration forwarding disabled; controller remains active", MAIN)

    def test_remote_rumble_is_stopped_when_controller_link_becomes_inactive(self):
        loop_start = MAIN.index("main_loop: ;")
        loop_end = MAIN.index("reinit:", loop_start)
        loop = MAIN[loop_start:loop_end]
        self.assertIn("runtime_remote_setting_stop_if_inactive", loop)
        self.assertIn("sc2_link && !sc2_parked && !sc2_pause_is_active()", loop)

    def test_notification_errors_are_logged_without_blocking_startup(self):
        start = MAIN.index('ret = notify("SteamController-PS5: starting')
        next_stage = MAIN.index("load_runtime_policy(&g_runtime_policy)", start)
        self.assertLess(start, next_stage)
        notify = MAIN.index("static int notify(")
        notify_end = MAIN.index("/* Connection notices", notify)
        self.assertIn('startup_klog_error("notification/send"', MAIN[notify:notify_end])
        self.assertIn("startup stage=notification failed", MAIN)
        self.assertIn("strerror(error)", MAIN[notify:notify_end])

    def test_early_native_startup_failures_report_stage_errno_and_result(self):
        self.assertIn('startup_klog_error("slot-registry/init", registry_error)', MAIN)
        self.assertIn('fail_startup("credentials/elevate"', MAIN)
        self.assertIn('fail_startup("pad/init"', MAIN)
        self.assertIn('fail_startup("pad/set-process-privilege"', MAIN)
        self.assertIn('startup stage=user-service/initialize failed result=', MAIN)

    def test_optional_webui_and_tile_attempt_do_not_gate_controller_manager(self):
        webui = MAIN.index("ret = webui_start(notify_str)")
        manager = MAIN.index("pthread_create(&g_manager_tid", webui)
        webui_block = MAIN[webui:manager]
        self.assertIn("webui/start failed", webui_block)
        self.assertIn("controller startup continues", webui_block)
        self.assertNotIn("return 1", webui_block)
        self.assertIn("startup stage=controller-manager starting", MAIN[manager - 140:manager])
        page = (ROOT / "payload/webui.c").read_text()
        self.assertIn("pthread_create(&g_tile_thread,NULL,automatic_tile_thread,NULL)", page)
        self.assertIn("tile: stage=worker-create failed", page)
        self.assertIn("WebUI/controller continue", page)


if __name__ == "__main__":
    unittest.main()
