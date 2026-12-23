"""Summarizes the runs of compare.sh: one JSON per scenario and size, and summary.md.

Usage: summarize.py <results> [--a-label <text>] [--b-label <text>]
       summarize.py <results> --single [--a-label <text>]

<results> holds a/ and b/ with one run JSON per scenario, size and repetition, named <scenario>-<size>-<repetition>.json.
With --single it holds a/ only and the summary gives the median of every measure. one-side.txt, when present, lists the
runs ("<scenario> <size>") that only one of the compared binaries has.
"""

import argparse
import json
import os
import re
import statistics
import sys

RUN_NAME = re.compile(r"^(?P<key>S\d+[a-z]*-\d+)-(?P<repetition>\d+)\.json$")
SCENARIO_NAME = re.compile(r"^S(?P<number>\d+)(?P<variant>[a-z]*)$")
STEP_FIELDS = ("p50", "p99", "max")


def loadRuns(results, side):
    runs = {}
    directory = os.path.join(results, side)

    if not os.path.isdir(directory):
        return runs

    for name in os.listdir(directory):
        match = RUN_NAME.match(name)

        if match:
            with open(os.path.join(directory, name), encoding="utf-8") as handle:
                runs.setdefault(match["key"], {})[int(match["repetition"])] = json.load(handle)

    return runs


def flattenScalars(prefix, value, scalars):
    if isinstance(value, bool):
        return

    if isinstance(value, (int, float)):
        scalars[prefix] = value
    elif isinstance(value, dict):
        for name, child in value.items():
            childPrefix = f"{prefix}.{name}" if prefix else name
            flattenScalars(childPrefix, child, scalars)


def median(values):
    return statistics.median(values) if values else None


def sideSummary(runsByRepetition, commit, label):
    runs = [runsByRepetition[repetition] for repetition in sorted(runsByRepetition)]
    systems = {}
    measures = {}

    for run in runs:
        for system in run["systems"]:
            systems.setdefault(system["name"], []).append(system["median"])

        scalars = {}
        flattenScalars("", run["measures"], scalars)

        for name, value in scalars.items():
            measures.setdefault(name, []).append(value)

    return {
        "commit": commit,
        "label": label,
        "runs": runs,
        "median": {
            **{field: median([run["step"][field] for run in runs]) for field in STEP_FIELDS},
            "systems": {name: median(values) for name, values in systems.items()},
            "measures": {name: median(values) for name, values in measures.items()},
        },
    }


def quartileSpread(values):
    if len(values) < 2:
        return 0.0

    quartiles = statistics.quantiles(values, n=4, method="inclusive")

    return quartiles[2] - quartiles[0]


def pairRatios(aRuns, bRuns, field):
    ratios = []

    for repetition in sorted(set(aRuns) & set(bRuns)):
        before = aRuns[repetition]["step"][field]

        if before:
            ratios.append(bRuns[repetition]["step"][field] / before)

    return {
        "values": ratios,
        "min": min(ratios) if ratios else None,
        "max": max(ratios) if ratios else None,
        "iqr": quartileSpread(ratios),
    }


def medianRatio(a, b, field):
    return b["median"][field] / a["median"][field] if a["median"][field] else None


def worldHashes(runs):
    return {run["measures"]["worldHash"] for run in runs if "worldHash" in run["measures"]}


# A variant (S8w) sorts right after its base scenario (S8).
def keyOrder(key):
    scenario, size = key.split("-")
    name = SCENARIO_NAME.match(scenario)

    return int(name["number"]), name["variant"], int(size)


def summarizeKey(aRuns, bRuns, aLabel, bLabel):
    first = next(iter(aRuns.values()))
    a = sideSummary(aRuns, first["commit"], aLabel)
    b = sideSummary(bRuns, next(iter(bRuns.values()))["commit"], bLabel)

    result = {
        "scenario": first["scenario"],
        "size": first["size"],
        "a": a,
        "b": b,
        "ratio": {field: medianRatio(a, b, field) for field in ("p50", "p99")},
        "pairs": {field: pairRatios(aRuns, bRuns, field) for field in ("p50", "p99")},
    }

    aHashes = worldHashes(a["runs"])
    bHashes = worldHashes(b["runs"])

    if aHashes or bHashes:
        result["worldHashEqual"] = len(aHashes) == 1 and aHashes == bHashes

    return result


def formatNumber(value, pattern="{:.3f}"):
    return "-" if value is None else pattern.format(value)


def spreadText(pairs):
    return f"{formatNumber(pairs['min'])} to {formatNumber(pairs['max'])} (IQR {formatNumber(pairs['iqr'])})"


