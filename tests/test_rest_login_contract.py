#!/usr/bin/env python3
                          
                                                                                                                   
                                                                                                     
                                                                                                                       
 
                      
                                                                               
                           
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENDPOINTS = ROOT / "src/api/rest_auth_endpoints.c"
LOGIN = ROOT / "src/api/rest_login.c"
RBAC = ROOT / "src/modules/auth/pcv_rbac.c"
                                            
HASH_ENTRIES = ("pcv_rbac_password_check", "pcv_rbac_password_check_subject", "pcv_rbac_authenticate",
                "pcv_rbac_authenticate_v2", "pcv_rest_login_run", "g_run_fn")


def _strip(code: str) -> str:
    return re.sub(r'"(?:\\.|[^"\\])*"', '""', re.sub(r"/\*.*?\*/", "", code, flags=re.S))


def _body(code: str, name: str) -> str:
    m = re.search(rf"^{re.escape(name)}\s*\([^;{{]*\)\s*\{{", code, re.M | re.S)
    if not m:
        return ""
    i, depth = m.end(), 1
    while i < len(code) and depth:
        depth += {"{": 1, "}": -1}.get(code[i], 0)
        i += 1
    return code[m.end():i - 1]


def _calls(body: str, names) -> list[str]:
    return [n for n in names if re.search(rf"\b{re.escape(n)}\s*\(", body)]


def failures(endpoints: str, login: str, rbac: str) -> list[str]:
    out = []
    ep, lg, rb = _strip(endpoints), _strip(login), _strip(rbac)
    token = _body(ep, "pcv_rest_auth_token")
    if not token:
        out.append("pcv_rest_auth_token 정의를 찾지 못함")
    bad = _calls(token, HASH_ENTRIES)
    if bad:
        out.append(f"pcv_rest_auth_token이 REST 스레드에서 비밀번호 계산에 닿음: {bad}")
    if not re.search(r"\bpcv_rest_login_start\s*\(", token):
        out.append("pcv_rest_auth_token이 전용 풀(pcv_rest_login_start)로 넘기지 않음")
    start = _body(lg, "pcv_rest_login_start")
    if not start:
        out.append("pcv_rest_login_start 정의를 찾지 못함")
    bad = _calls(start, HASH_ENTRIES)
    if bad:
        out.append(f"pcv_rest_login_start가 REST 스레드에서 비밀번호 계산에 닿음: {bad}")
    if not re.search(r"\bsoup_server_message_pause\s*\(", start) or not re.search(r"\bg_thread_pool_push\s*\(", start):
        out.append("pcv_rest_login_start가 보류·전용 풀 넣기를 하지 않음")
    if "PCV_REST_LOGIN_INFLIGHT_MAX" not in start or not re.search(r"\b_send_busy\s*\(", start):
        out.append("pcv_rest_login_start에 진행 상한 판정이 없음")
    pool = _body(lg, "_pool_get")
    if not re.search(r"g_thread_pool_new\s*\(\s*_login_worker\s*,\s*NULL\s*,\s*PCV_REST_LOGIN_WORKERS\s*,\s*TRUE\b", pool):
        out.append("전용 풀이 칸 수 고정(exclusive)으로 만들어지지 않음")
    for fn in ("g_task_run_in_thread", "pcv_rest_defer_rendered", "pcv_worker_pool_push"):
        if re.search(rf"\b{fn}\s*\(", lg):
            out.append(f"rest_login.c가 공용 풀({fn})을 씀")
    worker = _body(lg, "_login_worker")
    soup = [m for m in re.findall(r"\bsoup_\w+", worker)]
    if soup or "->msg" in worker:
        out.append(f"워커가 SoupServerMessage를 만짐: {soup}")
    verify = _body(rb, "_login_verify")
    if not verify:
        out.append("_login_verify 정의를 찾지 못함")
                                                          
    locks = list(re.finditer(r"g_mutex_lock\s*\(\s*&g_rbac_mutex\s*\)", verify))
    unlocks = list(re.finditer(r"g_mutex_unlock\s*\(\s*&g_rbac_mutex\s*\)", verify))
    if not locks or not unlocks:
        out.append("_login_verify에서 g_rbac_mutex 구간을 찾지 못함")
    else:
        bad = _calls(verify[locks[0].start():unlocks[-1].end()],
                     ("_password_matches", "_login_failure_cost", "_hash_password_pbkdf2", "_pbkdf2_hex"))
        if bad:
            out.append(f"_login_verify가 g_rbac_mutex를 쥔 채 계산함: {bad}")
    commit = _body(rb, "_login_commit")
    bad = _calls(commit, ("_password_matches", "_login_failure_cost", "_hash_password_pbkdf2", "_pbkdf2_hex"))
    if bad:
        out.append(f"_login_commit이 잠금 안에서 계산함: {bad}")
    if "WHERE username=? AND password_hash=?" not in rbac:
        out.append("재해시 UPDATE가 저장 지문을 조건으로 걸지 않음")
    return out


