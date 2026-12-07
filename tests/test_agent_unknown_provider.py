#!/usr/bin/env python3
                                                                                             
                                                                               
                                                            
                                                                          
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "tests"))
from test_vm_delete_nvram import extract_function              

PREAMBLE = r'''
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
typedef struct _UdsServer UdsServer;
#define PURE_RPC_ERR_INVALID_PARAMS (-32602)
static gboolean pcv_rpc_params_is_object_array(JsonObject *o, const gchar *k)
{
    JsonNode *n = json_object_get_member(o, k);
    if (!n || !JSON_NODE_HOLDS_ARRAY(n)) return FALSE;
    JsonArray *a = json_node_get_array(n);
    for (guint i = 0; i < json_array_get_length(a); i++)
        if (!JSON_NODE_HOLDS_OBJECT(json_array_get_element(a, i))) return FALSE;
    return TRUE;
}
__attribute__((unused)) static const gchar *pcv_rpc_params_get_string(JsonObject *o, const gchar *k)
{
    JsonNode *n = json_object_get_member(o, k);
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}
static gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *m)
{ (void)id; return g_strdup_printf("ERROR %d %s", code, m); }
static gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *n)
{ (void)id; json_node_unref(n); return g_strdup("OK"); }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; puts(r); }
JsonObject *pcv_agent_get_config(void) { return json_object_new(); }
gboolean pcv_agent_set_config(JsonObject *p) { puts("APPLIED"); return pcv_rpc_params_is_object_array(p, "providers"); }
'''
MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc;
    JsonParser *parser = json_parser_new();
    g_assert(json_parser_load_from_data(parser, argv[1], -1, NULL));
    handle_agent_config_set(json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL);
    g_object_unref(parser);
    return 0;
}
'''


class AgentProvider(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        handler = (ROOT / "src/modules/dispatcher/handler_alert.c").read_text()
        handler = handler.replace("void handle_agent_config_set(", "void\nhandle_agent_config_set(")
        names = (ROOT / "src/modules/ai/ai_provider.h").read_text()
        enum = re.search(r"typedef enum \{[^}]*PCV_AI_PROVIDER_COUNT[^}]*\} PcvAiProvider;", names).group(0)
        helper = extract_function(handler, "_agent_providers_known") if "\n_agent_providers_known(" in handler else ""
        source = "\n".join([PREAMBLE, enum,
                            extract_function(names, "pcv_ai_provider_name"), helper,
                            extract_function(handler, "handle_agent_config_set"), MAIN])
        cls.temp = tempfile.TemporaryDirectory()
        path = Path(cls.temp.name)
        (path / "t.c").write_text(source)
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "json-glib-1.0", "gio-2.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Werror",
                                str(path / "t.c"), "-o", str(path / "t"), *flags], capture_output=True, text=True)
        if built.returncode:
            raise AssertionError(built.stderr)
        cls.binary = str(path / "t")

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def call(self, params):
        return subprocess.run([self.binary, json.dumps(params)], capture_output=True, text=True, timeout=20,
                              check=True).stdout.splitlines()

    def test_known_names_apply(self):
        for names in (["Claude", "OpenAI", "Gemini", "Ollama"], ["claude"], ["OLLAMA"], []):
            with self.subTest(names=names):
                self.assertEqual(self.call({"providers": [{"name": n, "model": "m"} for n in names]}), ["APPLIED", "OK"])

    def test_unknown_name_changes_nothing(self):
        for providers in ([{"name": "Cluade", "api_key": "k"}], [{"name": "Claude"}, {"name": "gpt"}],
                          [{"model": "m"}], [{"name": 7}], [{"name": ""}]):
            with self.subTest(providers=providers):
                lines = self.call({"providers": providers})
                self.assertNotIn("APPLIED", lines, "하나라도 모르면 앞의 항목도 적용하지 않는다")
                self.assertTrue(lines and lines[0].startswith("ERROR -32602 "), lines)

    def test_wrong_shape_is_still_invalid(self):
        for params in ({}, {"providers": {"Claude": {}}}):
            with self.subTest(params=params):
                self.assertTrue(self.call(params)[-1].startswith("ERROR -32602 "))


if __name__ == "__main__":
    unittest.main()
