#!/usr/bin/env python3
                                                                                                              
                                                                              
                                                                        
                                       
import re
import resource
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VPC = ROOT / "src/modules/network/vpc"

FAKES = r'''
#include <glib.h>
#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char *dom_xml[2];          /* [0]=persistent, [1]=live. NULL 이면 XML 조회 실패 */
static virError last_error;
virErrorPtr virGetLastError(void) { return &last_error; }
void virResetLastError(void) { }
char *virDomainGetXMLDesc(virDomainPtr d, unsigned int flags)
{ (void)d; int i = (flags & VIR_DOMAIN_XML_INACTIVE) ? 0 : 1; return dom_xml[i] ? strdup(dom_xml[i]) : NULL; }
static char *slurp(const char *path)
{ gchar *text = NULL; return g_file_get_contents(path, &text, NULL, NULL) ? text : NULL; }
'''

MATCH_MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc; last_error.message = (char *)"fake failure";
    dom_xml[0] = strcmp(argv[1], "-") ? slurp(argv[1]) : NULL;
    GError *error = NULL;
    int r = pcv_vpc_nic_match((virDomainPtr)1, VIR_DOMAIN_XML_INACTIVE, argv[2], argv[3], strcmp(argv[4], "-") ? argv[4] : NULL, &error);
    printf("match %d %s\n", r, error ? error->message : "");
    return 0;
}
'''


                                                                                                     
ENSURE_MAIN = r'''
static const char *filter_mode, *update_mode, *reread_mode;
static int updates;
virNWFilterPtr virNWFilterLookupByName(virConnectPtr c, const char *name)
{ (void)c; printf("lookup %s\n", name); return strcmp(filter_mode, "present") ? NULL : (virNWFilterPtr)2; }
int virNWFilterFree(virNWFilterPtr f) { (void)f; printf("filter-free\n"); return 0; }
int virDomainUpdateDeviceFlags(virDomainPtr d, const char *xml, unsigned int flags)
{
    (void)d; printf("update flags=%u %s\n", flags, xml); updates++;
    if (!strcmp(update_mode, "fail")) return -1;
    if (!strcmp(update_mode, "store")) {
        char *start = dom_xml[0], *block = NULL, *end = NULL;
        while ((block = strstr(start, "<interface"))) {
            end = strstr(block, "</interface>") + strlen("</interface>");
            g_autofree char *one = g_strndup(block, end - block);
            if (strstr(one, "02:aa:00:00:00:01")) break;
            start = end;
        }
        dom_xml[0] = g_strdup_printf("%.*s%s%s", (int)(block - dom_xml[0]), dom_xml[0], xml, end);
    }
    if (!strcmp(reread_mode, "fail")) dom_xml[0] = NULL;
    return 0;
}
int main(int argc, char **argv)
{
    (void)argc; last_error.message = (char *)"fake failure";
    dom_xml[0] = strcmp(argv[2], "-") ? slurp(argv[2]) : NULL;
    dom_xml[1] = strcmp(argv[3], "-") ? slurp(argv[3]) : NULL;
    filter_mode = argv[4]; update_mode = argv[5]; reread_mode = argv[6];
    if (!strcmp(argv[1], "live")) {
        printf("live %d\n", pcv_vpc_nic_filter_live_ok((virDomainPtr)1, "02:aa:00:00:00:01", "10.20.0.10"));
        return 0;
    }
    GError *error = NULL;
    gboolean ok = pcv_vpc_nic_filter_ensure((virConnectPtr)1, (virDomainPtr)1, "02:aa:00:00:00:01", "pcvs1", "10.20.0.10", &error);
    printf("result %d updates=%d %s\n", ok, updates, error ? error->message : "");
    return 0;
}
'''


                                                                              
REVERT_MAIN = ENSURE_MAIN[:ENSURE_MAIN.index("int main(")] + r'''
int virDomainIsActive(virDomainPtr d) { (void)d; return dom_xml[1] != NULL; }
static gboolean managed(const gchar *bridge) { return g_str_has_prefix(bridge, "pcvs"); }
static void to_stdout(const gchar *domain, GLogLevelFlags level, const gchar *message, gpointer data)
{ (void)domain; (void)level; (void)data; printf("log %s\n", message); }
int main(int argc, char **argv)
{
    last_error.message = (char *)"fake failure";
    g_log_set_default_handler(to_stdout, NULL);
    dom_xml[0] = strcmp(argv[1], "-") ? slurp(argv[1]) : NULL;
    dom_xml[1] = strcmp(argv[2], "-") ? slurp(argv[2]) : NULL;
    filter_mode = argv[3]; update_mode = argv[4]; reread_mode = "ok";
    PcvVpcNicRef refs[4]; gsize count = 0;
    for (int i = 5; i + 2 < argc; i += 3) refs[count++] = (PcvVpcNicRef){ argv[i], argv[i + 1], argv[i + 2] };
    GError *error = NULL;
    gboolean ok = pcv_vpc_nic_filter_after_revert((virConnectPtr)1, (virDomainPtr)1, "vm1", refs, count, managed, &error);
    printf("result %d updates=%d %s\n", ok, updates, error ? error->message : "");
    return 0;
}
'''


def compile_probe(directory, main_source, name):
    path = Path(directory) / f"{name}.c"
    path.write_text('#include "modules/network/vpc/vpc_nic_filter.h"\n' + FAKES + main_source)
    binary = Path(directory) / name
    cflags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "glib-2.0", "libxml-2.0", "libvirt"], text=True))
    libs = shlex.split(subprocess.check_output(["pkg-config", "--libs", "glib-2.0", "libxml-2.0"], text=True))
    command = ["gcc-14", "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
               "-Wno-unused-function", "-ffunction-sections", "-I", str(ROOT / "src"), "-I", str(ROOT / "include"),
               "-I", str(ROOT / "include/purecvisor"), *cflags, str(path), str(VPC / "vpc_nic_filter.c"),
               str(VPC / "vpc_model.c"), "-Wl,--gc-sections", "-o", str(binary), *libs]
    result = subprocess.run(command, capture_output=True, text=True, timeout=120)
    if result.returncode:
        raise AssertionError(result.stderr)
    return binary


def run(binary, *args):
    result = subprocess.run([str(binary), *args], capture_output=True, text=True, timeout=30,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (1, 1)))
    if result.returncode:
        raise AssertionError(result.stdout + result.stderr)
    return result.stdout.splitlines()


def nic(mac="02:aa:00:00:00:01", bridge="pcvs1", extra=""):
    return (f"<interface type='bridge'><mac address='{mac}'/><source bridge='{bridge}'/>"
            f"<model type='virtio'/>{extra}</interface>")


def domain(*interfaces):
    return "<domain type='kvm'><name>v</name><devices><disk/>" + "".join(interfaces) + "</devices></domain>"


class NicMatch(unittest.TestCase):
    MATCH, MISSING, MISMATCH, ERROR = 1, 0, -1, -2

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.binary = compile_probe(cls.tmp.name, MATCH_MAIN, "match")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def match(self, xml, mac="02:aa:00:00:00:01", bridge="pcvs1", interface_id="-"):
        if xml is None:
            path = "-"
        else:
            path = Path(self.tmp.name) / "d.xml"
            path.write_text(xml)
        line = run(self.binary, str(path), mac, bridge, interface_id)[0]
        return int(line.split()[1])

    def test_match_and_mac_case(self):
        self.assertEqual(self.match(domain(nic())), self.MATCH)
        self.assertEqual(self.match(domain(nic(mac="02:AA:00:00:00:01"))), self.MATCH)

    def test_missing_and_second_interface(self):
        self.assertEqual(self.match(domain(nic(mac="02:aa:00:00:00:09"))), self.MISSING)
        self.assertEqual(self.match(domain()), self.MISSING)
        self.assertEqual(self.match(domain(nic(mac="02:aa:00:00:00:09", bridge="br0"), nic())), self.MATCH)

    def test_mismatch_bridge_and_interface_id(self):
        self.assertEqual(self.match(domain(nic(bridge="other"))), self.MISMATCH)
        port = "<virtualport type='openvswitch'><parameters interfaceid='id-1'/></virtualport>"
        self.assertEqual(self.match(domain(nic(extra=port)), interface_id="id-1"), self.MATCH)
        self.assertEqual(self.match(domain(nic(extra=port)), interface_id="id-2"), self.MISMATCH)
        self.assertEqual(self.match(domain(nic()), interface_id="id-1"), self.MISMATCH)

    def test_error(self):
        self.assertEqual(self.match(None), self.ERROR)
        self.assertEqual(self.match("<domain><devices>"), self.ERROR)


EXPECTED = "<filterref filter='clean-traffic'><parameter name='IP' value='10.20.0.10'/></filterref>"
KEPT = "<target dev='vnet7'/><address type='pci' bus='0x01' slot='0x00'/><bandwidth><inbound average='9'/></bandwidth>"
CONFIG_ONLY = 2                             


class NicFilterEnsure(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.binary = compile_probe(cls.tmp.name, ENSURE_MAIN, "ensure")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def file(self, name, xml):
        if xml is None:
            return "-"
        path = Path(self.tmp.name) / name
        path.write_text(xml)
        return str(path)

    def ensure(self, xml, filter_mode="present", update="store", reread="ok"):
        lines = run(self.binary, "ensure", self.file("p.xml", xml), "-", filter_mode, update, reread)
        head = lines[-1].split(" ", 3)
        return head[1] == "1", int(head[2].split("=")[1]), (head[3] if len(head) > 3 else ""), lines

    def absent(self):
        return domain(nic(mac="02:aa:00:00:00:09", bridge="br0"), nic(extra=KEPT))

    def test_missing_definition_writes_nothing(self):
        ok, updates, message, lines = self.ensure(self.absent(), filter_mode="missing")
        self.assertEqual((ok, updates), (False, 0), lines)
        self.assertIn("clean-traffic", message)

    def test_missing_definition_fails_even_when_declared(self):
                                                          
        ok, updates, _, lines = self.ensure(domain(nic(extra=EXPECTED)), filter_mode="missing")
        self.assertEqual((ok, updates), (False, 0), lines)

    def test_absent_is_added_to_the_existing_element_config_only(self):
        ok, updates, message, lines = self.ensure(self.absent())
        self.assertEqual((ok, updates), (True, 1), lines)
        update = next(l for l in lines if l.startswith("update "))
        self.assertTrue(update.startswith(f"update flags={CONFIG_ONLY} "), update)
        for piece in ('<target dev="vnet7"/>', '<address type="pci" bus="0x01" slot="0x00"/>', '<inbound average="9"/>',
                      '<mac address="02:aa:00:00:00:01"/>',
                      '<filterref filter="clean-traffic"><parameter name="IP" value="10.20.0.10"/></filterref>'):
            self.assertIn(piece, update)
        self.assertNotIn("br0", update)
        self.assertIn("lookup clean-traffic", lines)
        self.assertLess(lines.index("lookup clean-traffic"), lines.index(update))

    def test_expected_writes_nothing(self):
        ok, updates, _, lines = self.ensure(domain(nic(extra=EXPECTED)))
        self.assertEqual((ok, updates), (True, 0), lines)

    def test_foreign_is_never_overwritten(self):
        ok, updates, message, lines = self.ensure(domain(nic(extra="<filterref filter='no-mac-spoofing'/>")))
        self.assertEqual((ok, updates), (False, 0), lines)
        self.assertIn("no-mac-spoofing", message)

    def test_success_requires_reading_it_back(self):
        for update, reread, count in (("drop", "ok", 1), ("fail", "ok", 1), ("store", "fail", 1)):
            ok, updates, _, lines = self.ensure(self.absent(), update=update, reread=reread)
            self.assertEqual((ok, updates), (False, count), (update, reread, lines))

    def test_other_bridge_missing_nic_and_unreadable_definition_write_nothing(self):
        for xml in (domain(nic(bridge="other")), domain(nic(mac="02:aa:00:00:00:09")), None, "<domain><devices>"):
            ok, updates, _, lines = self.ensure(xml)
            self.assertEqual((ok, updates), (False, 0), (xml, lines))

    def test_live_definition(self):
        def live(xml):
            return run(self.binary, "live", "-", self.file("l.xml", xml), "present", "store", "ok")[-1]
        self.assertEqual(live(domain(nic(extra=EXPECTED))), "live 1")
        self.assertEqual(live(domain(nic())), "live 0")
        self.assertEqual(live(None), "live 0")


class AfterRevert(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.binary = compile_probe(cls.tmp.name, REVERT_MAIN, "revert")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    REF = ("02:aa:00:00:00:01", "pcvs1", "10.20.0.10")

    def revert(self, persistent, live=None, refs=(REF,), filter_mode="present", update="store"):
        files = []
        for name, xml in (("p.xml", persistent), ("l.xml", live)):
            path = Path(self.tmp.name) / name
            if xml is not None:
                path.write_text(xml)
            files.append("-" if xml is None else str(path))
        args = [value for ref in refs for value in ref]
        lines = run(self.binary, *files, filter_mode, update, *args)
        head = next(l for l in lines if l.startswith("result ")).split(" ", 3)
        return head[1] == "1", int(head[2].split("=")[1]), lines

    def test_unfiltered_definition_gets_the_filter(self):
        ok, updates, lines = self.revert(domain(nic()))
        self.assertEqual((ok, updates), (True, 1), lines)

    def test_running_domain_without_live_filter_is_warned_not_failed(self):
        ok, updates, lines = self.revert(domain(nic()), live=domain(nic()))
        self.assertEqual((ok, updates), (True, 1), lines)
        self.assertTrue(any(l.startswith("log ") and "vm1" in l and "다시 시작" in l for l in lines), lines)
        ok, _, lines = self.revert(domain(nic(extra=EXPECTED)), live=domain(nic(extra=EXPECTED)))
        self.assertFalse(any(l.startswith("log ") for l in lines), lines)

    def test_failure_to_apply_fails(self):
        for kwargs in ({"filter_mode": "missing"}, {"update": "drop"}):
            ok, _, lines = self.revert(domain(nic()), **kwargs)
            self.assertFalse(ok, (kwargs, lines))
        ok, updates, lines = self.revert(domain(nic(extra="<filterref filter='no-mac-spoofing'/>")))
        self.assertEqual((ok, updates), (False, 0), lines)

    def test_one_failure_does_not_stop_the_other_nics(self):
        other = ("02:aa:00:00:00:02", "pcvs2", "10.20.1.10")
        xml = domain(nic(extra="<filterref filter='no-mac-spoofing'/>"), nic(mac=other[0], bridge=other[1]))
        ok, updates, lines = self.revert(xml, refs=(self.REF, other))
        self.assertEqual((ok, updates), (False, 1), lines)

    def test_snapshot_older_than_the_attachment_is_not_a_failure(self):
                                                                                      
        ok, updates, lines = self.revert(domain())
        self.assertEqual((ok, updates), (True, 0), lines)
        self.assertTrue(any("vpc.reconcile" in l for l in lines if l.startswith("log ")), lines)

    def test_unrecorded_nic_on_a_managed_bridge_is_warned(self):
        stray = nic(mac="02:aa:00:00:00:0f", bridge="pcvs9")
        plain = nic(mac="02:aa:00:00:00:0e", bridge="br0")
        for refs, xml in (((), domain(stray, plain)), ((self.REF,), domain(nic(extra=EXPECTED), stray, plain)),
                          ((self.REF,), domain(nic(bridge="pcvs9", extra=EXPECTED)))):
            ok, updates, lines = self.revert(xml, refs=refs)
            self.assertEqual((ok, updates), (True, 0), lines)
            warned = [l for l in lines if l.startswith("log ") and "pcvs9" in l]
            self.assertEqual(len(warned), 1, lines)
            self.assertFalse(any("br0" in l for l in lines if l.startswith("log ")), lines)


def function_body(source, name):
                                                                
    code = re.sub(r"/\*.*?\*/|//[^\n]*", " ", source, flags=re.S)
    match = re.search(r"(?m)^(?:[A-Za-z_][\w \*]*\s+)?" + re.escape(name) + r"\([^;{]*\)\s*\n\{", code)
    if not match:
        raise AssertionError(f"{name} 정의 없음")
    return code[match.end():code.index("\n}\n", match.end())]


def position(body, call):
    at = body.find(call)
    if at < 0:
        raise AssertionError(f"{call} 호출 없음")
    return at


def check_attach_wiring(manager):
    body = function_body(manager, "pcv_vpc_attachment_create")
    attach = position(body, "virDomainAttachDeviceFlags(")
    assert position(body, "pcv_vpc_nic_filter_available(") < attach, "붙이기 전에 필터 정의를 확인한다"
    ensure = position(body, "pcv_vpc_nic_filter_ensure(")
    assert attach < ensure < position(body, '"ACTIVE"'), "붙인 뒤, ACTIVE 로 기록하기 전에 확인한다"


def check_reconcile_wiring(manager):
    body = function_body(manager, "_reconcile_attachment_actual")
    start = position(body, "if (ok && config_match == PCV_VPC_NIC_MISSING) {")
    depth, end = 0, None
    for i in range(body.index("{", start), len(body)):
        depth += (body[i] == "{") - (body[i] == "}")
        if depth == 0:
            end = i
            break
    branch = body[start:end]
    assert position(branch, "pcv_vpc_nic_filter_available(") < position(branch, "virDomainAttachDeviceFlags("), \
        "복구 attach 도 붙이기 전에 확인한다"
    after = body[end:]
    ensure = position(after, "pcv_vpc_nic_filter_ensure(")                                         
    assert ensure < position(after, "virDomainIsActive(")
    assert position(after, "virDomainIsActive(") < position(after, "pcv_vpc_nic_filter_live_ok("), "실행 VM 의 live 를 본다"


def check_revert_wiring(snapshot, manager):
    body = function_body(snapshot, "_libvirt_rollback_worker")
    assert position(body, "virDomainRevertToSnapshot(") < position(body, "pcv_vpc_snapshot_reverted(")
    position(function_body(manager, "pcv_vpc_snapshot_reverted"), "pcv_vpc_nic_filter_after_revert(")


class Wiring(unittest.TestCase):
                                                                                         

    @classmethod
    def setUpClass(cls):
        cls.manager = (VPC / "vpc_manager.c").read_text()
        cls.snapshot = (ROOT / "src/modules/dispatcher/handler_snapshot.c").read_text()

    def test_attach(self):
        check_attach_wiring(self.manager)

    def test_reconcile(self):
        check_reconcile_wiring(self.manager)

    def test_snapshot_revert(self):
        check_revert_wiring(self.snapshot, self.manager)

    def test_counterfactual_removed_calls_fail(self):
        cases = []
        for call in ("pcv_vpc_nic_filter_ensure(", "pcv_vpc_nic_filter_available("):
            cases.append(lambda c=call: check_attach_wiring(self.manager.replace(c, "pcv_gone(")))
            cases.append(lambda c=call: check_reconcile_wiring(self.manager.replace(c, "pcv_gone(")))
        cases.append(lambda: check_reconcile_wiring(self.manager.replace("pcv_vpc_nic_filter_live_ok(", "pcv_gone(")))
        cases.append(lambda: check_revert_wiring(self.snapshot.replace("pcv_vpc_snapshot_reverted(", "pcv_gone("), self.manager))
        cases.append(lambda: check_revert_wiring(self.snapshot, self.manager.replace("pcv_vpc_nic_filter_after_revert(", "pcv_gone(")))
        for i, case in enumerate(cases):
            with self.subTest(case=i), self.assertRaises(AssertionError):
                case()


if __name__ == "__main__":
    unittest.main()
