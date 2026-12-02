# Phase 8 evidence digest (2026-12-02)

Small, text-only extracts of two git-ignored local evidence sets, so the audit trail can be checked from the repository.
The original logs and any binaries are not committed (`build/` is git-ignored; retention is not guaranteed after a canonical
output cleanup). Scope: local, model-level; the WASM window is a determinism control only, not a browser or hardware claim.
Absolute local paths are removed. Hashes below are of the original files on the owner's machine.

## 1. Scheduled lane, retained passing log (`build/evidence/scheduled-lane/d03540f-pass.log`)

- log sha256: `fcba933402dd80ac2d770538a2f060f69d240b2b76cdf946b0b48a9aa4c145c1` (72 lines)
- candidate head d03540f, tree 6c7b2f728a6b7e5e, worktree clean, run 20261202T051114Z-7229, lane=scheduled
- load average 8.58 at start, 9.95 at end; wall 410.72 s (user 248.07, sys 416.05)

Key lines (rows that ran; the log's `NOT RUN BY THIS COMMAND` lines for other lanes are omitted):

```
PASS gitleaks-advisory 1s
PASS ssts65816-upstream-pin 14s
PASS cpu-vectors-full 83s
PASS seed-sweep-wide 396s
PASS wasm-digest 24s
PASS package-manifest 12s
PASS installed-runner 10s
PASS ci-workflow 13s
PASS cc65-pin 2s
PASS scenario-expected 0s
PASS ssts-spc700-upstream-pin 3s
PASS spc700-vectors-full 137s
SLOWEST: seed-sweep-wide 396s, spc700-vectors-full 137s, cpu-vectors-full 83s, wasm-digest 24s, ssts65816-upstream-pin 14s
CHECK RESULT: PASS (12/12 required, 8 controls, lane=scheduled) run=20261202T051114Z-7229
```

`spc700-vectors-full` (256,000 pinned spc700 tests against `c/apu/spc700.c`) took 137 s inside the lane (41 s alone) and passed.

## 2. WASM window, consumed once on 3c063a6 (`build/evidence/phase08-window.log`)

- log sha256: `d180de18a8d0d507ebf4eae75bd56920ce6a7c3063100b0b460daf6fe1764bc5` (24 lines)
- `evidence.tsv` sha256: `c70744d9d1504120a97c4e771b02413b8b5a1a6c0d4de8b6b79c63f4e3524a8f`
- command: `/bin/bash checks/wasm-replay.sh --scenario-selftest`, wall 25.22 s (16.04 user, 7.90 system)
- authority: `docs/decisions/phase8-9-owner-batch-2026-12-02.md`

Key log lines:

```
PASS native and WASI packages completed the same semantic scenario replay
PASS progress, video, audio and descriptor evidence match byte for byte
CLAIM determinism-control-only; hardware_accuracy=model-not-qualified; browser=not-tested
CONTROL same-output-directory collision refused before replay
CONTROL scenario ROM without or with a wrong workload hash refused package.fixture-content
CONTROL concurrent native invocations produced separate, complete matching evidence
CONTROL unchanged clean pair accepted
CONTROL wasm.stream-hash rejected
CONTROL wasm.digest-mismatch rejected
CONTROL wasm.workload-mismatch rejected
CONTROL wasm.profile-mismatch rejected
CONTROL wasm.stream-missing rejected
CONTROL wasm.completion-missing rejected
CONTROL wasm.output-inventory rejected
CONTROL interrupted staging file cannot qualify as complete output
CONTROL wasm.resume-refused incomplete run directories are never resumed
CONTROL wasm.runtime-missing rejected
CONTROL wasm.module-missing rejected
CONTROL Wasmtime trap exited nonzero with a trap diagnostic
RUN-05=verified determinism_control_only
LIMIT no full lane, throughput, hosted CI, browser or hardware-accuracy claim
wall: 25.220 s total (time(1) line)
```

Evidence record fields (paths and host tool locations omitted):

```
format=xkq-cross-target-evidence-v1
source_commit=3c063a695f83d3c610f307d4ad124f56836736bb
source_tree_sha256=5a261b56bc57181954f8126900cb1c66d968a437d101d8414b378d92c95cf71c
harness_tree_sha256=5a261b56bc57181954f8126900cb1c66d968a437d101d8414b378d92c95cf71c
native_target=Darwin-arm64
native_compiler=AppleClang-21.0.0.21000101
native_compiler_sha256=b8763cf250e607a778bb4603cecb5b90338814d0a3dfcba0d57b1de242f610e9
wasi_target=WASI-wasm32
wasi_compiler=Clang-20.1.8
wasi_compiler_sha256=e7c2740fe6f959400a6e1451b342a3134c62cee059ced2eef379ddc4e29b2bdb
wasmtime_version=wasmtime 50.0.1 (c307ec81d 2026-10-29)
wasmtime_sha256=1b9b932ce18794021e6573fc0f7c948eec4b6bc3c0ef8a73a8a4df1adad86666
fuel_limit=1000000000
guest_timeout=30s
wasm_memory_limit_bytes=67108864
row_timeout_seconds=150
workload_content_sha256=c1de745f0cff8fe96572b0f285ad398febe30ca6d58062396d30fcde59e0dc03
recording_sha256=9e177e790b61c3b90c5211b3abe84c59aac622affb9c1934d8a1645fdd74dd0b
expectation_sha256=73d7ac0f7221ed6c309cdb1aa51debbaf652d288372555e4f37aab7800f2ac4d
profile=s0-ntsc-lorom
profile_record_sha256=3f445aa54f396bc9ae544376d7ec488d5edc167827c2ef5b47f7fa4a7beb5a17
seed=0123456789abcdef
time_unit=master-clock
requested_end=990000
native_package_manifest_sha256=847962214e20f1017e4efa523b3fbb14523c45bc9acb93863f81a3bd829bdf73
wasi_package_manifest_sha256=a744eba85949b5f873c64b6d1193c41eaedc71c5556a1780e0370d43fd606ddb
native_run_manifest_sha256=26f591b90224ccecf052f80ab9323055a0341ceca80901d4e3b2db073b71f532
wasi_run_manifest_sha256=3563dcf774cb3b908983513e0f0f551cd8d8d6eabb15ed4ba8ab408b0853de76
native_runner_sha256=fdaef70a62b8895b7a3121f30d5f079abf6ba9f8d9802f49a4c411641cde0718
wasi_module_sha256=df1b6471eea62d12a304d1cfba8e6f60daeb79717e1d08ce0505d3bfc74ad409
native_exit_status=0
wasi_exit_status=0
replay_digest.progress=98c901e53a28b4a23c6e89b1d0442fd1c371517498870a67eae7415f8b504358
replay_digest.video=cadec159089e2b4cfa4cd46a21895216f08f489c9b945b6679ca3a2e96dde92f
replay_digest.audio=94e1385db257f55b5be3406027447d5e17570a597677378bbbb5eab8294f1c5e
native.progress.tsv.sha256=ebc6dcbcf4b6191801e44813e801e3768e66c9add576fe100a7cffc6af357a28
wasi.progress.tsv.sha256=ebc6dcbcf4b6191801e44813e801e3768e66c9add576fe100a7cffc6af357a28
native.video.raw.sha256=6e26deee9b24f6969e1c24b38779c94f1c9922bfc197541efbb8d71b344281b2
wasi.video.raw.sha256=6e26deee9b24f6969e1c24b38779c94f1c9922bfc197541efbb8d71b344281b2
native.audio.s16le.sha256=fa02f8ba889e76fa61c416148e7cc6394b2f4e50355b44504d6248131b0182ba
wasi.audio.s16le.sha256=fa02f8ba889e76fa61c416148e7cc6394b2f4e50355b44504d6248131b0182ba
native.streams.tsv.sha256=4680144a886b3f09215c591c3bc2f3f9fcd588d17c9f02f57d1b9e24dcb605a2
wasi.streams.tsv.sha256=4680144a886b3f09215c591c3bc2f3f9fcd588d17c9f02f57d1b9e24dcb605a2
```
