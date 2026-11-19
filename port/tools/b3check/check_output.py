#!/usr/bin/env python3
"""Checks the output folder of the b3check glue run (test_b3check_glue.c 'on'): one timestamped run folder
under Data/Logs/b3check with summary.json (valid JSON, the planted faults and nothing else), stops.jsonl
(one valid line per stop) and the PNG files named NNN_<pad>_vK.png."""
import json, os, sys, re

crash = sys.argv[1] == "--crash"
root = sys.argv[-1]
base = os.path.join(root, "Data", "Logs", "b3check")
runs = os.listdir(base)
assert len(runs) == 1 and re.fullmatch(r"\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d", runs[0]), runs
d = os.path.join(base, runs[0])
s = json.load(open(os.path.join(d, "summary.json")))
stops = [json.loads(l) for l in open(os.path.join(d, "stops.jsonl"))]
files = sorted(os.listdir(d))
fails = []
def check(c, m):
    if not c: fails.append(m)

if crash:
    check(s["result"] == "crash" and s["reason"] == "exception 0xc0000005", "crash result %r" % s["result"])
    check(s["difficulty"] == "Agent", "difficulty Agent")
    check("last_stop" in s and s["last_stop"]["stop"] >= 1, "last stop recorded")
    check(len(stops) == s["last_stop"]["stop"] - 1, "stops.jsonl holds the finished stops")
    if fails:
        print("\n".join("FAIL: " + f for f in fails)); sys.exit(1)
    print("check_output --crash: crash summary OK (last stop %d %s)" % (s["last_stop"]["stop"], s["last_stop"]["pad"]))
    sys.exit(0)

check(s["result"] == "issues", "result issues: %s" % s["result"])
check(s["difficulty"] == "007", "difficulty")
check(s["intro"]["ended"] == 1 and s["intro"]["alarm_during_intro"] == 1, "intro + alarm during intro")
check(s["stops_planned"] == 4 and s["stops_done"] == 4, "4 stops")
check(s["guards"] == {"records": 3, "spawned": 2, "not_spawned": [{"chrnum": 12, "pad": 7, "pad_name": "K1_guard_missing"}]}, "guards %r" % s["guards"])
c = s["issue_counts"]
want = {"guard_not_spawned": 1, "guard_in_geometry": 1, "guard_overlap": 1, "alarm": 1, "teleport_refused": 1,
        "bond_wrong_room": 1, "walk_stuck": 1, "shot_blank": 1}
for k, v in c.items():
    check(v == want.get(k, 0), "issue count %s = %d (want %d)" % (k, v, want.get(k, 0)))
check(len(s["issues"]) == sum(want.values()), "issue list length")
check(len(s["alarms"]) == 1 and s["alarms"][0]["intro"] == 1, "alarm entry")
# route order: top down by origin y -> S3K, W1, K1, G5
check([x["room"] for x in stops] == ["S3K", "W1", "K1", "G5"], "route order %r" % [x["room"] for x in stops])
check([x["stop"] for x in stops] == [1, 2, 3, 4], "1-based stop numbers")
check(stops[0]["pad"] == "S3_start" and stops[0]["bond"] == "ok" and stops[0]["walk"] == "arrived", "S3K stop %r" % stops[0])
check(stops[1]["walk"] == "stuck", "W1 stuck")
check(stops[2]["bond"] == "teleport_refused" and stops[2]["pad"] == "K1" and stops[2]["waypoint"] == -1 and stops[2]["shots"] == 0, "K1 refused, no shots %r" % stops[2])
check(not any(f.startswith("003_") for f in files), "no shots for the refused stop")
check(stops[3]["bond"] == "wrong_room", "G5 wrong room")
pngs = [f for f in files if f.endswith(".png")]
check(all(re.fullmatch(r"\d{3}_[A-Za-z0-9_-]+_v\d\.png", f) for f in pngs), "png names %r" % pngs)
check("001_S3_start_v0.png" in pngs and "001_S3_start_v1.png" in pngs and "004_G5_hub_v1.png" in pngs, "stop shots")
check(any(f.startswith("000_intro_t") for f in pngs), "intro shots")
check(s["shots"]["ok"] == len(pngs) and s["shots"]["blank"] == 1 and s["shots"]["failed"] == 0, "shot counts %r vs %d" % (s["shots"], len(pngs)))
check("b3check.log" in files, "log file")
if fails:
    print("\n".join("FAIL: " + f for f in fails)); sys.exit(1)
print("check_output: summary.json + stops.jsonl + %d PNG names OK (%s)" % (len(pngs), runs[0]))
