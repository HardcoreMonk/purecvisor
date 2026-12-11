#!/usr/bin/env python3
                                                
 
                                                                              
                                                                               
                                                                     
                                                                            
                                                                      
            
                                                                      
import json
import os
import re
import shlex
import socket
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLI = ROOT / "bin" / "pcvctl"
MAIN_C = (ROOT / "src/cli/purecvisorctl.c").read_text()
FLAGS_C = (ROOT / "src/cli/cli_flags.c").read_text()
BOGUS = "--zzz-unknown"
                                                     
NOT_RPC = {("container", "volume-guard-hook")}
                                           
PLACEMENT = {
    ("vm", "guest-exec"): ([BOGUS], ["vm1", "ls"]),
    ("container", "exec"): (["c1", "ls"], [BOGUS]),
    ("auth", "create"): (["user1", "Passw0rd!", "viewer"], [BOGUS]),
    ("security-group", "rule"): (["add", "web"], [BOGUS]),
}


class FakeDaemon:
                                                    

    def __init__(self, directory):
        self.path = os.path.join(directory, "daemon.sock")
        self.requests = []
        self.server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.server.bind(self.path)
        self.server.listen(64)
        threading.Thread(target=self._serve, daemon=True).start()

    def _serve(self):
        while True:
            try:
                conn, _ = self.server.accept()
            except OSError:
                return
            with conn:
                conn.settimeout(2)
                data = b""
                try:
                    while True:
                        chunk = conn.recv(65536)
                        if not chunk:
                            break
                        data += chunk
                        try:
                            self.requests.append(json.loads(data))
                            break
                        except ValueError:
                            continue
                    conn.sendall(b'{"jsonrpc":"2.0","result":{},"id":1}\n')
                except OSError:
                    pass


def run(daemon, home, args):
    before = len(daemon.requests)
    proc = subprocess.run([str(CLI), f"--socket={daemon.path}", "--no-color", *args], capture_output=True, text=True,
                          timeout=20, stdin=subprocess.DEVNULL, env={**os.environ, "HOME": home})
    return proc, daemon.requests[before:]


def routes():
    table = MAIN_C[MAIN_C.index("static CommandRoute routes[]"):]
    return re.findall(r'\{"([\w-]+)",\s*"([\w-]+)",\s*(\w+)', table[:table.index("\n};")])


def specs():
    table = FLAGS_C[FLAGS_C.index("static const FlagSpec SPECS[]"):]
    table = table[:table.index("\n};")]
    page = re.search(r'#define SECURITY_PAGE "([^"]*)"', FLAGS_C).group(1)
    table = table.replace("SECURITY_PAGE", f'"{page}"')
    table = re.sub(r'"\s*\n\s*"', "", table)                
    found = {}
    for obj, action, flags, rule in re.findall(r'\{"([\w-]+)", ("[\w-]+"|NULL), "([^"]*)", (\w+)', table):
        found[(obj, None if action == "NULL" else action.strip('"'))] = (set(flags.split()), rule)
    return found


def spec_indexes():
                                                                     
    table = FLAGS_C[FLAGS_C.index("static const FlagSpec SPECS[]"):]
    table = table[:table.index("\n};")]
    page = re.search(r'#define SECURITY_PAGE "([^"]*)"', FLAGS_C).group(1)
    table = re.sub(r'"\s*\n\s*"', "", table.replace("SECURITY_PAGE", f'"{page}"'))
    return {(obj, None if action == "NULL" else action.strip('"')): int(index)
            for obj, action, index in re.findall(r'\{"([\w-]+)", ("[\w-]+"|NULL), "[^"]*", \w+, (\d+)\}', table)}


def spec_of(table, obj, action):
    return table.get((obj, action)) or table.get((obj, None)) or (set(), "PLAIN")


def handler_bodies():
    bodies = {}
    for path in (ROOT / "src/cli").glob("*.c"):
        text = path.read_text()
        for match in re.finditer(r"^(?:static\s+)?(?:void|int)\s+(cmd_\w+)\s*\([^;]*?\)\s*\{", text, re.M | re.S):
            depth, i = 1, match.end()
            while depth and i < len(text):
                depth += {"{": 1, "}": -1}.get(text[i], 0)
                i += 1
            bodies[match.group(1)] = text[match.end():i]
    return bodies


