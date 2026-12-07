#!/usr/bin/env python3
                          
                                                                                      
                                                                                   
                                                                              
                                                                       
                                                                            
                                                    
                                                                                    
                                                         
                                                                          
                                                                   
 
                      
                                                          
                                                           
                                              

from __future__ import annotations

import argparse
import os
import re
import statistics
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

COLLECTED_RE = re.compile(r"^(?P<path>\S+\.py): \d+$")
SUMMARY_RE = re.compile(r"^=*\s*(?P<counts>\d+ [a-z][a-z ]*(?:, \d+ [a-z][a-z ]*)*) in (?P<secs>\d+(?:\.\d+)?)s\b")
COUNT_RE = re.compile(r"(\d+) ([a-z][a-z ]*)")


def parse_collected(text: str) -> list[str]:
                                                                         
    files: list[str] = []
    for line in text.splitlines():
        match = COLLECTED_RE.match(line.strip())
        if match and match.group("path") not in files:
            files.append(match.group("path"))
    return files


def load_durations(path: Path | str | None) -> dict[str, float]:
                                                    
    durations: dict[str, float] = {}
    if not path:
        return durations
    try:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
    except OSError:
        return durations
    for line in lines:
        parts = line.split("\t")
        if len(parts) != 2:
            continue
        try:
            seconds = float(parts[1])
        except ValueError:
            continue
        if seconds >= 0:
            durations[parts[0]] = seconds
    return durations


def plan_shards(files: list[str], jobs: int, durations: dict[str, float], sizes: dict[str, int]) -> list[list[str]]:
                                                                          

                                                               
                                             
       
    if not files:
        return []
    known = [durations[f] for f in files if f in durations]
    if known:
        fallback = statistics.median(known)
        weight = {f: durations.get(f, fallback) for f in files}
    else:
        weight = {f: float(sizes.get(f, 0)) for f in files}
    count = max(1, min(jobs, len(files)))
    shards: list[list[str]] = [[] for _ in range(count)]
    loads = [0.0] * count
    for name in sorted(files, key=lambda f: (-weight[f], f)):
        index = loads.index(min(loads))
        shards[index].append(name)
        loads[index] += weight[name]
    order = {name: position for position, name in enumerate(files)}
    return [sorted(shard, key=order.__getitem__) for shard in shards if shard]


def _file_of(case: ET.Element, root: Path) -> str | None:
    attr = case.get("file")
    if attr:
        return attr
                                                                       
    parts = (case.get("classname") or "").split(".")
    for end in range(len(parts), 0, -1):
        candidate = "/".join(parts[:end]) + ".py"
        if (root / candidate).is_file():
            return candidate
    return None


def junit_file_durations(xml_paths: list[Path], root: Path) -> dict[str, float]:
                                                                              

                                                                    
                                                              
       
    totals: dict[str, float] = {}
    for xml_path in xml_paths:
        try:
            tree = ET.parse(xml_path)
        except (OSError, ET.ParseError):
            continue
        for case in tree.iter("testcase"):
            name = _file_of(case, root)
            if name is None:
                continue
            try:
                seconds = float(case.get("time") or 0)
            except ValueError:
                continue
            totals[name] = totals.get(name, 0.0) + seconds
    return totals


def record_durations(cache: Path | str, xml_paths: list[Path], root: Path) -> None:
                                                                     
    cache = Path(cache)
    merged = load_durations(cache)
    merged.update(junit_file_durations(xml_paths, root))
    merged = {name: secs for name, secs in merged.items() if (root / name).is_file()}
    fd, tmp_name = tempfile.mkstemp(prefix=f".{cache.name}.", dir=str(cache.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as handle:
            for name in sorted(merged):
                handle.write(f"{name}\t{merged[name]:.3f}\n")
        os.replace(tmp_name, cache)
    except BaseException:
        Path(tmp_name).unlink(missing_ok=True)
        raise


def summarize(logs: list[str]) -> str:
                                                                                    
    totals: dict[str, int] = {}
    longest = 0.0
    for text in logs:
        last = None
        for line in text.splitlines():
            match = SUMMARY_RE.match(line.strip())
            if match:
                last = match
        if last is None:
            continue
        longest = max(longest, float(last.group("secs")))
        for count, label in COUNT_RE.findall(last.group("counts")):
            label = label.strip()
            totals[label] = totals.get(label, 0) + int(count)
    body = ", ".join(f"{count} {label}" for label, count in totals.items()) or "요약 줄 없음"
    return f"{body} (샤드 최장 {longest:.1f}s)"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    plan = sub.add_parser("plan", help="stdin의 --collect-only -qq 출력을 샤드로 나눈다")
    plan.add_argument("--jobs", type=int, required=True)
    plan.add_argument("--durations", default="")
    plan.add_argument("--exclusive", nargs="*", default=[], help="샤드 0(배타 실행)으로 뺄 파일")
    record = sub.add_parser("record", help="junit XML 시간을 durations 파일에 합친다")
    record.add_argument("--durations", required=True)
    record.add_argument("xml", nargs="*")
    summary = sub.add_parser("summary", help="샤드 로그의 pytest 요약을 더한다")
    summary.add_argument("logs", nargs="*")
    args = parser.parse_args(argv)
    root = Path.cwd()
    if args.command == "plan":
        files = parse_collected(sys.stdin.read())
        if not files or args.jobs < 1:
            print("pytest_shards: 수집된 시험 파일이 없거나 --jobs가 1보다 작다", file=sys.stderr)
            return 2
        exclusive = set(args.exclusive)
        for name in files:
            if name in exclusive:
                print(f"0\t{name}")
        rest = [name for name in files if name not in exclusive]
        sizes = {name: (root / name).stat().st_size if (root / name).is_file() else 0 for name in rest}
        for index, shard in enumerate(plan_shards(rest, args.jobs, load_durations(args.durations), sizes), 1):
            for name in shard:
                print(f"{index}\t{name}")
        return 0
    if args.command == "record":
        record_durations(args.durations, [Path(p) for p in args.xml], root)
        return 0
    texts = []
    for log in args.logs:
        try:
            texts.append(Path(log).read_text(encoding="utf-8", errors="replace"))
        except OSError:
            texts.append("")
    print(summarize(texts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
