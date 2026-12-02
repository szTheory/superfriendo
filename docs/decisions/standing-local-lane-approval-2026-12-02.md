status: confirmed
decision: standing-local-lane-windows-through-milestone
owner_reply_date: 2026-12-02
owner_reply: yes stop bothering me with this micro ceremony just do it all follow ur recs drive us to end of milestone gsd-autonomous
owner_reply_attribution: owner-direct
scope: local required-lane and owner-local-lane runs on candidate commits of main until the Phases 6-7 milestone closes

# Standing approval for local lane windows (2026-12-02)

The owner replied with the words above after being asked for per-hash approvals of
local lane runs. That is read as approval to run the local required lane and the
local owner-local lane on any candidate commit of `main` without a per-hash yes, until
Phases 6 and 7 close.

Not covered: hosted runs, throughput windows (`scripts/phase4-runtime.sh` run modes),
pushing tags or releases, enabling Actions, any change to libfuturo or sibling repos,
and G6, G7, G10, G11, which stay open. Each lane run still records its candidate hash
and result in its evidence log.
