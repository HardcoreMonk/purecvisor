#!/usr/bin/env python3
                                                                            
                                                                             
                                                                           
                                                                                   
                                                                      
                                                                      
import os
import resource
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "tests"))
from test_vm_delete_nvram import active_rule, extract_function              

RUNNING, BLOCKED, PAUSED, SHUTDOWN, SHUTOFF, CRASHED, PMSUSPENDED = 1, 2, 3, 4, 5, 6, 7
                                                                  
ACTIVE = {"running": RUNNING, "blocked": BLOCKED, "paused": PAUSED, "shutdown": SHUTDOWN,
          "crashed": CRASHED, "pmsuspended": PMSUSPENDED}
PATHS = ("zfs", "libvirt", "restore")

PREAMBLE = r'''
#include <gio/gio.h>
#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SNAP_LOG_DOM "snapshot"
#define BACKUP_LOG_DOM "backup"
#define PCV_LOG_WARN(component, ...) ((void)0)
#define PCV_LOG_INFO(component, ...) ((void)0)
/* 가짜 도메인: 상태 하나. 절전·일시정지 게스트는 ACPI 종료 요청에 응답하지 않는다. */
static int fake_state, obeys_shutdown;
static int polls_until_off;   /* 0 보다 크면 그만큼 조회한 뒤 꺼진다 — 종료가 느린 게스트 */
/* 실패 주입: none no-conn unregistered lookup-error lookup-silent query query-after-power destroy destroy-raced
 *           saved(저장 메모리 있음) saved-after-power(우리가 끄는 사이 외부가 managed save) saved-query(조회 실패) */
static const char *fault = "none";
static int power_requested, conns_held, doms_held, snaps_held, disk_locks_held;
static virError last_error;
static int has_error;
static int faulted(const char *name) { return strcmp(fault, name) == 0; }
static void set_error(int code, const char *message) { last_error.code = code; last_error.message = (char *)message; has_error = 1; }
virErrorPtr virGetLastError(void) { return has_error ? &last_error : NULL; }
const char *virGetLastErrorMessage(void) { return has_error ? last_error.message : "no error"; }
void virResetLastError(void) { has_error = 0; }
static virConnectPtr virt_conn_pool_acquire(void) { if (faulted("no-conn")) return NULL; conns_held++; return (virConnectPtr)1; }
static void virt_conn_pool_release(virConnectPtr c) { (void)c; conns_held--; }
virDomainPtr virDomainLookupByName(virConnectPtr c, const char *n)
{
    (void)c; (void)n; has_error = 0;
    if (faulted("unregistered")) { set_error(VIR_ERR_NO_DOMAIN, "Domain not found"); return NULL; }
    if (faulted("lookup-error")) { set_error(VIR_ERR_INTERNAL_ERROR, "lookup broke"); return NULL; }
    if (faulted("lookup-silent")) return NULL;
    doms_held++; return (virDomainPtr)2;
}
/* 실제 libvirt 공개 API 는 들어올 때 마지막 오류를 지운다 — 사유는 해제 전에 읽어야 한다 */
int virDomainFree(virDomainPtr d) { (void)d; has_error = 0; doms_held--; return 0; }
int virDomainGetState(virDomainPtr d, int *state, int *reason, unsigned int flags)
{
    (void)d; (void)reason; (void)flags; has_error = 0;
    if (faulted("query") || (faulted("query-after-power") && power_requested)) { set_error(VIR_ERR_INTERNAL_ERROR, "state query broke"); return -1; }
    if (polls_until_off > 0 && --polls_until_off == 0) fake_state = VIR_DOMAIN_SHUTOFF;
    *state = fake_state; return 0;
}
int virDomainShutdown(virDomainPtr d)
{
    (void)d; puts("SHUTDOWN"); power_requested = 1;
    if (fake_state == VIR_DOMAIN_PMSUSPENDED || fake_state == VIR_DOMAIN_PAUSED) return -1;
    if (obeys_shutdown) fake_state = VIR_DOMAIN_SHUTOFF;
    return 0;
}
int virDomainDestroy(virDomainPtr d)
{
    (void)d; puts("DESTROY"); power_requested = 1;
    if (faulted("destroy")) { set_error(VIR_ERR_OPERATION_FAILED, "destroy broke"); return -1; }
    fake_state = VIR_DOMAIN_SHUTOFF;
    return faulted("destroy-raced") ? -1 : 0;   /* 그사이 스스로 꺼진 게스트: 호출은 실패해도 꺼져 있다 */
}
int virDomainHasManagedSaveImage(virDomainPtr d, unsigned int flags)
{
    (void)d; (void)flags; has_error = 0; printf("SAVED_QUERY state=%d\n", fake_state);
    if (faulted("saved-query")) { set_error(VIR_ERR_INTERNAL_ERROR, "managed save query broke"); return -1; }
    return faulted("saved") || (faulted("saved-after-power") && power_requested);
}
virDomainSnapshotPtr virDomainSnapshotLookupByName(virDomainPtr d, const char *n, unsigned int f)
{ (void)d; (void)n; (void)f; snaps_held++; return (virDomainSnapshotPtr)3; }
int virDomainRevertToSnapshot(virDomainSnapshotPtr s, unsigned int f)
{ (void)s; (void)f; if (faulted("revert")) { set_error(VIR_ERR_INTERNAL_ERROR, "revert broke"); return -1; } printf("DISK_REWRITE state=%d\n", fake_state); return 0; }
/* VPC NIC 필터 재확인: 되돌리기는 정의를 되살린다. 효과 자체는 tests/test_vpc_nic_filter.py 가 본다. */
static G_GNUC_UNUSED gboolean pcv_vpc_snapshot_reverted(virConnectPtr c, virDomainPtr d, GError **error)
{
    (void)c; (void)d; g_assert_cmpint(conns_held, >, 0); g_assert_cmpint(doms_held, >, 0);
    printf("VPC_REVERTED\n");
    if (faulted("nic-filter")) { g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "snapshot reverted but the VPC NIC filter could not be applied"); return FALSE; }
    return TRUE;
}
int virDomainSnapshotFree(virDomainSnapshotPtr s) { (void)s; virResetLastError(); snaps_held--; return 0; }
static gboolean pcv_spawn_sync(const gchar *const *argv, gchar **out, gchar **err, GError **error)
{
    (void)out; (void)err; (void)error;
    if (g_str_equal(argv[0], "zfs") && g_str_equal(argv[1], "rollback")) printf("DISK_REWRITE state=%d\n", fake_state);
    return TRUE;
}
/* 롤백 창구(utils/pcv_zfs_exec.c)의 대역 — 같은 zfs 명령으로 위 가짜 spawn 에 닿아 디스크를 쓰는 시점이 기록된다. */
static G_GNUC_UNUSED gboolean pcv_zfs_rollback_locked(const gchar *snapshot, gchar **err, GError **error)
{
    const gchar *argv[] = {"zfs", "rollback", "-r", snapshot, NULL};
    return pcv_spawn_sync(argv, NULL, err, error);
}
static const gchar *pcv_config_get_zvol_pool(void) { return "fixture/vms"; }
static G_GNUC_UNUSED gboolean _zfs_snapshot_exists(const gchar *v, const gchar *s) { (void)v; (void)s; return TRUE; }
static G_GNUC_UNUSED gboolean _vm_backup_try_lock(const gchar *v) { (void)v; disk_locks_held++; return TRUE; }
static G_GNUC_UNUSED void _vm_backup_unlock(const gchar *v) { (void)v; disk_locks_held--; }
#define g_usleep(usec) ((void)(usec))
typedef void UdsServer;
typedef struct PcvSnapshotLockKeeper PcvSnapshotLockKeeper;   /* 작업 데이터의 칸 선언용 — 워커는 만지지 않는다 */
'''

