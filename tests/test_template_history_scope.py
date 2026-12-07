#!/usr/bin/env python3
                                                                                                                         
                                                                     
                                                         
                                                                                             
import json
import os
import resource
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIR_LITERAL = '"/etc/purecvisor/templates"'

PREAMBLE = r'''
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "modules/auth/pcv_rbac.h"   /* 역할 값은 생산 헤더의 것 */
typedef void UdsServer;
typedef enum { PCV_RES_ISO, PCV_RES_BRIDGE } PcvResKind;
typedef struct { gint role; const gchar *tenant; } PcvResCaller;
/*PRODUCTION_TEMPLATE_STRUCT*/
static const char *arg_role, *arg_tenant;
static int lookups;
static void pcv_res_caller_init(PcvResCaller *c, JsonObject *params, GSocketConnection *conn)
{
    (void)conn;
    if (!params || !json_object_has_member(params, "marker")) { puts("CALLER_WITHOUT_PARAMS"); }
    c->role = atoi(arg_role);
    c->tenant = *arg_tenant ? arg_tenant : NULL;
}
static void pcv_res_caller_clear(PcvResCaller *c) { (void)c; }
static gboolean pcv_res_visible(const PcvResCaller *c, PcvResKind kind, const gchar *value)
{ (void)kind; return c->tenant && strstr(value, c->tenant) != NULL; }
static gboolean pcv_validate_vm_name(const gchar *s)
{ return s && *s && strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == strlen(s); }
/* 가짜 저장소: mine/theirs 는 참조가 다른 팀 것, noref 는 참조 없음, broken 은 해석 실패 */
static PcvVmTemplate *pcv_vm_template_get(const gchar *name)
{
    lookups++;
    if (!pcv_validate_vm_name(name)) { printf("UNSAFE_LOOKUP %s\n", name); }
    const char *iso = NULL, *bridge = NULL;
    if (g_str_equal(name, "mine")) { iso = "/iso/teamA.iso"; bridge = "br-teamA"; }
    else if (g_str_equal(name, "theirs")) { iso = "/iso/teamB.iso"; }
    else if (g_str_equal(name, "half")) { iso = "/iso/teamA.iso"; bridge = "br-teamB"; }
    else if (!g_str_equal(name, "noref")) return NULL;
    PcvVmTemplate *t = g_new0(PcvVmTemplate, 1);
    t->name = g_strdup(name); t->iso_path = g_strdup(iso); t->network_bridge = g_strdup(bridge);
    return t;
}
static void pcv_vm_template_free(PcvVmTemplate *t) { g_free(t->name); g_free(t->iso_path); g_free(t->network_bridge); g_free(t); }
/*PRODUCTION_CONVERTER*/
static gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *node)
{ (void)id; gchar *s = json_to_string(node, FALSE); json_node_unref(node); return s; }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *text)
{ (void)s; (void)c; printf("RESPONSE %s\n", text); }
'''
MAIN = r'''
int main(int argc, char **argv)
{
    arg_role = argv[1]; arg_tenant = argv[2];
    JsonObject *params = json_object_new();
    json_object_set_boolean_member(params, "marker", TRUE);
    handle_template_history(params, "1", NULL, NULL);
    json_object_unref(params);
    return 0;
}
'''
FILES = ["mine.json", "theirs.json", "half.json", "noref.json", "broken.json", "bad name.json", ".hidden.json", "notes.txt"]


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def whole(source, signature):
    body = source[source.index(signature):]
    return body[:body.index("\n}\n") + 3]


class TemplateHistoryScope(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory(prefix="pcv-tmpl-hist-")
        cls.addClassCleanup(build.cleanup)
        folder = Path(build.name) / "templates"
        folder.mkdir()
        for name in FILES:
            (folder / name).write_text("{}")
        handler_file = Path(os.environ.get("PCV_TMPL_SOURCE", ROOT / "src/modules/dispatcher/handler_template.c")).read_text()
        gate = (ROOT / "src/modules/resource/resource_gate.c").read_text()
        history = whole(handler_file, "void handle_template_history(")
        assert history.count(DIR_LITERAL) == 1
        helpers = ""
        if "\n_history_entry_visible(" in handler_file:
            helpers = whole(handler_file, "static gboolean\n_history_entry_visible(")
        header = (ROOT / "src/modules/template/vm_template.h").read_text()
        end = header.index("} PcvVmTemplate;")
        struct = header[header.rindex("typedef struct", 0, end):end] + "} PcvVmTemplate;"
                                                                
        converter = "static JsonObject *\n" + whole(handler_file, "_tmpl_to_json_obj(const PcvVmTemplate *t)\n{")
        preamble = PREAMBLE.replace("/*PRODUCTION_TEMPLATE_STRUCT*/", struct).replace("/*PRODUCTION_CONVERTER*/", converter)
        view = "JsonObject *\n" + whole(gate, "pcv_res_template_view(const PcvResCaller *c, JsonObject *template_obj)")
        unit = Path(build.name) / "unit.c"
        unit.write_text("\n".join(["#include <stdlib.h>", preamble, view, helpers,
                                   history.replace(DIR_LITERAL, f'"{folder}"'), MAIN]))
        cls.binary = Path(build.name) / "unit"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0", "json-glib-1.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                "-Wno-unused-parameter", "-Wno-unused-function", f"-I{ROOT / 'src'}", str(unit), "-o", str(cls.binary), *flags],
                               capture_output=True, text=True, timeout=60)
        if built.returncode:
            raise RuntimeError(built.stdout + built.stderr)

    def history(self, role, tenant):
        result = subprocess.run([str(self.binary), str(role), tenant], capture_output=True, text=True, timeout=20,
                                preexec_fn=_no_core_dump)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        lines = result.stdout.splitlines()
        self.assertFalse([line for line in lines if line.startswith(("CALLER_WITHOUT_PARAMS", "UNSAFE_LOOKUP"))], lines)
        rows = json.loads(next(line for line in lines if line.startswith("RESPONSE "))[9:])
        for row in rows:
            self.assertEqual(sorted(row), ["mtime", "name", "size"], row)
        return sorted(row["name"] for row in rows)

    def test_operator_sees_only_templates_that_list_and_get_would_show(self):
                                                          
        self.assertEqual(self.history(1, "teamA"), ["mine.json", "noref.json"])
        self.assertEqual(self.history(1, "teamB"), ["noref.json", "theirs.json"])

    def test_non_admin_without_a_tenant_sees_nothing(self):
        self.assertEqual(self.history(1, ""), [])
        self.assertEqual(self.history(0, ""), [])

    def test_admin_still_sees_every_json_file(self):
        self.assertEqual(self.history(2, ""), sorted(name for name in FILES if name.endswith(".json")))


if __name__ == "__main__":
    unittest.main()