def main() -> int:
    if not CLI.is_file():
        print("FAIL bin/pcvctl 이 없다 — make cli", file=sys.stderr)
        return 1
    failures = []
    table, all_routes = specs(), routes()
    if len(all_routes) < 200 or len(table) < 40:
        failures.append(f"표를 읽지 못했다: routes={len(all_routes)} specs={len(table)}")
    with tempfile.TemporaryDirectory(prefix="pcv-cli-flags-") as temp:
        daemon = FakeDaemon(temp)

                 
        for obj, action, _ in all_routes:
            if (obj, action) in NOT_RPC:
                continue
            front, back = PLACEMENT.get((obj, action), (["a1", "a2", "a3", "a4"], [BOGUS]))
            proc, sent = run(daemon, temp, [obj, action, *front, *back])
            if sent or proc.returncode == 0:
                failures.append(f"모르는 옵션인데 실행: {obj} {action} rc={proc.returncode} sent={len(sent)}")
            elif spec_of(table, obj, action)[1] != "SELF" and (proc.returncode != 2 or "unknown option" not in proc.stderr):
                failures.append(f"거부 안내가 아니다: {obj} {action} rc={proc.returncode} {proc.stderr[:120]!r}")

                          
        sg = ["security-group", "rule", "add", "web", "--direction", "ingress"]
        for args in (
            [*sg, "--prt", "80"], [*sg, "--port=80"], [*sg, "-port", "80"], [*sg, "-p", "80"], [*sg, "port", "80"],
            [*sg, "80"], [*sg, "--proto"], ["security-group", "rule", "add", "web", "--direction"],
            ["container", "create", "c1", "--dist", "debian"], ["container", "create", "c1", "--privilege"],
            ["vm", "create", "v1", "--memory", "2048"], ["vm", "create", "v1", "--vcpu"],
            ["vm", "delete", "v1", "--help"], ["vm", "list", "--format=json"], ["vm", "list", "--no-color"],
            ["container", "stop", "c1", "--forced"], ["security", "close", "e1", "--reason", "ok", "--forse"],
            ["security", "status", "--limit", "5"], ["container", "exec", "c1", "ls", "-la"],
            ["gpu", "attach", "v1", "0000:01:00.0", "--live"],
        ):
            proc, sent = run(daemon, temp, args)
            if sent or proc.returncode != 2 or "nothing was sent" not in proc.stderr:
                failures.append(f"거부해야 한다: {args} rc={proc.returncode} sent={len(sent)} {proc.stderr[:120]!r}")

                                          
        for args in (["snapshot", "delete", "v1", "s1", "--force"], ["security-group", "detach", "v1", "sg", "--force"],
                     ["container", "env-set", "c1", "K", "v", "--force"], ["template", "delete", "t1", "-y"]):
            proc, sent = run(daemon, temp, args)
            if sent or proc.returncode != 2 or "unknown option" not in proc.stderr:
                failures.append(f"이름 자리 뒤의 옵션은 거부해야 한다: {args} rc={proc.returncode} sent={len(sent)}")

                                                                           
        if spec_of(table, "container", "volume-ns-detach")[1] != "SELF":
            failures.append("container volume-ns-detach 는 스스로 해석하는 내부 명령이라 SELF 여야 한다")

                                   
        proc, sent = run(daemon, temp, ["auth", "create", "u1", "Passw0rd!", "viewer", "--s3cretTail"])
        if sent or proc.returncode != 2 or "s3cretTail" in proc.stderr + proc.stdout:
            failures.append(f"비밀 입력을 되풀이했거나 보냈다: rc={proc.returncode} {proc.stderr[:160]!r}")

                      
        for args, check in (
            (["vm", "guest-exec", "v1", "ls", "--all", "-l"], ("command", "ls --all -l")),
            (["container", "destroy", "--name"], ("name", "--name")),                             
            (["container", "stop", "-old", "--force"], ("name", "-old")),
            (["container", "env-set", "c1", "JAVA_OPTS", "-Xmx512m"], ("value", "-Xmx512m")),            
                                          
            (["snapshot", "delete", "-oldvm", "-pre"], None),
            (["template", "delete", "-tpl"], None),
            (["network", "delete", "-br"], None),
            (["security-group", "delete", "-sg"], None),
            (["security-group", "detach", "-vm", "-sg"], None),
            (["auth", "delete", "-user"], None),
            (["backup", "delete", "-vm"], None),
            (["container", "env-delete", "-c1", "-KEY"], None),
            (["container", "health-delete", "-c1"], None),
            (["container", "volume-detach", "-c1", "-path"], None),
            (["container", "nic-detach", "-c1", "--nic-name", "eth1"], ("nic_name", "eth1")),
            (["container", "exec", "c1", "--version"], ("cmd", "--version")),
            (["auth", "create", "u1", "--Passw0rd!", "viewer"], ("password", "--Passw0rd!")),
            (["security", "close", "e1", "--reason", "--not-a-flag"], ("reason", "--not-a-flag")),
            (["alert", "set", "--webhook", "-x"], None),                               
            (["vm", "limit", "v1", "--cpu", "-1"], ("cpu", -1)),
            (["security-group", "rule", "add", "web", "--direction", "ingress", "--proto", "tcp", "--port", "80"], ("port", 80)),
        ):
            proc, sent = run(daemon, temp, args)
            if not sent or "nothing was sent" in proc.stderr or (check and sent[0].get("params", {}).get(check[0]) != check[1]):
                failures.append(f"보내야 한다: {args} sent={sent[:1]} {proc.stderr[:120]!r}")

                                                                                        
                                                                 
        indexes = spec_indexes()
        help_slots = [(obj, action, indexes[(obj, action)] if rule == "NAMES" else 2)
                      for (obj, action), (_f, rule) in table.items()
                      if action and (rule == "NAMES" or (rule == "FREE_AT" and indexes[(obj, action)] == 2))]
                                                                                                     
        self_guarded = {("vm", "owner"): 4, ("vpc", "pool-set"): 4, ("auth", "retire-name"): 3, ("resource", "unregister"): 3,
                        ("resource", "grant"): 4, ("resource", "revoke"): 4, ("resource", "register"): 5, ("vm", "usb-attach"): 5}
        if len(help_slots) < 20:
            failures.append(f"도움말 자리 목록을 읽지 못했다: {len(help_slots)}")
        for (obj, action), argc_min in self_guarded.items():
            for word in ("--help", "-h"):
                for pos in range(2, argc_min):
                    args = [obj, action, *(["a1"] * (pos - 2)), word, *(["a1"] * (argc_min - pos - 1))]
                    proc, sent = run(daemon, temp, args)
                    if sent or proc.returncode != 2 or "help request" not in proc.stderr:
                        failures.append(f"도움말 요청이 이름으로 나갔다: {args} rc={proc.returncode} sent={len(sent)} {proc.stderr[:100]!r}")
            if argc_min > 3:                                                   
                proc, sent = run(daemon, temp, [obj, action, "--help"])
                if sent or proc.returncode != 2 or "help request" in proc.stderr or "Usage" not in proc.stdout + proc.stderr:
                    failures.append(f"자기 사용법이 사라졌다: {obj} {action} --help rc={proc.returncode} {(proc.stdout + proc.stderr)[:100]!r}")
        for obj, action, last in help_slots:
            for word in ("--help", "-h"):
                for pos in range(2, last + 1):
                    args = [obj, action, *(["a1"] * (pos - 2)), word]
                    proc, sent = run(daemon, temp, args)
                    if sent or proc.returncode != 2 or "help request" not in proc.stderr:
                        failures.append(f"도움말 요청이 이름으로 나갔다: {args} rc={proc.returncode} sent={len(sent)} {proc.stderr[:100]!r}")
                                                                 
                                                                                
        allowed = {("vm", "guest-exec", p) for p in range(3, 7)} | {("container", "exec", 3), ("container", "env-set", 4), ("auth", "create", 4)}
        for obj, action, _ in all_routes:
            if (obj, action) in NOT_RPC:
                continue
            for word in ("--help", "-h"):
                for pos in range(2, 7):
                    args = [obj, action, *(["a1"] * (pos - 2)), word]
                    proc, sent = run(daemon, temp, args)
                    if sent and (obj, action, pos) not in allowed:
                        failures.append(f"도움말 요청인데 RPC 가 나갔다: {args} -> {sent[0].get('method')}")
                                                                            
        for args in (["vm", "create", "v1", "--help"], ["vm", "create", "v1", "-h"], ["vm", "create", "v1", "--vcpu", "1", "--help"],
                     ["vm", "create", "--help"]):
            proc, sent = run(daemon, temp, args)
            if sent or proc.returncode != 2 or "Usage: pcvctl vm create" not in proc.stdout:
                failures.append(f"vm create 도움말이 아니다: {args} rc={proc.returncode} sent={len(sent)}")
        for args in (["vm", "delete", "-x"], ["vm", "stop", "--helpx"], ["snapshot", "delete", "-x", "-h2"],
                     ["container", "destroy", "-old"], ["auth", "delete", "-h2"], ["vm", "owner", "v1", "-x"]):
            proc, sent = run(daemon, temp, args)
            if not sent or "help request" in proc.stderr:
                failures.append(f"'-' 이름은 계속 보내야 한다: {args} sent={len(sent)} {proc.stderr[:100]!r}")

                                                                                         
        bodies = handler_bodies()
        for obj, action, handler in all_routes:
            flags, rule = spec_of(table, obj, action)
            if rule == "SELF" or handler in ("cmd_security", "cmd_secgroup") or handler not in bodies:
                continue
            read = set(re.findall(r'"(--[a-z][a-z0-9_-]*)"', bodies[handler]))
            missing = read - {f.rstrip("=") for f in flags}
            if missing:
                failures.append(f"표에 없는 옵션: {obj} {action} {sorted(missing)}")
        for group, handler in (("security", "cmd_security"), ("security-group", "cmd_secgroup")):
            union = {f.rstrip("=") for (obj, _), (flags, _rule) in table.items() if obj == group for f in flags}
            read = set(re.findall(r'"(--[a-z][a-z0-9_-]*)"', bodies.get(handler, "")))
            if not read or read - union:
                failures.append(f"표에 없는 {group} 옵션: {sorted(read - union)}")

                                                              
    examples = []
    for path in ("docs/GUIDE.md",):                                        
        text = (ROOT / path).read_text().replace("\\\n", " ")
        fenced = False
        for line in text.split("\n"):
            if line.lstrip().startswith("```"):
                fenced = not fenced
            elif fenced:
                match = re.match(r"\s*(?:\$ )?(?:sudo )?(pcvctl [^|;&<>`$(]+?)(?:\s+#.*)?$", line)
                if match:
                    examples.append(match.group(1))
    for source in (ROOT / "src/cli").glob("*.c"):
        examples += re.findall(r'Example: (pcvctl [^\\"%<|]+)', source.read_text())
    with tempfile.TemporaryDirectory(prefix="pcv-cli-flags-") as temp:
        daemon = FakeDaemon(temp)
        checked = 0
        for example in sorted(set(examples)):
            try:
                words = shlex.split(example)[1:]
            except ValueError:
                continue
            while words and words[0].startswith("-"):
                words.pop(0)
            if len(words) < 2 or not any(w.startswith("-") for w in words[2:]):
                continue
            checked += 1
            proc, _ = run(daemon, temp, words)
            if "nothing was sent. Global options" in proc.stderr:
                failures.append(f"CLI 예시가 거부된다: {example} — {proc.stderr.strip()[:140]}")

    if checked < 20:
        failures.append(f"옵션 있는 예시를 {checked}개만 찾았다 — 추출이 깨졌는지 확인")

    for failure in failures:
        print(f"FAIL {failure}", file=sys.stderr)
    if not failures:
        print(f"PASS test_cli_unknown_flags: 명령 {len(all_routes)}개, 옵션 있는 CLI 예시 {checked}개")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
