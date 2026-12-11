#!/usr/bin/env python3
                          
                                                                                            
                                                                                               
                                                                             
 
                      
                                                              
                                                           

                                                                              
                               
   
import pathlib
import re
import unittest

DISPATCHER = pathlib.Path(__file__).resolve().parents[1] / "src" / "api" / "dispatcher.c"


def violations(source):
    found = []
    if not re.search(r"JsonObject \*params = pcv_rpc_request_params\(obj\);", source):
        found.append("params 를 pcv_rpc_request_params(obj) 로 읽지 않는다")
    if re.search(r'json_object_get_object_member\s*\(\s*obj\s*,\s*"params"', source):
        found.append("타입 확인 없이 params 를 객체로 읽는다")
    return found


class DispatcherParamsContract(unittest.TestCase):
    def test_dispatcher_reads_params_through_helper(self):
        self.assertEqual(violations(DISPATCHER.read_text(encoding="utf-8")), [])

    def test_old_read_is_detected(self):
        source = DISPATCHER.read_text(encoding="utf-8")
        mutant = source.replace("JsonObject *params = pcv_rpc_request_params(obj);",
                                'JsonObject *params = json_object_get_object_member(obj, "params");')
        self.assertNotEqual(mutant, source)
        self.assertEqual(len(violations(mutant)), 2)


if __name__ == "__main__":
    unittest.main()
