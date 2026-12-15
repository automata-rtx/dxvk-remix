"""Check a bounded RTX draw capture after the target process exits."""

import argparse
from collections import Counter
import json
from pathlib import Path
import sys


def check(lines, device, start, count, require, forbid):
    outcomes = Counter()
    reasons = Counter()
    next_draw = Counter()
    last_frame = -1
    for number, line in enumerate(lines, 1):
        row = json.loads(line)
        if row["device"] != device:
            continue
        frame = row["frame"]
        if type(frame) is not int or not start <= frame < start + count or frame < last_frame:
            raise ValueError(f"line {number} unexpected frame {frame}")
        if type(row["draw"]) is not int or row["draw"] != next_draw[frame]:
            raise ValueError(f"line {number} expected draw {next_draw[frame]} in frame {frame}")
        last_frame = frame
        next_draw[frame] += 1
        outcomes[row["disposition"]] += 1
        reasons[row["reason"]] += 1
    if len(next_draw) != count:
        raise ValueError(f"expected {count} nonempty frames, found {len(next_draw)}")
    print(json.dumps(dict(draws=sum(outcomes.values()), dispositions=outcomes, reasons=reasons),
                     sort_keys=True))
    for outcome in require:
        if not outcomes[outcome]:
            raise ValueError(f"missing disposition {outcome}")
    for reason in forbid:
        if reasons[reason]:
            raise ValueError(f"unexpected reason {reason} on {reasons[reason]} draws")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--device", type=int, default=0)
    parser.add_argument("--start", type=int, default=0)
    parser.add_argument("--count", type=int, default=1)
    parser.add_argument("--require", action="append", default=[], metavar="DISPOSITION")
    parser.add_argument("--forbid", action="append", default=[], metavar="REASON")
    args = parser.parse_args()
    if args.device < 0 or args.start < 0 or args.count < 1:
        parser.error("device and start must be nonnegative, count must be positive")
    try:
        with args.capture.open(encoding="utf-8") as lines:
            check(lines, args.device, args.start, args.count, args.require, args.forbid)
    except (ValueError, OSError, TypeError, KeyError) as error:
        print(f"Draw diagnostics check failed. {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