def runsOfOneSide(results, aRuns, bRuns):
    keys = set(aRuns) ^ set(bRuns)
    listing = os.path.join(results, "one-side.txt")

    if os.path.isfile(listing):
        with open(listing, encoding="utf-8") as handle:
            keys.update("-".join(line.split()) for line in handle if line.strip())

    return sorted(keys, key=keyOrder)


def writeText(results, name, text):
    with open(os.path.join(results, name), "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)


def writeKey(results, key, summary):
    writeText(results, f"{key}.json", json.dumps(summary, indent=2) + "\n")


def overrideNote(sides):
    if not any(run.get("stepsOverridden") for side in sides for run in side["runs"]):
        return []

    return ["", "The runs used `--steps`: a short check of the script, not the frozen length. These numbers are not a baseline."]


def hashComparisonText(isEqual):
    if isEqual is None:
        return "-"

    return "equal" if isEqual else "DIFFERENT"


def summaryRow(result):
    hashText = hashComparisonText(result.get("worldHashEqual"))

    return (
        f"| {result['scenario']} | {result['size']} | {formatNumber(result['a']['median']['p50'], '{:.0f}')} "
        f"| {formatNumber(result['b']['median']['p50'], '{:.0f}')} | {formatNumber(result['ratio']['p50'])} "
        f"| {spreadText(result['pairs']['p50'])} | {formatNumber(result['ratio']['p99'])} "
        f"| {spreadText(result['pairs']['p99'])} | {hashText} |"
    )


def writeSummary(results, summaries, oneSide, aLabel, bLabel):
    lines = [
        f"# {bLabel} against {aLabel}",
        "",
        f"Ratios are {bLabel} over {aLabel}. Step times are the median over repetitions, in nanoseconds.",
        "",
        f"| scenario | size | {aLabel} p50 | {bLabel} p50 | ratio p50 | pairs p50 | ratio p99 | pairs p99 | world hash |",
        "|---|---|---|---|---|---|---|---|---|",
    ]
    lines += [summaryRow(summaries[key]) for key in sorted(summaries, key=keyOrder)]

    if oneSide:
        lines += ["", "## Listed by one commit only", ""]
        lines += [f"- {key}" for key in oneSide]

    lines += overrideNote([result[side] for result in summaries.values() for side in ("a", "b")])

    writeText(results, "summary.md", "\n".join(lines) + "\n")


def summarize(results, aLabel, bLabel):
    aRuns = loadRuns(results, "a")
    bRuns = loadRuns(results, "b")
    summaries = {}

    for key in sorted(set(aRuns) & set(bRuns), key=keyOrder):
        summaries[key] = summarizeKey(aRuns[key], bRuns[key], aLabel, bLabel)
        writeKey(results, key, summaries[key])

    writeSummary(results, summaries, runsOfOneSide(results, aRuns, bRuns), aLabel, bLabel)

    return summaries


def singleSection(key, side):
    lines = ["", f"## {key}", "", "| measure | median |", "|---|---|"]
    lines += [f"| {name} | {value} |" for name, value in sorted(side["median"]["measures"].items())]

    return lines


def writeSingleSummary(results, summaries, label):
    commit = next(iter(summaries.values()))["a"]["commit"]
    lines = [f"# {label}: {commit}", "", "Each value is the median over repetitions."]

    for key, summary in summaries.items():
        lines += singleSection(key, summary["a"])

    lines += overrideNote([summary["a"] for summary in summaries.values()])

    writeText(results, "summary.md", "\n".join(lines) + "\n")


def summarizeSingle(results, label):
    runs = loadRuns(results, "a")
    summaries = {}

    for key in sorted(runs, key=keyOrder):
        first = next(iter(runs[key].values()))

        summaries[key] = {"scenario": first["scenario"], "size": first["size"], "a": sideSummary(runs[key], first["commit"], label)}
        writeKey(results, key, summaries[key])

    if summaries:
        writeSingleSummary(results, summaries, label)

    return summaries


def main(arguments):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])

    parser.add_argument("results")
    parser.add_argument("--a-label", default="A")
    parser.add_argument("--b-label", default="B")
    parser.add_argument("--single", action="store_true")

    options = parser.parse_args(arguments)

    if options.single:
        summaries = summarizeSingle(options.results, options.a_label)
    else:
        summaries = summarize(options.results, options.a_label, options.b_label)

    if not summaries:
        print(f"summarize: no run found in {options.results}", file=sys.stderr)
        return 1

    print(f"wrote {len(summaries)} summaries and summary.md in {options.results}")

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
