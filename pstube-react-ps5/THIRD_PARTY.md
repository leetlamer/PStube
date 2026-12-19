# Third-party software

PS5 React — created by half144 and PS5 React contributors. The original project is at https://github.com/half144/ps5-react and its continuation is at https://github.com/JVK3R/ps5-react. This prototype uses list-windowing code from revision `8ac27130f418f715f6ceeacd4ce028af397dab14`. The GPL, attribution term and notice are in `licenses/PS5-React-*`.

The Embedded React host configuration and reconciler adapter are from https://github.com/JVK3R/embedded-react at revision `cf5dfe4fae966fe21a265acc3dd3b054d245f981`, licensed under Apache 2.0. See `licenses/Embedded-React-*`. The PStube canvas host supplies its platform drawing operations.

React 18.3.1, React Reconciler 0.29.2 and Scheduler 0.23.2 are distributed under the MIT license. The console uses Pacbrew's QuickJS 2026-06-04. The desktop renderer uses the corresponding upstream source from https://bellard.org/quickjs/. esbuild 0.28.2 is a build-time tool. PStube and native playback dependency notices are in `licenses/PStube-THIRD-PARTY.md` and the accompanying license files.

The live SABR protocol implementation follows the format definitions and live-head request in the SmartTube ExoPlayer fork. The PStube C++ transport, response parser and regression tests were written for this prototype. See https://github.com/yuliskov/SmartTube/tree/master/exoplayer-amzn-2.10.6/library/sabr.

Expat parses live DASH manifests. The console build uses the pinned static library supplied with pacbrew v0.40.2. Its MIT notice is in [licenses/Expat.txt](licenses/Expat.txt).

## SmartTube MediaServiceCore

The native request builder, TV configuration reader and player selection adapt [MediaServiceCore](https://github.com/yuliskov/MediaServiceCore/tree/ea0e04ad45427eff455eb1f2eb1323c697be4e6a), pinned by the [SmartTube 32.97 Stable](https://github.com/yuliskov/SmartTube/tree/53cc10240ccbaf03f5ad55f10163be3a9f6b3a09). Copyright (c) 2020-present yuliskov. See the [MIT license](licenses/MediaServiceCore.txt).

`scripts/smarttube_profiles.py` extracts the supported client definitions from AppClient.kt, Constants.kt and DefaultHeaders.kt and checks their relative order against FormatInfoWrapper.kt. The build checks the generated file against the local submodule source. The C++ implementation adapts QueryBuilder.kt, AppInfo.java, TvConfig.java and the V2 VideoInfoApi and VideoInfoService. The resolver follows FormatInfoWrapper’s per-request playback nonce and cache invalidation approach. PStube retains its five supported profiles and account checks. The host tests read the upstream regular and SABR-only player fixtures from 2025-11-10. The archive contains neither these fixtures nor an Android runtime.

## Historical 2.1.1 packaging scripts

The original experimental packaging script uses [LibProsperoPkg](https://github.com/drakmor/LibProsperoPKG/tree/be79990357efa6c1a873ae7443dec6e640172914), copyright 2026 SvenGDK and contributors, under GPL-3.0-or-later. The build tool runs separately on the host. Its sample app, optional right.sprx resource and build tools are excluded from PStube.

## PS5 playback networking for 2.2.0

The PS5 executable statically links [curl 8.24.0](https://curl.se/download/curl-8.24.0.tar.bz2) and [nghttp2 1.71.0](https://github.com/nghttp2/nghttp2/releases/tag/v1.71.0) for HTTP/2 over TLS. See licenses/curl.txt and licenses/nghttp2.txt. The application continues to use the pinned PacBrew OpenSSL, libpsl, zlib and Zstandard libraries. This supersedes earlier curl version notes for this build.

Place the original archives curl-8.24.0.tar.bz2 and nghttp2-1.71.0.tar.gz in the workspace reference/archives directory. Run `bash scripts/build-http2.sh` to verify both SHA-256 digests and build the PS5 static libraries. The PS5 SDK and the native CMake and ELF build tools are required. No console firmware libraries are bundled.
