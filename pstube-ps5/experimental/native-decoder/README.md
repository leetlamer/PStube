# PStube Native — Beta 1.0

This is the current native implementation, based on internal build163. All future
PStube development targets this version in the existing repository.

`payload_probe.cpp` is the entry point; `build.py --https` builds the current native
registered-title application. Historical probe flags, fixture tests and
`package.py` are retained for engineering work; the old probe packager does not
produce the public Beta1.0 installation ZIP.

See the [project README](../../../README.md),
[installation guide](../../../docs/NATIVE_INSTALL.md),
[feature status](../../../docs/NATIVE_FEATURES.md) and
[build guide](../../../docs/BUILDING.md). The public beta uses native VP9 decoding
through PS5 services; FFmpeg supplies demux/audio/JPEG and experimental live AVC.
OnionHEN and websrv are not needed to launch this native application. A compatible
jailbreak/native loading setup and registered title context remain necessary.

The public decoder ABI and native-app tooling come from pinned GPL EVO Player
source. Original notices are retained in `third_party` and the reference tree.
No proprietary console module or official YouTube binary is included.
