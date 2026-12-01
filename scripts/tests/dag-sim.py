#!/usr/bin/env python3
# PROTOTYPE - design simulation only; not wired into scripts/check.sh; canonical behaviour change requires owner approval of Q1.
# Simulates list scheduling of the required-lane rows from logged durations. Python 3 stdlib only; run with `python3 -I`.
# Usage: dag-sim.py --workers N --log PATH --edges PATH [--cap 8] [--inventory checks/inventory.tsv] [--out DIR] [--weights TSV]
#        --weights TSV: a TSV whose first two columns are id and weight (checks/dag.tsv works as is); overrides the built-in WEIGHTS.
#        dag-sim.py --selftest
import sys, re, os, argparse

WEIGHTS = {"core-mutants": 4, "core-purity-mutations": 4, "build-relocate": 4, "identity-determinism": 2}


def load_log(path):
    d = {}
    for line in open(path):
        m = re.match(r"^(PASS|FAIL) (\S+) (\d+)s", line)
        if m:
            d[m.group(2)] = int(m.group(3))
    return d


def load_inventory(path, lane="required"):
    ids = []
    for line in open(path):
        if line.startswith("#") or not line.strip():
            continue
        f = line.rstrip("\n").split("\t")
        if len(f) > 1 and f[1] == lane:
            ids.append(f[0])
    return ids


def load_weights(path):
    w = {}
    for line in open(path):
        if line.startswith("#") or not line.strip():
            continue
        f = line.rstrip("\n").split("\t")
        if f[0] == "id" or len(f) < 2:
            continue
        w[f[0]] = int(f[1])
    return w


def load_edges(path):
    e = []
    for line in open(path):
        if line.startswith("#") or line.startswith("row\t") or not line.strip():
            continue
        f = line.rstrip("\n").split("\t")
        e.append((f[0], f[1]))
    return e


def build_deps(order, edges):
    pos = {r: i for i, r in enumerate(order)}
    deps = {r: set() for r in order}
    wild = set()
    for r, d in edges:
        if r not in pos:
            continue
        if d == "-":
            continue
        if d == "*":
            wild.add(r)
        elif d in pos:
            deps[r].add(d)
    for r in wild:
        for o in order:
            if o == r:
                continue
            if o in wild and pos[o] > pos[r]:
                continue
            deps[r].add(o)
    return deps


def simulate(order, dur, deps, workers, cap, weights=None):
    w = weights if weights is not None else WEIGHTS
    weight = {r: min(w.get(r, 1), cap) for r in order}
    t = 0
    running = []  # (finish, row, worker)
    done = {}
    start = {}
    cause = {}
    pending = list(order)
    freew = list(range(workers))
    busy = [0] * workers
    last_done = None
    while pending or running:
        started = True
        while started:
            started = False
            for r in pending:
                if not freew or not deps[r].issubset(done):
                    continue
                if sum(weight[x[1]] for x in running) + weight[r] > cap:
                    continue
                wk = min(freew)
                freew.remove(wk)
                running.append((t + dur[r], r, wk))
                start[r] = t
                busy[wk] += dur[r]
                cdeps = [d for d in deps[r] if done[d] == t]
                if cdeps:
                    cause[r] = sorted(cdeps, key=order.index)[-1]
                elif last_done is not None and done.get(last_done) == t:
                    cause[r] = last_done
                else:
                    fin = [x for x, v in done.items() if v == t]
                    cause[r] = fin[0] if fin else None
                pending.remove(r)
                started = True
                break
        if not running:
            raise RuntimeError("deadlock: " + ",".join(pending))
        running.sort()
        t = running[0][0]
        while running and running[0][0] == t:
            f, r, wk = running.pop(0)
            done[r] = f
            freew.append(wk)
            last_done = r
    end = max(done.values())
    # critical path: trace from the last-finishing row through its start cause
    cur = max(order, key=lambda r: (done[r], order.index(r)))
    path = []
    while cur is not None:
        path.append(cur)
        cur = cause.get(cur)
    path.reverse()
    return end, path, [end - b for b in busy], start, done


