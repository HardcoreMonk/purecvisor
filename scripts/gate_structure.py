#!/usr/bin/env python3
                          
                                                                                
                                                           
                                                                     
 
                      
                                                              
                                    
                          

from __future__ import annotations

import re

from check_cors_anchor import strip_comments


def _blank_strings(code: str) -> str:
                                                                        
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: m.group()[0] + "x" * (len(m.group()) - 2) + m.group()[-1], code)


def _match(text: str, open_pos: int, opener: str, closer: str) -> int:
    depth = 0
    for index in range(open_pos, len(text)):
        if text[index] == opener:
            depth += 1
        elif text[index] == closer:
            depth -= 1
            if depth == 0:
                return index
    return -1


def squeeze(text: str) -> str:
    return re.sub(r"\s+", "", text)


def guard_violations(source: str, call: str, *, must_end: str, must_contain: tuple[str, ...] = (),
                     label: str = "") -> tuple[int, list[str]]:
                                                                     

                                                                
                                                              
       
    code = _blank_strings(strip_comments(source))
    uses, violations = 0, []
    for found in re.finditer(r"(?<![\w.>])" + re.escape(call) + r"\s*\(", code):
        line = code.count("\n", 0, found.start()) + 1
        line_start = code.rfind("\n", 0, found.start()) + 1
        before = code[line_start:found.start()]
        previous = code[:line_start].rstrip().rsplit("\n", 1)[-1]
                                                                            
        if re.fullmatch(r"\s*(?:(?:static|extern|inline)\s+)*(?:gboolean|bool|int)\s+", before) or (
                before == "" and re.fullmatch(r"\s*(?:(?:static|extern|inline)\s+)*(?:gboolean|bool|int)\s*", previous)):
            continue
        uses += 1
        where = f"{label}:{line}" if label else f"line {line}"
        opened = [m for m in re.finditer(r"\bif\s*\(", code[:found.start()])]
        condition_open = opened[-1].end() - 1 if opened else -1
        condition_close = _match(code, condition_open, "(", ")") if opened else -1
        call_close = _match(code, found.end() - 1, "(", ")")
        if condition_close < found.start() or call_close < 0:
            violations.append(f"{where}: {call} 결과가 if 조건에서 쓰이지 않는다")
            continue
        if squeeze(code[condition_open + 1:condition_close]) != "!" + squeeze(code[found.start():call_close + 1]):
            violations.append(f"{where}: 조건이 !{call}(...) 하나가 아니다 — 다른 항이 거부를 약화한다")
            continue
        rest = code[condition_close + 1:]
        if not rest.lstrip().startswith("{"):
            violations.append(f"{where}: 거부 블록에 중괄호가 없다")
            continue
        block_open = condition_close + 1 + (len(rest) - len(rest.lstrip()))
        block_close = _match(code, block_open, "{", "}")
        body = code[block_open + 1:block_close].strip()
        if block_close < 0 or not re.search(r"(?:^|[;{}])\s*(?:" + must_end + r")\s*$", body):
            violations.append(f"{where}: 거부 블록이 흐름을 끊으며 끝나지 않는다({must_end})")
            continue
        missing = [token for token in must_contain if not re.search(token, body)]
        if missing:
            violations.append(f"{where}: 거부 블록에 {', '.join(missing)} 가 없다")
    return uses, violations
