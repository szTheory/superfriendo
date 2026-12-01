# scripts/lib/dag.awk - validates checks/dag.tsv against the inventory and emits the scheduler plan.
# POSIX awk only (macOS awk is the BWK build): no gawk functions, no length(array).
# Usage: awk -v mode=plan|lint -v lane=LANE -v inv=INVENTORY -f scripts/lib/dag.awk checks/dag.tsv
# DAG TABLE: TAB separated, '#' comments, header "id weight depends_on evidence", one row per runnable
#   inventory row. weight is an integer 1..4 (the row's real build parallelism, global cap 4).
#   depends_on is '-', a comma-separated id list, or '*' (every other row of the same lane, except
#   wildcard rows that come later in inventory order).
# Runnable lanes: required scheduled measured owner-local tracer-rust, with a cmd other than '-'.
# Errors are lines "DAG TOKEN DETAIL" (E_COLUMNS E_DUP E_UNKNOWN_ID E_NO_DECL E_BAD_WEIGHT E_BAD_EDGE
# E_CYCLE) and the exit status is 1. mode=plan checks the requested lane's declarations and cycles and,
# with no error, prints one line per declared row of that lane in inventory order:
#   ID<US>WEIGHT<US>DEP1,DEP2   (wildcards expanded in inventory order, '-' for none; US is octal 037)
# mode=lint checks every runnable lane and prints only errors.

function runnable_lane(l) {
  return (l == "required" || l == "scheduled" || l == "measured" || l == "owner-local" || l == "tracer-rust")
}
function err(tok, detail) { print "DAG " tok " " detail; nerr++ }

BEGIN { FS = "\t"; nerr = 0; nd = 0 }
/^#/ || /^[ \t]*$/ { next }
$1 == "id" && $2 == "weight" { next }
{ nd++; dnf[nd] = NF; did[nd] = $1; dw[nd] = $2; ddep[nd] = $3 }

END {
  ni = 0
  while ((getline line < inv) > 0) {
    if (line ~ /^#/ || line ~ /^[ \t]*$/) continue
    n = split(line, f, "\t")
    if (f[1] == "id" && f[2] == "lane") continue
    ni++
    iid[ni] = f[1]; ilane[ni] = f[2]
    isrun[ni] = (runnable_lane(f[2]) && f[4] != "-") ? 1 : 0
    if (!(f[1] in first)) first[f[1]] = ni
  }
  close(inv)

  # declarations
  for (k = 1; k <= nd; k++) {
    id = did[k]
    if (dnf[k] != 4) { err("E_COLUMNS", id " row " k " has " dnf[k] " columns, expected 4"); continue }
    if (id in declared) { err("E_DUP", id); continue }
    declared[id] = k
    if (!(id in first)) { err("E_UNKNOWN_ID", id " is not an inventory row"); bad[id] = 1; continue }
    if (!isrun[first[id]]) { err("E_UNKNOWN_ID", id " is not a runnable inventory row"); bad[id] = 1; continue }
    if (dw[k] !~ /^[1-4]$/) { err("E_BAD_WEIGHT", id " weight '" dw[k] "' is not an integer 1 to 4"); bad[id] = 1 }
  }

  # edges
  for (k = 1; k <= nd; k++) {
    id = did[k]
    if (dnf[k] != 4 || (id in bad) || declared[id] != k) continue
    dd = ddep[k]
    wild[id] = 0
    ndep[id] = 0
    if (dd == "-" || dd == "") continue
    if (dd == "*") { wild[id] = 1; continue }
    m = split(dd, t, ",")
    for (j = 1; j <= m; j++) {
      d = t[j]
      if (d == "*" || d == "-" || d == "") { err("E_BAD_EDGE", id " -> '" d "' mixes a wildcard or placeholder with ids"); continue }
      if (d == id) { err("E_BAD_EDGE", id " -> " d " self edge"); continue }
      if (!(d in first)) { err("E_BAD_EDGE", id " -> " d " unknown id"); continue }
      if (!isrun[first[d]]) { err("E_BAD_EDGE", id " -> " d " is not a runnable row"); continue }
      if (ilane[first[d]] != ilane[first[id]]) { err("E_BAD_EDGE", id " -> " d " crosses lanes"); continue }
      ndep[id]++
      depof[id, ndep[id]] = d
    }
  }

  # coverage
  for (i = 1; i <= ni; i++) {
    if (!isrun[i] || first[iid[i]] != i) continue
    if (mode == "plan" && ilane[i] != lane) continue
    if (!(iid[i] in declared)) err("E_NO_DECL", iid[i])
  }

  # per-lane dependency expansion and cycle check
  nl = 0
  for (i = 1; i <= ni; i++) {
    l = ilane[i]
    if (!isrun[i] || first[iid[i]] != i) continue
    if (mode == "plan" && l != lane) continue
    if (!(iid[i] in declared) || (iid[i] in bad)) continue
    seen = 0
    for (q = 1; q <= nl; q++) if (lanes[q] == l) seen = 1
    if (!seen) lanes[++nl] = l
  }
  for (q = 1; q <= nl; q++) {
    l = lanes[q]
    cnt = 0
    for (i = 1; i <= ni; i++) {
      if (!isrun[i] || first[iid[i]] != i || ilane[i] != l) continue
      if (!(iid[i] in declared) || (iid[i] in bad)) continue
      cnt++; ord[cnt] = iid[i]; pos[iid[i]] = cnt
    }
    for (a = 1; a <= cnt; a++) {
      id = ord[a]
      for (b = 1; b <= cnt; b++) dep[a, b] = 0
      if (wild[id]) {
        for (b = 1; b <= cnt; b++) {
          if (b == a) continue
          if (wild[ord[b]] && b > a) continue
          dep[a, b] = 1
        }
      } else {
        for (j = 1; j <= ndep[id]; j++) if (depof[id, j] in pos && pos[depof[id, j]] <= cnt && ord[pos[depof[id, j]]] == depof[id, j]) dep[a, pos[depof[id, j]]] = 1
      }
    }
    for (a = 1; a <= cnt; a++) done[a] = 0
    progress = 1
    while (progress) {
      progress = 0
      for (a = 1; a <= cnt; a++) {
        if (done[a]) continue
        ok = 1
        for (b = 1; b <= cnt; b++) if (dep[a, b] && !done[b]) { ok = 0; break }
        if (ok) { done[a] = 1; progress = 1 }
      }
    }
    left = ""
    for (a = 1; a <= cnt; a++) if (!done[a]) left = left (left == "" ? "" : ",") ord[a]
    if (left != "") err("E_CYCLE", left)
    if (nerr == 0 && mode == "plan" && l == lane) {
      for (a = 1; a <= cnt; a++) {
        ds = ""
        for (b = 1; b <= cnt; b++) if (dep[a, b]) ds = ds (ds == "" ? "" : ",") ord[b]
        printf "%s\037%s\037%s\n", ord[a], dw[declared[ord[a]]], (ds == "" ? "-" : ds)
      }
    }
    for (a = 1; a <= cnt; a++) delete pos[ord[a]]
  }
  exit (nerr > 0)
}