MAIN = r'''
int main(int argc, char **argv)
{
    g_assert_cmpint(argc, ==, 5);
    const char *path = argv[1];
    fake_state = atoi(argv[2]); obeys_shutdown = atoi(argv[3]) == 1; fault = argv[4];
    if (atoi(argv[3]) == 2) polls_until_off = 6;   /* 상태 확인 1회 + 대기 루프 몇 번 뒤에 꺼진다 */
    gboolean was_running = FALSE, ok = FALSE;
    GError *error = NULL;
    if (g_str_equal(path, "restore")) {
        ok = pcv_backup_restore("fixture-vm", "snap1", &was_running, &error);
    } else {
        RollbackTaskData d = {0};
        d.vm_name = (gchar *)"fixture-vm"; d.snap_name = (gchar *)"snap1";
        GTask *task = g_task_new(NULL, NULL, NULL, NULL);
        if (g_str_equal(path, "zfs")) _rollback_worker(task, NULL, &d, NULL);
        else _libvirt_rollback_worker(task, NULL, &d, NULL);
        ok = g_task_propagate_boolean(task, &error);
        was_running = d.was_running;
        g_object_unref(task);
    }
    g_assert_true(ok == (error == NULL));
    if (error) printf("ERROR %s\n", error->message);
    printf("RESULT ok=%d was_running=%d\n", ok, was_running);
    /* 거절 갈래도 연결·핸들·VM별 백업 잠금을 모두 돌려놓아야 한다 */
    g_assert_cmpint(conns_held, ==, 0); g_assert_cmpint(doms_held, ==, 0);
    g_assert_cmpint(snaps_held, ==, 0); g_assert_cmpint(disk_locks_held, ==, 0);
    g_clear_error(&error);
    return 0;
}
'''


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


