#!/usr/bin/env python3
import argparse
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description="Print only Matcher correctness records from a benchmark output file.")
    parser.add_argument("input")
    args = parser.parse_args()

    records = [
        line
        for raw_line in Path(args.input).read_text(encoding="utf-8").splitlines()
        if (line := raw_line.strip()).startswith(("CASE ", "MULTI "))
    ]
    for record in records:
        print(record)


if __name__ == "__main__":
    main()
