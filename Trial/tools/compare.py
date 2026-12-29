#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright © 2026 Belisoful
"""Compares the stored frames of the trial.

compare.py <frames folder> [--cases <folder>] [--json <file>]

The frames folder holds <host>/<effect>/<case>.frame, where the host `original` is the example in its own library's
mini host. Each frame is a line of JSON and then premultiplied float RGBA, the lowest row first.

Every host is compared with the original, and a tile with the same part of the whole frame that the same host
rendered. A missing frame or a failed render counts as a failure.
"""
import argparse
import array
import json
import pathlib
import sys

HOSTS = ["ofx", "ae", "fxplug"]


def read(path):
    if not path.exists():
        return {"error": "no frame"}, None
    data = path.read_bytes()
    end = data.index(b"\n")
    header = json.loads(data[:end])
    pixels = array.array("f")
    pixels.frombytes(data[end + 1:])
    if "error" not in header:
        left, bottom, right, top = header["bounds"]
        if len(pixels) != (right - left) * (top - bottom) * 4:
            header = {"error": "the size of the frame is wrong"}
    return header, pixels


def difference(a, b):
    """The largest difference of a channel, and its place in the list. A value that is not a number is infinite."""
    most, place = 0.0, 0
    for i, (p, q) in enumerate(zip(a, b)):
        d = abs(p - q)
        if d != d:
            return float("inf"), i
        if d > most:
            most, place = d, i
    return most, place


def part(header, pixels, bounds):
    left, bottom, right, _ = header["bounds"]
    width = right - left
    out = array.array("f")
    for y in range(bounds[1] - bottom, bounds[3] - bottom):
        start = (y * width + bounds[0] - left) * 4
        out.extend(pixels[start:start + (bounds[2] - bounds[0]) * 4])
    return out


def values(a, b):
    """The largest difference of a parameter after the case."""
    most = 0.0
    for key, first in a.get("params", {}).items():
        second = b.get("params", {}).get(key)
        if second is None or len(first) != len(second):
            return float("inf")
        most = max([most] + [abs(p - q) for p, q in zip(first, second)])
    return most


def check(name, a, b, allowed, results):
    (head_a, pixels_a), (head_b, pixels_b) = a, b
    for head in (head_a, head_b):
        if "error" in head:
            results.append({"name": name, "ok": False, "text": head["error"]})
            return
    if head_a["bounds"] != head_b["bounds"]:
        results.append({"name": name, "ok": False, "text": f"bounds {head_a['bounds']} and {head_b['bounds']}"})
        return
    most, place = difference(pixels_a, pixels_b)
    params = values(head_a, head_b)
    ok = most <= allowed and params <= 1e-3
    text = f"pixels {most:.2g}"
    if most > allowed:
        width = head_a["bounds"][2] - head_a["bounds"][0]
        pixel = place // 4
        text += f" of {allowed:.2g} allowed, at column {pixel % width}, row {pixel // width}, channel {'RGBA'[place % 4]}: {pixels_a[place]:.4f} and {pixels_b[place]:.4f}"
    if params > 1e-3:
        text += f", parameters differ by {params:.3g}"
    results.append({"name": name, "ok": ok, "text": text, "difference": most})


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("frames", type=pathlib.Path)
    parser.add_argument("--cases", type=pathlib.Path, default=pathlib.Path(__file__).parent.parent / "cases")
    parser.add_argument("--json", type=pathlib.Path)
    parser.add_argument("--hosts", default=",".join(HOSTS))
    options = parser.parse_args()
    results = []
    for path in sorted(options.cases.glob("*.json")):
        file = json.loads(path.read_text())
        effect = file["effect"]
        by_name = {one["name"]: one for one in file["cases"]}
        for host in options.hosts.split(","):
            folder = options.frames / host / effect
            if "place" in file:
                found = read(folder / f"{file['cases'][0]['name']}.frame")[0].get("control")
                results.append({"name": f"{effect}: the control on {host}", "ok": found == file["place"].get(host), "text": str(found)})
            for one in file["cases"]:
                # An 8-bit host rounds a straight color, and the render rounds once more.
                allowed = 2.1 / 255 if one.get("bits") == 8 else file.get("allowed", 1e-4)
                frame = read(folder / f"{one['name']}.frame")
                if one.get("gpu") and frame[0].get("device") == "CPU":
                    results.append({"name": f"{effect} {one['name']}: {host} on the GPU", "ok": False, "text": "the CPU rendered it"})
                if "expect" in one:
                    # An effect without an original states the values the case leaves.
                    wanted = one["expect"].get(host, {})
                    found = {k: frame[0].get("params", {}).get(k, [None])[0] for k in wanted}
                    ok = "error" not in frame[0] and all(found[k] is not None and abs(found[k] - v) < 1e-6 for k, v in wanted.items())
                    results.append({"name": f"{effect} {one['name']}: {host}", "ok": ok, "text": frame[0].get("error") or f"values {found}, expected {wanted}"})
                    continue
                check(f"{effect} {one['name']}: {host} and the original", frame, read(options.frames / "original" / effect / f"{one['name']}.frame"), allowed, results)
                if "tile" in one and "error" not in frame[0]:
                    # The whole frame with the same values is another case of the file.
                    same = [n for n, other in by_name.items() if {k: v for k, v in other.items() if k != "name"} == {k: v for k, v in one.items() if k not in ("name", "tile")}]
                    for other in same:
                        whole = read(folder / f"{other}.frame")
                        if "error" not in whole[0]:
                            head = dict(frame[0])
                            check(f"{effect} {one['name']}: {host}, the tile and the whole", frame, (head, part(*whole, one["tile"])), 1e-6, results)
    failed = [r for r in results if not r["ok"]]
    for r in results:
        print(("pass  " if r["ok"] else "FAIL  ") + r["name"] + ": " + r["text"])
    print(f"{len(results) - len(failed)} of {len(results)} comparisons pass")
    if options.json:
        options.json.write_text(json.dumps(results, indent="\t") + "\n")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
