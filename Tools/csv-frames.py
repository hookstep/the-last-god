# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
""" step 0: frame pacing from a UE CSV profile (-csvCaptureFrames / csvprofile start):
  python3 Tools/csv-frames.py <Profile.csv> [--skip SECONDS] [--json out.json]
FrameTime percentiles (mean, p50, p95, p99, max), frames over 16.7 / 33.3 ms, and the GameThread / RenderThread / GPU
times at p95. --skip drops the first SECONDS of the capture (map load, first frames)."""
import csv, json, sys
csv.field_size_limit(1 << 30)

def pct(v, q):
    s = sorted(v)
    return s[min(len(s) - 1, int(round(q * (len(s) - 1))))] if s else 0.0

args = sys.argv[1:]
path = args[0]
skip = float(args[args.index("--skip") + 1]) if "--skip" in args else 0.0
out = args[args.index("--json") + 1] if "--json" in args else None
rows = []
with open(path, newline="") as f:
    r = csv.reader(f)
    head = next(r)
    for row in r:
        if not row or row[0] in ("[HasHeaderRowAtEnd]", "EVENTS") or len(row) < len(head) - 2: continue
        rows.append(row)
col = {n: i for i, n in enumerate(head)}
def series(name):
    i = col.get(name)
    if i is None: return []
    v = []
    for row in rows:
        try: v.append(float(row[i]))
        except (ValueError, IndexError): v.append(0.0)
    return v
ft = series("FrameTime")
t = 0.0; first = 0
for k, x in enumerate(ft):
    if t >= skip * 1000.0: first = k; break
    t += x
res = {"file": path, "skip_s": skip, "frames": len(ft) - first, "seconds": round(sum(ft[first:]) / 1000.0, 1)}
for name, key in (("FrameTime", "frame"), ("GameThreadTime", "game"), ("RenderThreadTime", "render"), ("GPUTime", "gpu"), ("RHIThreadTime", "rhi")):
    v = series(name)[first:]
    if not v: continue
    res[key] = {"mean": round(sum(v) / len(v), 2), "p50": round(pct(v, 0.5), 2), "p95": round(pct(v, 0.95), 2), "p99": round(pct(v, 0.99), 2), "max": round(max(v), 2)}
v = ft[first:]
res["over_16_7"] = sum(1 for x in v if x > 16.7)
res["over_33_3"] = sum(1 for x in v if x > 33.3)
# the longest frames and when they happened (seconds into the capture)
t = 0.0; worst = []
for k, x in enumerate(ft):
    if k >= first: worst.append((x, round(t / 1000.0, 2)))
    t += x
res["worst"] = [{"ms": round(x, 1), "at_s": s} for x, s in sorted(worst, reverse=True)[:8]]
print(json.dumps(res, indent=1))
if out: json.dump(res, open(out, "w"), indent=1)
