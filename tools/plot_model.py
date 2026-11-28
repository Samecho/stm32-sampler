import argparse
import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("data", type=Path)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    with args.data.open(newline="") as handle:
        rows = list(csv.DictReader(handle))
    labels = [f"{int(row['baud']):,} baud" for row in rows]
    fig, ax = plt.subplots(figsize=(6.8, 3.7), layout="constrained")
    total = [0] * len(rows)
    for key, label, color in (
        ("sent", "Transmitted", "#1b7f8e"),
        ("dropped", "Dropped by queue", "#aa6639"),
        ("pending", "Queued or sending", "#adb7bf"),
    ):
        values = [int(row[key]) for row in rows]
        bars = ax.bar(labels, values, bottom=total, label=label, color=color, width=0.52)
        ax.bar_label(bars, labels=[str(count) if count else "" for count in values], label_type="center", color="white")
        total = [x + y for x, y in zip(total, values)]
    ax.set_ylim(0, max(total) * 1.22)
    ax.set_title("UART saturation in a 10-second host model", loc="left")
    ax.set_ylabel("32-sample blocks")
    ax.legend(ncols=3, loc="upper center", frameon=False, fontsize=9)
    ax.spines[["top", "right"]].set_visible(False)
    ax.set_axisbelow(True)
    ax.grid(axis="y", alpha=0.2)
    fig.savefig(args.image, dpi=160)


if __name__ == "__main__":
    main()
