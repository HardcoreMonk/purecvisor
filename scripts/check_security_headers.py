#!/usr/bin/env python3
                          
                                                          
                                                                                      
                                                                                                                            
 
                      
                                                                                                                   
                                                                  

                                                                    
                                                       
                                       

                                
                                                        
                                                                               
             

                                                          
                  
   
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_cors_anchor import strip_comments                                  
import rpc_extract

REST_ROOT = ROOT

UI_ANCHOR = 'g_str_has_prefix(path, "/ui")'

                                            
REQUIRED = [
    ("Content-Security-Policy",
     re.compile(r'soup_message_headers_replace\s*\([^;]*?"Content-Security-Policy"')),
    ("X-Frame-Options",
     re.compile(r'soup_message_headers_replace\s*\([^;]*?"X-Frame-Options"')),
]


def _extract_block(text: str, anchor: str):
                                                               
    idx = text.find(anchor)
    if idx < 0:
        return None
    brace = text.find("{", idx)
    if brace < 0:
        return None
    depth = 0
    for i in range(brace, len(text)):
        c = text[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return text[brace:i + 1]
    return None


def scan_text(text: str):
                                         
                                                      
    code = strip_comments(text)
    block = _extract_block(code, UI_ANCHOR)
    if block is None:
        return [name for name, _ in REQUIRED], False
    missing = [name for name, rx in REQUIRED if not rx.search(block)]
    return missing, True


HEADER_CALL = re.compile(r'soup_message_headers_(?:replace|append)\s*\(\s*[\w>.-]+\s*,\s*'
                         r'"(X-Frame-Options|Content-Security-Policy)"\s*,\s*([^;]*?)\)\s*;')
CSP_DEFINE = re.compile(r'#define\s+PCV_CSP_POLICY((?:[^\n]*\\\n)*[^\n]*)')

def csp_violations(policy: str) -> list:

    directives = {}
    for part in policy.split(";"):
        words = part.split()
        if words:
            directives[words[0]] = words[1:]
    found = []
    if directives.get("default-src") != ["'self'"]:
        found.append("CSP default-src 가 'self' 하나가 아니다")
    for name, values in directives.items():
        if "*" in values:
            found.append(f"CSP {name} 에 * 원천")
        if "'unsafe-eval'" in values:
            found.append(f"CSP {name} 에 'unsafe-eval'")
    if not set(directives.get("script-src", [])) <= {"'self'", "'unsafe-inline'"}:
        found.append("CSP script-src 가 'self'·'unsafe-inline' 밖의 원천을 받는다")
    return found

def value_violations(code: str) -> list:

    found = []
    for header, value in HEADER_CALL.findall(code):
        value = value.strip()
        if header == "X-Frame-Options" and value not in ('"SAMEORIGIN"', '"DENY"'):
            found.append(f"X-Frame-Options 값 {value} — SAMEORIGIN·DENY 만 허용")
        if header == "Content-Security-Policy" and value != "PCV_CSP_POLICY":
            found.append(f"Content-Security-Policy 값이 PCV_CSP_POLICY 가 아니다: {value[:40]}")
    for body in CSP_DEFINE.findall(code):
        found += csp_violations("".join(re.findall(r'"((?:\\.|[^"\\])*)"', body)))
    return found

def direct_error_writes(code: str) -> int:

    return len(re.findall(r"\bsoup_server_message_set_response\s*\(", code))

def main(argv=None) -> int:
    argv = list(sys.argv[1:]) if argv is None else list(argv)
    if argv:
        rel = argv[0]
        text = Path(argv[0]).read_text(errors="replace")
    else:
        rel = "rest 계열(" + ", ".join(p.relative_to(REST_ROOT).as_posix()
                                        for p in rpc_extract.rest_family(REST_ROOT)) + ")"
        text = rpc_extract.rest_family_text(REST_ROOT)
    missing, found = scan_text(text)
    values = strip_comments(text)
    if not argv:

        define = (REST_ROOT / "src/api/rest_internal.h")
        header_text = strip_comments(define.read_text(errors="replace")) if define.exists() else ""
        values += "\n" + header_text
    weakened = value_violations(values)
    if not argv and not CSP_DEFINE.search(values):
        weakened.append("PCV_CSP_POLICY 정의를 찾지 못함")
    skeleton = REST_ROOT / "src/api/rest_server.c"
    if not argv and skeleton.exists():
        count = direct_error_writes(strip_comments(skeleton.read_text(errors="replace")))
        if count:
            weakened.append(f"rest_server.c 가 응답 본문을 직접 쓴다({count}곳) — pcv_rest_error·pcv_rest_send_json 을 거친다")

    print(f"[check-security-headers] /ui 정적 블록 {'발견' if found else '미발견'} / "
          f"필수 헤더 누락 {len(missing)}건")

    if not found:
        print(f"[FAIL] {rel}: /ui 정적 서빙 블록('{UI_ANCHOR}')을 찾지 못함 — "
              "핸들러 구조 변경?", file=sys.stderr)
        return 1
    if missing:
        print(f"[FAIL] /ui 정적 응답에 보안 헤더 누락: {', '.join(missing)} "
              "(clickjacking/MIME 스니핑 노출 재발)", file=sys.stderr)
        return 1
    if weakened:
        for item in weakened:
            print(f"[FAIL] {item}", file=sys.stderr)
        return 1
    print("[PASS] /ui 정적 응답에 Content-Security-Policy + X-Frame-Options 부착됨(값 확인)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
