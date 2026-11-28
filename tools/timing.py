import argparse
import csv
import json
import math
from pathlib import Path
from statistics import median


def intervals(path, time_column, marker_column):
    previous = False
    edges = []
    with path.open(newline="") as handle:
        for row in csv.DictReader(handle):
            value = float(row[marker_column]) > 0
            if value and not previous:
                t = float(row[time_column])
                if not math.isfinite(t) or (edges and t <= edges[-1]):
                    raise ValueError("rising edge timestamps must be finite and increasing")
                edges.append(t)
            previous = value
    if len(edges) < 4:
        raise ValueError("capture at least four rising edges")
    # Enabling the PWM pin can expose a partial first period.
    return [(b - a) * 1e6 for a, b in zip(edges[1:], edges[2:])]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("capture", type=Path)
    p.add_argument("--time-column", default="Time [s]")
    p.add_argument("--marker-column", default="PA5")
    p.add_argument("--rate", type=float, default=1000)
    args = p.parse_args()
    if args.rate <= 0:
        p.error("rate must be positive")
    spans = intervals(args.capture, args.time_column, args.marker_column)
    errors = sorted(abs(span - 1e6 / args.rate) for span in spans)
    print(json.dumps({
        "intervals": len(spans), "median_us": median(spans), "min_us": min(spans), "max_us": max(spans),
        "p99_absolute_error_us": errors[math.ceil(0.99 * len(errors)) - 1],
    }, indent=2))


if __name__ == "__main__":
    main()
