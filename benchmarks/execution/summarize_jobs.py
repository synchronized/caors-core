# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""将同一平台的 Jobs 逐样本 CSV 汇总为每次运行的独立结果。"""

import argparse
import csv
import math
import sys
from collections import defaultdict
from pathlib import Path
from statistics import mean


def percentile(values, p):
    return sorted(values)[math.ceil(len(values) * p / 100) - 1]


def summarize(path, platform, run, writer):
    groups = defaultdict(list)
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            groups[row["shape"], row["drive"], row["graph"]].append(row)
    expected = {
        (shape, drive, graph)
        for shape in ("chain", "wide", "fork_join", "irregular", "mixed")
        for drive in ("direct", "inline", "manual", "automatic")
        for graph in (("reuse",) if drive == "direct" else ("reuse", "rebuild"))
    }
    if groups.keys() != expected:
        raise ValueError(f"{path}: 负载组合不完整")
    for (shape, drive, graph), rows in groups.items():
        if [int(row["sample"]) for row in rows] != list(range(256)):
            raise ValueError(f"{path}: {shape}/{drive}/{graph} 样本缺失或重复")
        latency = [int(row["total_ns"]) for row in rows]
        counts = {int(row["caller_new_calls"]) for row in rows}
        if len(counts) != 1:
            raise ValueError(f"{path}: 同组样本应引用同一计数轮")
        times = [mean(latency), *(percentile(latency, p) for p in (50, 95, 99))]
        for key, applicable in (("build_ns", graph == "rebuild"),
                                ("submit_ns", drive in ("manual", "automatic"))):
            times.append(percentile([int(row[key]) for row in rows], 50) if applicable else None)
        micros = [f"{ns / 1000:.3f}" if ns is not None else "" for ns in times]
        writer.writerow([platform, run, shape, drive, graph, len(rows), *micros, counts.pop()])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform")
    parser.add_argument("samples", nargs="+", type=Path)
    args = parser.parse_args()
    output = csv.writer(sys.stdout, lineterminator="\n")
    output.writerow(["platform", "run", "shape", "drive", "graph", "samples", "mean_us",
                     "p50_us", "p95_us", "p99_us", "build_p50_us", "submit_p50_us",
                     "caller_new_calls"])
    for index, sample_file in enumerate(args.samples, start=1):
        summarize(sample_file, args.platform, index, output)
