# PStube native decoder test milestone 0.21

Development probe, separate from working beta0.20. No GitHub publication or native
title installation has been performed. The current owner constraint permits console
file changes only under `/data`; normal native-title registration needs clarification.

Read [TESTING.md](TESTING.md) and the [console results](../../docs/NATIVE_V021_TEST_RESULTS.md).

## Current targets

- `build-payload.py` compiles the guarded websrv diagnostic. It writes a `/data`
  log, displays a notification and returns. No AGC or decoder calls are compiled in.
  This guard completed on the console after the initial borrowed-context query hung.
- `build.py` compiles `payload_probe.cpp` with `PSTUBE_REGISTERED_TITLE`, native CRT,
  real system-module imports, and deterministic clean-room runtime. This candidate
  includes allocation and known-frame decoding; it has not been run on the console.
- `package.py` creates the guarded data-only diagnostic ZIP.
- `package.py --registered-candidate` prepares a local native-title ZIP. It does not
  upload/register anything. It uses the read-only title collision proof for PPSA99921.
- `main.cpp` is the historical query-only preparation source, no longer built.
- `control.cpp` is an unused title-launch controller preparation; not deployed.

The registered candidate checks a real user session, creates one queue/decoder at a
time, and tests synthetic AVC720 then VP9 at1080/1440/2160. It validates returned
NV12 dimensions/stride/pointer bounds and logs luma samples. It has no software
fallback, video presentation or network playback. Actual GPU initialization, native
context, allocation, picture output and teardown all remain console gates.

`native_contract.h` checks public ABI sizes/offsets and bounded VP9 packet splitting.
`decoder_session.h` owns the allocation/queue/decoder lifecycle, checks service
returns, rolls back partial startup, and retains memory when teardown fails.
`contract_test.cpp` and `session_test.cpp` provide host UBSan coverage; these cannot
prove console compatibility or decoder performance.

## Provenance

Public EVO Player source is pinned at
`08bcab5de76cb7507ecc0bc3e1d4bca9bea13788` under workspace `reference/`.
The unchanged public decoder ABI header, GPL license and copyright/project notices
are in `third_party/`. BlackBearReloaded's native-app tooling and the clean-room
runtime generator are used directly from the pinned reference tree with their
original notices. New PStube probe/build/contract code is GPL-3.0-or-later.
No proprietary module, Sony SDK or official application binary is distributed.

## Next gate

Keep beta0.20 intact. Do not retry AGC/decoder service entry in the borrowed payload
context: the console emitted an FS-table-offset error and hung. After resolving
normal registration scope, test the isolated registered title, allocation and local
pictures before integrating full playback, audio/buffers, GPU NV12 conversion and
long1440p/2160p runs. AV1 stays software; HDR is a separate pipeline and is disabled.
