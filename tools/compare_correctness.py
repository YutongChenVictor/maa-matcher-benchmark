#!/usr/bin/env python3
import argparse
import difflib
from pathlib import Path


def correctness_records(path):
    return [
        line
        for raw_line in Path(path).read_text(encoding="utf-8").splitlines()
        if (line := raw_line.strip()).startswith(("CASE ", "MULTI "))
    ]


def main():
    parser = argparse.ArgumentParser(description="Compare Matcher correctness records while ignoring logs and timings.")
    parser.add_argument("baseline")
    parser.add_argument("optimized")
    args = parser.parse_args()

    baseline = correctness_records(args.baseline)
    optimized = correctness_records(args.optimized)
    if baseline == optimized:
        print(f"PASS: {len(baseline)} correctness records match")
        return 0

    print("FAIL: correctness records differ")
    for line in difflib.unified_diff(baseline, optimized, fromfile=args.baseline, tofile=args.optimized, lineterm=""):
        print(line)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
