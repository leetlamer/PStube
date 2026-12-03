# 0.21 test artifacts

`PStube-PS5-Native-Probe-v0.21.zip` is a data-only launcher diagnostic. Extract its
`PStube-Native-Probe` folder under `/data/homebrew/` and launch `eboot.elf` with the
existing websrv launcher. It reports the registered-runtime requirement and exits;
it deliberately does not enter decoder/GPU calls in the borrowed payload process.
It does not replace PStube beta0.20, register a title or enable hardware playback.
Its log is `/data/pstube-native-v021.log`.

`PStube-PS5-Native-v0.21-registered-candidate.zip` contains the separate, locally
built native-title allocation/picture candidate. It is deployed as isolated title PPSA99921 with owner-authorized normal registration
metadata. ShadowMount registration succeeded; decoder pictures are now console verified for AVC720 and VP9 1080/1440/2160.
Launch from PS5 Home/Game Library: launching through the websrv controller failed
with a Device busy mount error while the borrowed launcher context was active.
Do not rename its `eboot.bin` to `eboot.elf` or use the websrv payload launcher.

The registered candidate's local fixtures are synthetic AVC and VP9, not downloaded
video content. It validates returned decoder pictures and records metrics; it does
not yet display video or provide the full PStube UI. The bounded picture/teardown milestone passed at all four fixture sizes. The next
milestone is sustained decoding and video presentation; realtime FPS is unverified. It uses no software decoding fallback.

Build commands:

```sh
python3 pstube-ps5/experimental/native-decoder/build-payload.py
python3 pstube-ps5/experimental/native-decoder/build.py
python3 pstube-ps5/experimental/native-decoder/package.py
python3 pstube-ps5/experimental/native-decoder/package.py --registered-candidate
```

Read `docs/NATIVE_V021_TEST_RESULTS.md` for the failed borrowed-context test and the
corrective guard. Native tool/header provenance and licenses are preserved under
`reference/` and `third_party/`. No Sony binaries/SDK files are included in the probe.
