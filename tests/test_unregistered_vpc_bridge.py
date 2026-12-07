#!/usr/bin/env python3
                                                                                                
                                                                    
                                                                    
                
                                                                         
import os
import resource
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys_path = ROOT / "scripts" / "tests"
import sys              
sys.path.insert(0, str(sys_path))
from test_vm_delete_nvram import extract_function              

PREAMBLE = r'''
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
#include <string.h>
typedef enum { PCV_RES_BRIDGE, PCV_RES_ISO, PCV_RES_IMAGE, PCV_RES_USB } PcvResKind;
typedef struct { PcvResKind kind; gchar *ref; } PcvResRef;
typedef struct { gchar *owner; GPtrArray *refs; } PcvResDomainRefs;
typedef struct { gchar *name; PcvResDomainRefs refs; } ResVmRefs;
typedef struct { PcvResKind kind; gchar *ref; JsonArray *vms; } ResUnregItem;
static const gchar *pcv_res_kind_to_string(PcvResKind k)
{ static const gchar *n[] = { "bridge", "iso", "image", "usb" }; return n[k]; }
static const gchar *pcv_res_owner_tenant(const gchar *owner) { (void)owner; return "teamA"; }
static gboolean pcv_res_covered(PcvResKind k, const gchar *ref) { (void)k; return g_str_has_prefix(ref, "known-"); }
/* 가짜 VPC 저장소: 실제처럼 Linux subnet 의 bridge 만 관리 브리지다(OVN subnet 은 bridge 이름이 없다) */
static gboolean pcv_vpc_bridge_is_managed(const gchar *b) { return g_str_has_prefix(b, "pcvs"); }
static JsonObject *_unreg_vm_object(const ResVmRefs *v, const gchar *tenant)
{ JsonObject *o = json_object_new(); json_object_set_string_member(o, "name", v->name); (void)tenant; return o; }
static void _unreg_item_free(gpointer p) { ResUnregItem *i = p; g_free(i->ref); json_array_unref(i->vms); g_free(i); }
static gint _unreg_item_cmp(gconstpointer a, gconstpointer b)
{ const ResUnregItem *x = *(ResUnregItem * const *)a, *y = *(ResUnregItem * const *)b;
  return x->kind != y->kind ? (gint)x->kind - (gint)y->kind : strcmp(x->ref, y->ref); }
'''
MAIN = r'''
static void add_ref(ResVmRefs *v, PcvResKind kind, const char *ref)
{ PcvResRef *r = g_new0(PcvResRef, 1); r->kind = kind; r->ref = g_strdup(ref); g_ptr_array_add(v->refs.refs, r); }
int main(void)
{
    GPtrArray *scan = g_ptr_array_new();
    for (int n = 0; n < 2; n++) {
        ResVmRefs *v = g_new0(ResVmRefs, 1);
        v->name = g_strdup_printf("vm%d", n);
        v->refs.refs = g_ptr_array_new();
        add_ref(v, PCV_RES_BRIDGE, "pcvs12ab");     /* Linux VPC 관리 브리지 */
        add_ref(v, PCV_RES_BRIDGE, "br-int");       /* OVN VPC NIC 가 붙는 통합 브리지 */
        add_ref(v, PCV_RES_BRIDGE, "br-lan");       /* 일반 브리지 */
        add_ref(v, PCV_RES_BRIDGE, "known-br");     /* 이미 등록됨 */
        add_ref(v, PCV_RES_ISO, "pcvs-notes.iso");  /* 이름이 닮아도 브리지가 아니면 남는다 */
        add_ref(v, PCV_RES_USB, "br-int");
        g_ptr_array_add(scan, v);
    }
    for (int ovn = 0; ovn < 2; ovn++) {
    GPtrArray *items = _collect_unregistered(scan, ovn);
    for (guint i = 0; i < items->len; i++) {
        ResUnregItem *it = g_ptr_array_index(items, i);
        printf("ovn=%d %s %s vms=%u\n", ovn, pcv_res_kind_to_string(it->kind), it->ref, json_array_get_length(it->vms));
    }
    }
    return 0;
}
'''


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


class UnregisteredVpcBridge(unittest.TestCase):
    def test_vpc_managed_bridges_are_not_offered_for_import(self):
        source = Path(os.environ.get("PCV_UNREG_SOURCE", ROOT / "src/modules/dispatcher/handler_resource.c")).read_text()
        with tempfile.TemporaryDirectory(prefix="pcv-unreg-vpc-") as tmp:
            unit = Path(tmp) / "unit.c"
            functions = ["static gboolean\n" + extract_function(source, "_vpc_owned_bridge").split("\n", 1)[1],
                         "static GPtrArray *\n" + extract_function(source, "_collect_unregistered").split("\n", 1)[1]]
            unit.write_text("\n".join([PREAMBLE, *functions, MAIN]))
            flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0", "json-glib-1.0"], text=True))
            binary = Path(tmp) / "unit"
            built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                    "-Wno-unused-parameter", "-Wno-unused-function", str(unit), "-o", str(binary), *flags],
                                   capture_output=True, text=True, timeout=60)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            lines = subprocess.run([str(binary)], capture_output=True, text=True, timeout=20, check=True,
                                   preexec_fn=_no_core_dump).stdout.splitlines()
        kept = ["bridge br-lan vms=2", "iso pcvs-notes.iso vms=2", "usb br-int vms=2"]
        self.assertEqual(lines, ["ovn=0 bridge br-int vms=2", *("ovn=0 " + k for k in kept),                               
                                 *("ovn=1 " + k for k in kept)])
                                                  
        handler = extract_function(source, "handle_resource_unregistered_list")
        self.assertIn('have_ovn_vpc |= g_strcmp0(json_object_get_string_member_with_default(vpc, "backend", ""), "ovn") == 0;', handler)
        self.assertIn("_collect_unregistered(scan, have_ovn_vpc)", handler)


if __name__ == "__main__":
    unittest.main()
