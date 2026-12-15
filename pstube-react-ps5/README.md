# PStube 2.1.1 for PS5

This standalone PS5 app uses a native C++ port of SmartTube's MediaServiceCore request builder and client selection. PStube retains its PS React interface, PS5 network transport, segment readers and native VP9 player. No companion computer is needed.

## Installation

**Upgrading from 2.1.0?** The new PS5 title ID is `PTUB50001`. Your PS5 may show a new tile. Close PStube and check the title name in `/data/homebrew/PPSA99922/sce_sys/param.json` before moving anything. [Snes9x PS5](https://github.com/MisterTemaki/snes9xPS5) also uses that old folder. Leave it alone if it belongs to Snes9x or you are unsure.

If the old folder belongs to PStube, back up its `settings/` folder. For a ZIP upgrade, rename the old PStube folder to `PStube` before merging the new files. If both folders already exist, back up both and keep the settings you want. For a PKG upgrade, copy just your PStube settings into `/data/homebrew/PStube/settings/` and keep the old PStube app backup outside the folders your loader scans.

### ZIP installation

Extract `PStube-2.1.1-PS5.zip` and copy the included `homebrew/PStube` folder into `/data/homebrew/`. Merge with the existing folder and replace the app files. Check that the executable is at `/data/homebrew/PStube/eboot.bin`. Open **PStube v.2.1.1** with a compatible native PS5 homebrew loader. Keep the folder name exactly as shown.

### Optional PS5 homebrew PKG

Use the ZIP or the PKG, one at a time. Both have the same title ID. The [updated 2.1.1 PKG](https://github.com/leetlamer/PStube/releases/download/v2.1.1/PStube-2.1.1-PS5.pkg) installed and launched successfully on PS5. It needs a compatible PS5 homebrew package installer and a writable `/data/homebrew/` directory. If the original package gave you `CE-100096-6`, download the replacement and check it against `SHA256SUMS` on the release page. Back up your settings before changing installation methods.

## Local data

PStube creates three directories inside `/data/homebrew/PStube/` on launch. It sets and checks mode `0777` on these directories, including existing ones. A PKG install can create the missing `PStube` folder with mode `0777`. Existing app folder and parent permissions stay unchanged. Removing a directory itself requires write access to its parent.

| Directory | Contents |
| --- | --- |
| `settings/` | Playback and network preferences, library, account slots and search history |
| `cache/` | Disposable channel images and video metadata |
| `logs/` | The latest launch log in `pstube-v2.1.1.log` |

Close the app before deleting these directories. Clearing settings also removes saved sign-ins. The next launch recreates missing directories. Account and proxy credential files use mode `0600`. Anyone with access to the shared directories can still remove or replace entries.

Releases before 2.1.0 stored data directly under `/data`. This version leaves those files untouched and reuses any settings already inside the app folder. Pair again or, with the app closed, copy your existing `pstube-react-native-library.json`, `pstube-react-native-network.json`, `pstube-react-ps5-account.json*` and optional `pstube-ps5-oauth.json` into the new `settings/` directory. Preserve private file permissions. Leave old caches behind.

## Playback

While watching an on-demand video, use Left or Right for 10-second steps and L2 or R2 for larger jumps. Release the controls to start a three-second countdown. Adjusting the time restarts the countdown. Press Cross to seek immediately or Circle to cancel.

Triangle opens Search. If you report a playback problem, please mention whether you used Guest or a linked account. Review launch logs for private information before sharing.

The resolver uses the SmartTube TV page and living-room configuration, reads the published player timestamp, and requests formats using supported SmartTube clients. Guest selection can use TV, visionOS, older TV, Safari and iOS. Signed-in playback checks the two TV clients first. If they request a reload or update, or provide no compatible media, the resolver can request public formats using the separate Guest session. That request contains no account token, cookies, linked playlist ID or account visitor data. Account actions and history remain tied to the signed-in TV session. A sign-in, age or verification prompt stops the lookup. The build supports direct compatible files, segmented on-demand feeds and supported live manifests. It does not implement SmartTube's complete Android runtime, JavaScript signature processing or proof-of-origin service. Some videos may remain unavailable.

## Local development

Run these commands from `pstube-react-ps5/` on the configured macOS build machine.

- `sh scripts/test-smarttube.sh` checks generated profiles, app storage and the native resolver against two SmartTube fixtures.
- `sh scripts/test-host.sh` runs the UI and QuickJS renderer tests.
- `python3 scripts/test-player.py` checks navigation, accounts, browsing, adaptive streams and decoding.
- `python3 scripts/build.py` builds the title and preserves the matching ELF and manifest under `build/release-2.1.1/`.
- `python3 scripts/package.py` checks the executable, stages the five title files, verifies the archive and writes a SHA-256 receipt in `dist/`.

The build uses the existing PS5 SDK, FFmpeg, Pacbrew and the pinned sources in the workspace's `reference/` directory. See [third-party notices](THIRD_PARTY.md).