class VmActiveRollback(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import re
        build = tempfile.TemporaryDirectory(prefix="pcv-vm-active-")
        cls.addClassCleanup(build.cleanup)
        snapshot = Path(os.environ.get("PCV_ACTIVE_SNAPSHOT_SOURCE", ROOT / "src/modules/dispatcher/handler_snapshot.c")).read_text()
        backup = Path(os.environ.get("PCV_ACTIVE_BACKUP_SOURCE", ROOT / "src/modules/backup/backup_scheduler.c")).read_text()
        task_data = re.search(r"typedef struct \{(?:(?!typedef struct).)*?\} RollbackTaskData;", snapshot, re.S).group()
        restore = backup[backup.index("gboolean pcv_backup_restore("):]
        restore = restore[:restore.index("\n}\n") + 3]
        capacity = (ROOT / "src/modules/virt/vm_start_capacity.c").read_text()
        saved_rule = capacity[capacity.index("gchar *pcv_vm_managed_save_refusal(virDomainPtr domain)\n{"):]
        code = [PREAMBLE, task_data, active_rule(), saved_rule[:saved_rule.index("\n}\n") + 3], extract_function(snapshot, "_rollback_refuse"),
                extract_function(snapshot, "_rollback_worker"), extract_function(snapshot, "_libvirt_rollback_worker"), restore, MAIN]
        unit = Path(build.name) / "unit.c"
        unit.write_text("\n".join(code))
        cls.binary = Path(build.name) / "unit"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0", "libvirt"], text=True))
        result = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                 "-Wno-unused-parameter", "-g", str(unit), "-o", str(cls.binary), *flags,
                                 *shlex.split(os.environ.get("PCV_ACTIVE_CFLAGS", ""))], capture_output=True, text=True, timeout=60)
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)

    def run_path(self, path, state, obeys_shutdown=0, fault="none"):
        result = subprocess.run([str(self.binary), path, str(state), str(int(obeys_shutdown)), fault],
                                capture_output=True, text=True, timeout=20, preexec_fn=_no_core_dump)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.splitlines()

    def assert_stopped_before_disk_rewrite(self, path, state_name):
        lines = self.run_path(path, ACTIVE[state_name])
                                                                                    
        self.assertIn(f"DISK_REWRITE state={SHUTOFF}", lines, lines)
        self.assertEqual(sum(line.startswith("DISK_REWRITE") for line in lines), 1, lines)
        self.assertIn("DESTROY", lines, lines)
        self.assertLess(lines.index("DESTROY"), lines.index(f"DISK_REWRITE state={SHUTOFF}"), lines)
        self.assertIn("RESULT ok=1 was_running=1", lines, lines)

    def test_libvirt_revert_rechecks_vpc_nics_after_the_definition_comes_back(self):
        for state, was_running in ((RUNNING, 1), (SHUTOFF, 0)):
            lines = self.run_path("libvirt", state, obeys_shutdown=1)
            rewrite = next(i for i, line in enumerate(lines) if line.startswith("DISK_REWRITE"))
            self.assertEqual(lines.count("VPC_REVERTED"), 1, lines)
            self.assertLess(rewrite, lines.index("VPC_REVERTED"), lines)
            self.assertIn(f"RESULT ok=1 was_running={was_running}", lines, lines)

    def test_vpc_nic_failure_fails_the_rollback_with_its_own_message(self):
                                                                             
        lines = self.run_path("libvirt", SHUTOFF, fault="nic-filter")
        self.assertIn("ERROR snapshot reverted but the VPC NIC filter could not be applied", lines, lines)
        self.assertFalse(any("Disk was not changed" in line for line in lines), lines)
        self.assertIn("RESULT ok=0 was_running=0", lines, lines)

    def test_failed_revert_does_not_touch_vpc_nics(self):
        lines = self.run_path("libvirt", SHUTOFF, fault="revert")
        self.assertNotIn("VPC_REVERTED", lines, lines)
        self.assertIn("ERROR revert broke", lines, lines)

    def test_pmsuspended_guest_is_stopped_before_zfs_rollback(self): self.assert_stopped_before_disk_rewrite("zfs", "pmsuspended")
    def test_pmsuspended_guest_is_stopped_before_libvirt_revert(self): self.assert_stopped_before_disk_rewrite("libvirt", "pmsuspended")
    def test_pmsuspended_guest_is_stopped_before_backup_restore(self): self.assert_stopped_before_disk_rewrite("restore", "pmsuspended")

    def test_every_active_state_is_stopped_before_the_disk_is_rewritten(self):
        for path in PATHS:
            for state_name in ACTIVE:
                with self.subTest(path=path, state=state_name):
                    self.assert_stopped_before_disk_rewrite(path, state_name)

    def test_guest_that_obeys_shutdown_is_not_destroyed(self):
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, RUNNING, obeys_shutdown=True)
                self.assertNotIn("DESTROY", lines)
                self.assertIn("SHUTDOWN", lines)
                self.assertIn(f"DISK_REWRITE state={SHUTOFF}", lines)
                self.assertIn("RESULT ok=1 was_running=1", lines)

    def test_guest_already_shutting_down_is_waited_for_not_destroyed(self):
                                                                                       
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, SHUTDOWN, obeys_shutdown=2)
                self.assertNotIn("DESTROY", lines)
                self.assertIn(f"DISK_REWRITE state={SHUTOFF}", lines)
                self.assertIn("RESULT ok=1 was_running=1", lines)

    def test_shut_off_guest_gets_no_power_operation_and_stays_off(self):
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, SHUTOFF)
                recheck = ["VPC_REVERTED"] if path == "libvirt" else []                                   
                self.assertEqual([line for line in lines if not line.startswith("SAVED_QUERY")],
                                 [f"DISK_REWRITE state={SHUTOFF}", *recheck, "RESULT ok=1 was_running=0"])

                                                                       
    def assert_refused(self, lines, was_running):
        self.assertFalse(any(line.startswith("DISK_REWRITE") for line in lines), lines)
        self.assertIn(f"RESULT ok=0 was_running={int(was_running)}", lines, lines)

    def refusal_text(self, lines):
        return "\n".join(line for line in lines if line.startswith("ERROR "))

    def test_missing_libvirt_connection_refuses_the_rewrite(self):
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, RUNNING, fault="no-conn")
                self.assert_refused(lines, False)

    def test_lookup_failure_other_than_unregistered_refuses_the_rewrite(self):
        for path in PATHS:
            for fault in ("lookup-error", "lookup-silent"):
                with self.subTest(path=path, state=fault):
                    lines = self.run_path(path, RUNNING, fault=fault)
                    self.assert_refused(lines, False)
                    if path != "libvirt":                                                  
                        self.assertIn("lookup failed", self.refusal_text(lines))
                        self.assertIn("Disk was not changed", self.refusal_text(lines))

    def test_unregistered_vm_is_still_restored_on_zfs_paths(self):
                                                       
        for path in ("zfs", "restore"):
            with self.subTest(path=path):
                lines = self.run_path(path, RUNNING, fault="unregistered")
                self.assertEqual(lines, [f"DISK_REWRITE state={RUNNING}", "RESULT ok=1 was_running=0"])
        self.assert_refused(self.run_path("libvirt", RUNNING, fault="unregistered"), False)

    def test_failed_state_query_refuses_without_touching_power(self):
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, PMSUSPENDED, fault="query")
                self.assert_refused(lines, False)
                self.assertNotIn("SHUTDOWN", lines)
                self.assertNotIn("DESTROY", lines)
                self.assertIn("state query failed", self.refusal_text(lines))
                self.assertIn("state query broke", self.refusal_text(lines))
                self.assertIn("Disk was not changed", self.refusal_text(lines))

    def assert_unconfirmed(self, fault):
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, PMSUSPENDED, fault=fault)
                                                                     
                self.assert_refused(lines, True)
                if fault == "destroy":                                                      
                    self.assertIn("DESTROY", lines)
                self.assertIn("SHUTDOWN", lines)
                self.assertIn("could not confirm", self.refusal_text(lines))
                self.assertIn("Disk was not changed", self.refusal_text(lines))
                                                               
                self.assertEqual("VM restart requested" in self.refusal_text(lines), path == "zfs")

    def test_failed_destroy_refuses_the_rewrite(self): self.assert_unconfirmed("destroy")
    def test_unreadable_state_after_power_off_refuses_the_rewrite(self): self.assert_unconfirmed("query-after-power")

    def test_destroy_error_with_a_confirmed_shut_off_guest_proceeds(self):
                                                      
        for path in PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, PMSUSPENDED, fault="destroy-raced")
                self.assertIn(f"DISK_REWRITE state={SHUTOFF}", lines)
                self.assertIn("RESULT ok=1 was_running=1", lines)


                                                                                    
    MANAGED_SAVE_PATHS = ("zfs", "restore")                                           

    def assert_saved_refusal(self, state, fault, was_running, phrase):
        for path in self.MANAGED_SAVE_PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, state, fault=fault)
                self.assert_refused(lines, was_running)
                self.assertIn(phrase, self.refusal_text(lines))
                self.assertIn("Disk was not changed", self.refusal_text(lines))
                                       
                self.assertEqual([l for l in lines if l.startswith("SAVED_QUERY")], [f"SAVED_QUERY state={SHUTOFF}"])
                self.assertEqual("SHUTDOWN" in lines, was_running)

    def test_shut_off_guest_with_a_managed_save_image_is_refused(self):
        self.assert_saved_refusal(SHUTOFF, "saved", False,
                                  "managed save image (start the VM once, shut it down, then retry)")

    def test_failed_managed_save_query_is_refused(self):
        self.assert_saved_refusal(SHUTOFF, "saved-query", False, "managed save query failed: managed save query broke")

    def test_image_saved_while_we_stop_the_guest_is_refused(self):
        self.assert_saved_refusal(RUNNING, "saved-after-power", True, "managed save image")

    def test_guest_without_a_managed_save_image_is_restored_after_the_check(self):
        for path in self.MANAGED_SAVE_PATHS:
            with self.subTest(path=path):
                lines = self.run_path(path, SHUTOFF)
                self.assertEqual(lines, [f"SAVED_QUERY state={SHUTOFF}", f"DISK_REWRITE state={SHUTOFF}",
                                         "RESULT ok=1 was_running=0"])

if __name__ == "__main__":
    unittest.main(verbosity=2)
