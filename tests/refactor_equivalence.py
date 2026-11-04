"""Compare real kernel CLI output across refactors, recipes and request orders.

The suite is an external JSON fixture with cases containing a name, recipe path,
chunk coordinates and optional surface points (all coordinates are game-space).
Each case uses two fresh CLI processes and isolated regional-cache directories.
The first process generates every chunk twice; the second reverses the order.
This measures the offline kernel only, not native structures or gameplay.
"""
import argparse
import hashlib
import json
import math
import platform
import shutil
import subprocess
import time
from pathlib import Path


def digest(data):
    return hashlib.sha256(data).hexdigest()


def distribution(values):
    ordered = sorted(values)
    if not ordered:
        return {"count": 0}
    return {"count": len(values), "sum": sum(values), "max": ordered[-1], **{
        f"p{p}": ordered[max(0, math.ceil(len(values) * p / 100) - 1)]
        for p in (50, 95, 99)}}


def execute(executable, recipe, coordinates, points, folder, repeat, timeout):
    folder.mkdir(parents=True, exist_ok=False)
    copied = folder / "native-input.json"
    shutil.copyfile(recipe, copied)
    queries, outputs = [], []
    phases = ("first", "repeat") if repeat else ("first",)
    for phase in phases:
        for x, z in coordinates:
            file = folder / f"{phase}_{x}_{z}.bin"
            queries.append({"cx": x, "cz": z, "output": str(file)})
            outputs.append((phase, x, z, file))
    # Surface probes follow generation, so they cannot warm the first requests.
    queries.extend([[x + 32768, z + 32768] for x, z in points])
    request = "".join(json.dumps(q, ensure_ascii=False) + "\n" for q in queries)
    (folder / "requests.jsonl").write_text(request, encoding="utf-8")
    started = time.perf_counter()
    proc = subprocess.run([str(executable), str(copied)], input=request,
                          capture_output=True, text=True, encoding="utf-8",
                          errors="strict", timeout=timeout)
    elapsed = 1000 * (time.perf_counter() - started)
    (folder / "stderr.txt").write_text(proc.stderr, encoding="utf-8")
    (folder / "responses.jsonl").write_text(proc.stdout, encoding="utf-8")
    proc.check_returncode()
    rows = [json.loads(line) for line in proc.stdout.splitlines()]
    if len(rows) != len(queries):
        raise RuntimeError(f"CLI response count differs: {folder}")
    generated, metrics = {}, []
    for (phase, x, z, file), row in zip(outputs, rows):
        data = file.read_bytes()
        if data[:4] not in (b"KW2\0", b"KW3\0") or len(data) != row["bytes"]:
            raise RuntimeError(f"Invalid encoded chunk: {file}")
        key = f"{x},{z}"
        value = {"cx": x, "cz": z, "bytes": len(data), "sha256": digest(data)}
        if phase == "repeat" and generated[key] != value:
            raise RuntimeError(f"Repeated output differs: {file}")
        generated[key] = value
        metrics.append({"phase": phase, "cx": x, "cz": z, **row})
    surfaces = [{"gameX": x, "gameZ": z, "sample": row}
                for (x, z), row in zip(points, rows[len(outputs):])]
    timing = {}
    for phase in phases:
        chosen = [row for row in metrics if row["phase"] == phase]
        timing[phase] = {key: distribution([row[key] for row in chosen])
                         for key in ("ms", "surfaceMs", "columnMs", "featureMs", "undergroundMs")}
        timing[phase]["forestMs"] = [distribution([row["forestMs"][i] for row in chosen])
                                           for i in range(5)]
    return {"chunks": generated, "surfaces": surfaces, "processWallMs": elapsed,
            "timings": timing, "chunkMetrics": metrics}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--suite", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--compare", type=Path)
    parser.add_argument("--source-commit", default="unrecorded")
    parser.add_argument("--timeout", default=600, type=int)
    args = parser.parse_args()
    executable = args.exe.resolve(strict=True)
    suite_path = args.suite.resolve(strict=True)
    suite_bytes = suite_path.read_bytes()
    suite = json.loads(suite_bytes)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    names = [case["name"] for case in suite["cases"]]
    if len(names) != len(set(names)):
        raise ValueError("Duplicate case name")
    baseline = json.loads(args.compare.read_text(encoding="utf-8")) if args.compare else None
    report = {"schema": 1, "sourceCommit": args.source_commit,
              "suiteSha256": digest(suite_bytes), "executableSha256": digest(executable.read_bytes()),
              "platform": platform.platform(), "cases": [],
              "measurementScope": "offline CLI kernel; isolated regional caches; first and repeated chunk calculations; no native structure, queue, mesh, renderer or gameplay measurement",
              "gameplayTestPerformed": False}
    if baseline and (baseline["schema"] != 1 or baseline["suiteSha256"] != report["suiteSha256"]):
        raise RuntimeError("Baseline schema/suite mismatch")
    for case in suite["cases"]:
        name = case["name"]
        if not name or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789-_" for c in name):
            raise ValueError(f"Invalid case name: {name}")
        recipe = (suite_path.parent / case["recipe"]).resolve(strict=True)
        coordinates = case["chunks"]
        if not coordinates or len(coordinates) > 128 or len({tuple(p) for p in coordinates}) != len(coordinates):
            raise ValueError(f"Empty, excessive or duplicate coordinates: {name}")
        points = case.get("points", [[x * 16 + 8, z * 16 + 8] for x, z in coordinates])
        if len(points) > 1024:
            raise ValueError("Excessive surface probes")
        frozen = json.loads(recipe.read_bytes())
        forward = execute(executable, recipe, coordinates, points, output / name / "forward", True, args.timeout)
        reverse = execute(executable, recipe, list(reversed(coordinates)), points, output / name / "reverse", False, args.timeout)
        for key in ("chunks", "surfaces"):
            if forward[key] != reverse[key]:
                raise RuntimeError(f"Request order changes {key}: {name}")
        entry = {"name": name, "recipeSha256": digest(recipe.read_bytes()),
                 "kernel": frozen.get("version"), "seed": frozen.get("seedManifest", {}).get("terrainSeed"),
                 "capabilityProfile": frozen.get("capabilityProfile"), "chunks": forward["chunks"],
                 "surfaces": forward["surfaces"], "repeatedEqual": True, "reorderedEqual": True,
                 "forward": {k: v for k, v in forward.items() if k not in ("chunks", "surfaces")},
                 "reverse": {k: v for k, v in reverse.items() if k not in ("chunks", "surfaces")}}
        if baseline:
            old = next((c for c in baseline["cases"] if c["name"] == name), None)
            if old is None:
                raise RuntimeError(f"Missing baseline case: {name}")
            for key in ("recipeSha256", "kernel", "seed", "capabilityProfile", "chunks", "surfaces"):
                if entry[key] != old[key]:
                    raise RuntimeError(f"Baseline differs: {name}/{key}")
            entry["baselineEqual"] = True
        report["cases"].append(entry)
        (output / "progress.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        print(json.dumps({"case": name, "chunks": len(coordinates), "repeatedEqual": True,
                          "reorderedEqual": True, "baselineEqual": entry.get("baselineEqual"),
                          "firstMs": forward["timings"]["first"]["ms"],
                          "repeatMs": forward["timings"]["repeat"]["ms"]}), flush=True)
    report["chunksCompared"] = sum(len(c["chunks"]) for c in report["cases"])
    report["generationCalls"] = report["chunksCompared"] * 3
    if baseline:
        report["baselineEqual"] = True
        report["baselineReportSha256"] = digest(args.compare.read_bytes())
    (output / "result.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