def report(n, end, path, idle, dur, order):
    cp = " -> ".join("%s(%ds)" % (r, dur[r]) for r in path)
    return "workers=%d simulated_wall_s=%d critical_path_s=%d critical_path=%s idle_s_per_worker=%s result_order=inventory(%d rows)" % (
        n, end, sum(dur[r] for r in path), cp, ",".join(str(i) for i in idle), len(order))


def selftest():
    # 4-row synthetic graph: a -> b, a -> c, (b,c) -> d
    order = ["a", "b", "c", "d"]
    dur = {"a": 2, "b": 3, "c": 5, "d": 1}
    deps = {"a": set(), "b": {"a"}, "c": {"a"}, "d": {"b", "c"}}
    e1 = simulate(order, dur, deps, 1, 4, {})[0]
    assert e1 == 11, e1  # serial identity: sum of durations
    e2, p2, _, _, _ = simulate(order, dur, deps, 2, 4, {})
    assert e2 == 8 and p2 == ["a", "c", "d"], (e2, p2)
    # cap saturation: two weight-3 rows cannot overlap under cap 4 even with 2 workers
    order = ["x", "y"]
    dur = {"x": 4, "y": 4}
    deps = {"x": set(), "y": set()}
    e = simulate(order, dur, deps, 2, 4, {"x": 3, "y": 3})[0]
    assert e == 8, e
    e = simulate(order, dur, deps, 2, 6, {"x": 3, "y": 3})[0]
    assert e == 4, e
    # cap 8: two weight-4 rows overlap (wall equals one duration); three with 3 workers take two durations
    order = ["u", "v", "w"]
    dur = {"u": 4, "v": 4, "w": 4}
    deps = {"u": set(), "v": set(), "w": set()}
    assert simulate(["u", "v"], dur, deps, 2, 8, {"u": 4, "v": 4})[0] == 4
    assert simulate(order, dur, deps, 3, 8, {"u": 4, "v": 4, "w": 4})[0] == 8
    # wildcard rows wait for everything
    order = ["p", "q", "z"]
    dur = {"p": 3, "q": 2, "z": 1}
    d = build_deps(order, [("z", "*")])
    assert d["z"] == {"p", "q"}
    assert simulate(order, dur, d, 3, 4, {})[0] == 4
    print("dag-sim selftest: ok")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--workers", type=int)
    ap.add_argument("--log")
    ap.add_argument("--edges")
    ap.add_argument("--cap", type=int, default=8)
    ap.add_argument("--inventory", default="checks/inventory.tsv")
    ap.add_argument("--out")
    ap.add_argument("--weights")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        selftest()
        return 0
    if not (a.workers and a.log and a.edges):
        ap.error("--workers, --log and --edges are required")
    log = load_log(a.log)
    inv = load_inventory(a.inventory)
    order = [r for r in inv if r in log]
    excluded = [r for r in inv if r not in log]
    deps = build_deps(order, load_edges(a.edges))
    dur = {r: log[r] for r in order}
    end, path, idle, start, done = simulate(order, dur, deps, a.workers, a.cap, load_weights(a.weights) if a.weights else None)
    print("rows_simulated=%d rows_excluded=%s sum_row_durations_s=%d" % (len(order), ",".join(excluded) or "none", sum(dur.values())))
    line = report(a.workers, end, path, idle, dur, order)
    print(line)
    print("result_order=" + ",".join(order))
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        tsv = os.path.join(a.out, "dag-sim.tsv")
        new = not os.path.exists(tsv)
        with open(tsv, "a") as f:
            if new:
                f.write("workers\tsimulated_wall_s\tsum_row_durations_s\tcritical_path_s\tcritical_path\tcap\n")
            f.write("%d\t%d\t%d\t%d\t%s\t%d\n" % (a.workers, end, sum(dur.values()), sum(dur[r] for r in path), ">".join(path), a.cap))
        with open(os.path.join(a.out, "dag-sim.txt"), "a") as f:
            f.write(line + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
