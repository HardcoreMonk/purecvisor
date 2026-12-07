#!/usr/bin/env python3
                                    
 
                                                                                                
                                                                        
                                                                        
                                                           
                                                      
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DAEMON = Path(os.environ.get("PCV_DAEMON_BIN", ROOT / "bin" / "purecvisorsd")).resolve()
CASES = (["--version"], ["--help"], ["-v"], ["start"], [""], ["--config", "/nonexistent"])


def main() -> int:
    if os.geteuid() == 0:
        print("SKIP test_daemon_args: root 로는 데몬 바이너리를 실행하지 않는다")
        return 0
    if not DAEMON.is_file():
        print(f"FAIL 데몬 바이너리가 없다: {DAEMON}", file=sys.stderr)
        return 1
    failures = []
    with tempfile.TemporaryDirectory() as cwd:
        for args in CASES:
            run = subprocess.run([str(DAEMON), *args], cwd=cwd, capture_output=True, text=True, timeout=20)
            out = run.stdout + run.stderr
            problems = []
            if run.returncode != 2:
                problems.append(f"종료 코드 {run.returncode} != 2")
            if "takes no arguments" not in run.stderr:
                problems.append("거부 안내가 stderr 에 없다")
            for started in ("Edition bootstrap", "INSUFFICIENT PRIVILEGES", "Starting PureCVisor"):
                if started in out:
                    problems.append(f"인자 확인보다 앞선 단계가 돌았다: {started}")
            if os.listdir(cwd):
                problems.append("작업 디렉터리에 파일이 생겼다")
            if problems:
                failures.append((args, problems))
    for args, problems in failures:
        print(f"FAIL {args}: {'; '.join(problems)}", file=sys.stderr)
    if not failures:
        print(f"PASS test_daemon_args: 인자 {len(CASES)}종 모두 기동 전에 거부")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