class RestLoginContract(unittest.TestCase):
    def setUp(self):
        self.ep, self.lg, self.rb = ENDPOINTS.read_text(), LOGIN.read_text(), RBAC.read_text()

    def test_clean_tree_passes(self):
        self.assertEqual(failures(self.ep, self.lg, self.rb), [])

    def _red(self, ep=None, lg=None, rb=None):
        self.assertTrue(failures(ep or self.ep, lg or self.lg, rb or self.rb))

    def _sub(self, text, old, new):
        self.assertIn(old, text)
        return text.replace(old, new, 1)

    def test_hash_on_rest_thread_is_red(self):
        anchor = "        pcv_rest_login_start(msg, rq->self->rest_ctx, username, password, client_ip);\n"
        self._red(ep=self._sub(self.ep, anchor, "        pcv_rbac_password_check(username, password, NULL);\n" + anchor))

    def test_endpoint_skips_pool_is_red(self):
        anchor = "        pcv_rest_login_start(msg, rq->self->rest_ctx, username, password, client_ip);\n"
        self._red(ep=self._sub(self.ep, anchor, ""))

    def test_start_runs_inline_is_red(self):
        self._red(lg=self._sub(self.lg, "    g_thread_pool_push(pool, job, NULL);\n", "    _login_worker(job, NULL);\n"))
        self._red(lg=self._sub(self.lg, "    soup_server_message_pause(msg);\n", "    g_run_fn(&job->req, &job->res);\n"))

    def test_no_cap_is_red(self):
        self._red(lg=self._sub(self.lg, "if (g_atomic_int_add(&g_inflight, 1) >= PCV_REST_LOGIN_INFLIGHT_MAX) {", "if (FALSE) {"))

    def test_shared_pool_is_red(self):
        self._red(lg=self._sub(self.lg, "    g_thread_pool_push(pool, job, NULL);\n", "    g_task_run_in_thread(NULL, NULL);\n"))
        self._red(lg=self._sub(self.lg, "PCV_REST_LOGIN_WORKERS, TRUE, &err", "PCV_REST_LOGIN_WORKERS, FALSE, &err"))

    def test_worker_touches_soup_is_red(self):
        self._red(lg=self._sub(self.lg, "    _request_clear(&job->req);\n", "    _request_clear(&job->req);\n    soup_server_message_unpause(job->msg);\n"))

    def test_hash_under_rbac_mutex_is_red(self):
        anchor = "    g_mutex_unlock(&g_rbac_mutex);\n\n    if (rc != SQLITE_ROW) {\n"
        self._red(rb=self._sub(self.rb, anchor, "    _password_matches(stored_hash, stored_salt, password, NULL, NULL);\n" + anchor))

    def test_commit_hash_is_red(self):
        anchor = "    gboolean same = FALSE;\n"
        self._red(rb=self._sub(self.rb, anchor, anchor + "    _hash_password_pbkdf2(stored_salt, username);\n"))

    def test_rehash_without_condition_is_red(self):
        self._red(rb=self._sub(self.rb, "WHERE username=? AND password_hash=?", "WHERE username=?"))


if __name__ == "__main__":
    unittest.main()
