# PStube 2.1.0 for PS5

This standalone release uses a native C++ port of SmartTube's MediaServiceCore request builder and client selection. PStube retains its PS React interface, PS5 network transport, segment readers and native VP9 player. No companion computer is needed.

## Installation

Close PStube. Copy the complete `homebrew/PPSA99922` directory from `PStube-2.1.0-PS5.zip` into `/data/homebrew/`, merging with the existing title if present. Open **PStube v.2.1.0** with a compatible native PS5 loader. The title ID and installation directory are unchanged. The loader must expose the installed folder for writing.

## Local data

PStube creates three directories inside `/data/homebrew/PPSA99922/` on launch. It sets and checks mode `0777` on these directories, including existing ones. The app leaves the installation directory and its parent permissions unchanged. Removing a directory itself requires write access to its parent.

| Directory | Contents |
| --- | --- |
| `settings/` | Playback and network preferences, library, account slots and search history |
| `cache/` | Disposable channel images and video metadata |
| `logs/` | The latest launch log in `pstube-v2.1.0.log` |

Close the app before deleting these directories. Clearing settings also removes saved sign-ins. The next launch recreates missing directories. Account and proxy credential files use mode `0600`. Anyone with access to the shared directories can still remove or replace entries.

Earlier releases stored data directly under `/data`. This version leaves those files untouched and reuses any settings already inside the app folder. Pair again or, with the app closed, copy your existing `pstube-react-native-library.json`, `pstube-react-native-network.json`, `pstube-react-ps5-account.json*` and optional `pstube-ps5-oauth.json` into the new `settings/` directory. Preserve private file permissions. Leave old caches behind.

## Playback

Triangle opens Search. If you report a playback problem, please mention whether you used Guest or a linked account. Review launch logs for private information before sharing.

The resolver uses the SmartTube TV page and living-room configuration, reads the published player timestamp, and requests formats using supported SmartTube clients. Guest selection can use TV, visionOS, older TV, Safari and iOS. Signed-in playback checks the two TV clients first. If they request a reload or update, or provide no compatible media, the resolver can request public formats using the separate Guest session. That request contains no account token, cookies, linked playlist ID or account visitor data. Account actions and history remain tied to the signed-in TV session. A sign-in, age or verification prompt stops the lookup. The build supports direct compatible files, segmented on-demand feeds and supported live manifests. It does not implement SmartTube's complete Android runtime, JavaScript signature processing or proof-of-origin service. Some videos may remain unavailable.

## Local development

Run these commands from `pstube-react-ps5/` on the configured macOS build machine.

- `sh scripts/test-smarttube.sh` checks generated profiles, app storage and the native resolver against two SmartTube fixtures.
- `sh scripts/test-host.sh` runs the UI and QuickJS renderer tests.
- `python3 scripts/test-player.py` checks navigation, accounts, browsing, adaptive streams and decoding.
- `python3 scripts/build.py` builds the title and preserves the matching ELF and manifest under `build/release-2.1.0/`.
- `python3 scripts/package.py` checks the executable, stages the five title files, verifies the archive and writes a SHA-256 receipt in `dist/`.

The build uses the existing PS5 SDK, FFmpeg, Pacbrew and the pinned sources in the workspace's `reference/` directory. See [third-party notices](THIRD_PARTY.md) and [console tests](docs/CONSOLE_TEST.md).
