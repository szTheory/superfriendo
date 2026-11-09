# scripts/lib/reconcile.awk - inventory vs results reconciliation (D-10).
# Usage: awk -v lane=L -v run_id=R -v inv=INVENTORY -v res=RESULTS -v chk=CHECKSLIST -f reconcile.awk
# INVENTORY: TAB separated, header row, '#' comments. RESULTS: results.tsv (run_id id ...).
# CHECKSLIST: one top-level checks/*.sh basename per line.
# Prints "RECONCILE REASON ID" lines (the caller sorts them under LC_ALL=C):
#   E_MISSING   a lane id has no record, or the lane has no rows at all (id lane=NAME)
#   E_DUPLICATE an inventory id listed twice, or an id with two records
#   E_UNLISTED  a record whose id is not a row of the lane
#   E_STALE     a record whose run_id is not this run's
#   E_ORPHAN    a checks/*.sh no row's cmd or control_cmd references
# Everything runs in BEGIN and reads its files with getline, so an empty file cannot
# shift file indexes.

function note_refs(s,    n, t, i, b) {
  n = split(s, t, /[ \t]+/)
  for (i = 1; i <= n; i++) {
    if (t[i] ~ /(^|\/)checks\/[^\/]+\.sh$/) {
      b = t[i]
      sub(/^.*\//, "", b)
      ref[b] = 1
    }
  }
}

BEGIN {
  FS = "\t"
  while ((getline line < inv) > 0) {
    if (line ~ /^#/ || line ~ /^[ \t]*$/) continue
    n = split(line, f, "\t")
    if (f[1] == "id" && f[2] == "lane") continue
    invcount[f[1]]++
    if (f[2] == lane) { laneid[f[1]] = 1; nlane++ }
    note_refs(f[4])
    note_refs(f[6])
  }
  close(inv)

  while ((getline line < res) > 0) {
    if (line ~ /^RUN-COMPLETE/ || line ~ /^[ \t]*$/) continue
    split(line, f, "\t")
    if (f[1] != run_id) { print "RECONCILE E_STALE " f[2]; continue }
    reccount[f[2]]++
  }
  close(res)

  if (nlane == 0) print "RECONCILE E_MISSING lane=" lane
  for (id in invcount) if (invcount[id] > 1) print "RECONCILE E_DUPLICATE " id
  for (id in laneid) if (!(id in reccount)) print "RECONCILE E_MISSING " id
  for (id in reccount) {
    if (!(id in laneid)) print "RECONCILE E_UNLISTED " id
    else if (reccount[id] > 1) print "RECONCILE E_DUPLICATE " id
  }

  while ((getline line < chk) > 0) {
    if (line == "") continue
    if (!(line in ref)) print "RECONCILE E_ORPHAN " line
  }
  close(chk)
}
