#!/usr/bin/env python3
                                                                                       
                                                                                                
                                                                                     
                                                                                      
                                                                      
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def code_only(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def body(rel: str, anchor: str) -> str:
    text = (ROOT / rel).read_text(encoding="utf-8")
    start = text.index(anchor)
    return code_only(text[start:text.index("\n}\n", start)])


class AgentConfigWiring(unittest.TestCase):
    def test_providers_shape_checked_before_reading(self):
        b = body("src/modules/ai/ai_agent.c", "\npcv_agent_set_config(JsonObject *params)")
        check = b.find('pcv_rpc_params_is_object_array(params, "providers")')
        read = b.find('json_object_get_array_member(params, "providers")')
        self.assertTrue(0 < check < read, (check, read))
        self.assertTrue(b.rstrip().endswith("return FALSE;"), "형식이 틀리면 FALSE(-32602)로 끝나야 한다")
                                                                                               
        self.assertNotIn("json_object_get_string_member_with_default", b)
        self.assertIn("name && g_ascii_strcasecmp(name,", b)

    def test_handler_maps_false_to_invalid_params(self):
        b = body("src/modules/dispatcher/handler_alert.c", "void handle_agent_config_set(JsonObject *params")
        self.assertIn("pcv_agent_set_config(params)", b)
        self.assertIn("PURE_RPC_ERR_INVALID_PARAMS", b)


class MaskedKeyWiring(unittest.TestCase):
                                                                                            

    def test_server_downgrades_masked_key(self):
        b = body("src/modules/ai/ai_agent.c", "\npcv_agent_set_config(JsonObject *params)")
        self.assertIn("pcv_ai_key_is_masked(key)", b)
        self.assertLess(b.find("pcv_ai_key_is_masked(key)"), b.find("pcv_agent_configure(prov"))

    def test_cli_rejects_masked_key(self):
        b = body("src/cli/cli_agent_set.c", "\ncmd_agent_set(int argc, char *argv[])")
        self.assertIn("pcv_ai_key_is_masked(api_key)", b)
        self.assertLess(b.find("pcv_ai_key_is_masked(api_key)"), b.find('purectl_send_request("agent.config.set"'))


class AutoRunnerRegistration(unittest.TestCase):
                                                              

    def test_contract_drift_scripts_run_through_isolated_wrapper(self):
        runner = (ROOT / "scripts" / "run_auto_tests.sh").read_text(encoding="utf-8")
        for script in ("test_contract_drift_cli.sh", "test_contract_drift_ui.sh", "test_help_examples_live.sh"):
            pattern = r'^\s*run_isolated_test "[^"]+" \\\n\s*"T1" bash "\$INTEG_DIR/' + re.escape(script) + r'"'
            self.assertRegex(runner, re.compile(pattern, re.M), script)


class RouteCountPins(unittest.TestCase):
                                                                                                       

    def setUp(self):
        routes = re.findall(r'g_hash_table_insert\(\s*g_rpc_routes\s*,\s*"([^"]+)"',
                            code_only((ROOT / "src/api/dispatcher.c").read_text(encoding="utf-8")))
        self.registered = len(set(routes))

    def test_security_event_close_pin_matches_registered_routes(self):
        text = (ROOT / "tests/integration/test_security_event_close.sh").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r'if \[ "\$rm_n" = "(\d+)" \]', text).group(1)), self.registered)

    def test_guides_show_help_rpc_count(self):
                                                                                    
        for rel in ("docs/GUIDE.md", "ui/guide-content.md"):
            text = (ROOT / rel).read_text(encoding="utf-8")
            shown = re.findall(r"도움말 표시(?: \|)? RPC (\d+)", text)
            self.assertEqual(len(shown), 1, rel)
            self.assertEqual({int(n) for n in shown}, {self.registered - 1}, rel)


class NewContainerNameWiring(unittest.TestCase):
    def test_create_uses_new_name_rule_before_lock(self):
        b = body("src/modules/dispatcher/handler_container.c", "handle_container_create(JsonObject *params")
        at = b.find("pcv_validate_new_container_name(name)")
        self.assertGreater(at, 0)
        self.assertLess(at, b.find("pcv_vm_lock_acquire("))
        self.assertNotIn("pcv_validate_vm_name(name)", b)

    def test_clone_rule_applies_to_dest_only(self):
        b = body("src/modules/dispatcher/handler_container_net.c", "void handle_container_clone(JsonObject *params")
        self.assertIn("pcv_validate_new_container_name(dst)", b)
        self.assertIn("pcv_validate_vm_name(src)", b)                       

    def test_lookup_handlers_keep_shared_rule(self):
                                                                      
        for anchor in ("handle_container_start(JsonObject *params", "handle_container_destroy(JsonObject *params"):
            b = body("src/modules/dispatcher/handler_container.c", anchor)
            self.assertIn("pcv_validate_vm_name(name)", b, anchor)
            self.assertNotIn("pcv_validate_new_container_name", b, anchor)


if __name__ == "__main__":
    unittest.main()
