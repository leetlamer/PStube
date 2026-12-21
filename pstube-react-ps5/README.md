# PStube 2.3.0 for PS5

This standalone PS5 app uses a native C++ port of SmartTube's MediaServiceCore request builder and client selection. PStube retains its PS React interface, PS5 network transport, segment readers and native VP9 player. No companion computer is needed.

## What’s new in 2.3.0

- Improved playback performance and stability.
- Improved recovery when YouTube returns a 403 error during playback or after a long seek.
- Corrected chapter text and formatting in the playback controls.
- Refined seeking so holding a direction gradually speeds up the preview.
- Updated the interface with a loading spinner and a confirmation prompt when you press Back twice.
- Added a **Sponsor** button to the left menu with a QR code for GitHub Sponsors.

## Installation

The ZIP and PKG share title ID `PTUB50001` with 2.2.0. Use one installation method at a time. Close PStube and back up `/data/homebrew/PStube/settings/` before upgrading or switching installation methods.

**Upgrading from 2.1.0?** The new PS5 title ID is `PTUB50001`. Your PS5 may show a new tile. Close PStube and check the title name in `/data/homebrew/PPSA99922/sce_sys/param.json` before moving anything. [Snes9x PS5](https://github.com/MisterTemaki/snes9xPS5) also uses that old folder. Leave it alone if it belongs to Snes9x or you are unsure.

If the old folder belongs to PStube, back up its `settings/` folder. For a ZIP upgrade, rename the old PStube folder to `PStube` before merging the new files. If both folders already exist, back up both and keep the settings you want. For a PKG upgrade, copy just your PStube settings into `/data/homebrew/PStube/settings/` and keep the old PStube app backup outside the folders your loader scans.

### ZIP installation

Extract `PStube-2.3.0-PS5.zip` and copy the included `homebrew/PStube` folder into `/data/homebrew/`. Merge with the existing folder and replace the app files. Check that the executable is at `/data/homebrew/PStube/eboot.bin`. Open **PStube v.2.3.0** with a compatible native PS5 homebrew loader. Keep the folder name exactly as shown.

### PKG installation

Use a compatible PS5 homebrew package installer for `PStube-2.3.0-PS5.pkg`. Keep `/data/homebrew/` writable so PStube can save your settings, cache and logs. If you are switching from the ZIP, move the old app outside the folders your loader scans after backing up your settings.

## Local data

PStube creates three directories inside `/data/homebrew/PStube/` on launch. It sets and checks mode `0777` on these directories, including existing ones. A PKG install can create the missing `PStube` folder with mode `0777`. Existing app folder and parent permissions stay unchanged. Removing a directory itself requires write access to its parent.

| Directory | Contents |
| --- | --- |
| `settings/` | Playback and network preferences, library, account slots and search history |
| `cache/` | Disposable channel images and video metadata |
| `logs/` | Current and previous sessions in `pstube-v2.3.0.log` and `pstube-v2.3.0.previous.log`, with `pstube-v2.3.0.fallback.log` if rotation fails |

In **Settings → Storage**, choose **Clear cache** to remove saved images and in-memory seek previews or **Clear metadata** to remove cached video details and ratings. Press Cross to select, then Triangle to confirm or Circle to cancel. Both options keep accounts, history, favourites, settings and logs. Pictures and details reload as needed.

Close the app before deleting these directories manually. Clearing settings also removes saved sign-ins. The next launch recreates missing directories. Account and proxy credential files use mode `0600`. Anyone with access to the shared directories can still remove or replace entries.

Releases before 2.1.0 stored data directly under `/data`. This version leaves those files untouched and reuses any settings already inside the app folder. Pair again or, with the app closed, copy your existing `pstube-react-native-library.json`, `pstube-react-native-network.json`, `pstube-react-ps5-account.json*` and optional `pstube-ps5-oauth.json` into the new `settings/` directory. Preserve private file permissions. Leave old caches behind.

## Remote and controller

While browsing, press Back or Circle twice within 1.5 seconds to open **Do you want to exit PStube?** The prompt starts on **No**. Press Left to choose **Yes**, then OK or Cross to exit. Back dismisses the prompt.

Select **Sponsor** at the bottom of the left menu to see the QR code for [leetlamer on GitHub Sponsors](https://github.com/sponsors/leetlamer). Scan it with your phone. Select **Back** or press Back on the remote to return to the same menu.

## Playback

On the timeline, tap Left or Right for 10-second steps or L2 or R2 for 30-second steps. Hold to gradually speed up. Changing direction resets the speed. Release the controls to start a three-second countdown. Adjusting the time restarts the countdown. Press OK or Cross to seek immediately or Back or Circle to cancel.

For faster starts, PStube requests SponsorBlock data while it loads the video details and opening seek preview. The home screen displays cached thumbnails first within each group of eight cards.

While a video opens, a rotating ring appears in the centre of the screen. It also appears during restarts that take longer than half a second.

On a refused media request, PStube can reload the video and audio together, keeping the current viewing mode and the last displayed position or requested seek. An immediate startup failure can use the next supported player profile. A later failure can use fresh stream information prepared while buffered pictures are still playing. One reload is available per interruption, with another allowed after a minute of actual playback and a limit of three per selection. Automatic quality may also try a lower video track if the replacement video is refused immediately. A verification request or refusal of all compatible streams can still stop playback.

Triangle opens Search. If you report a playback problem, please mention whether you used Guest or a linked account. Review launch logs for private information before sharing.

The resolver uses the SmartTube TV page and living-room configuration, reads the published player timestamp, and requests formats using supported SmartTube clients. Guest selection can use TV, visionOS, older TV, Safari and iOS. Signed-in playback checks the two TV clients first. If they request a reload or update, or provide no compatible media, the resolver can request public formats using the separate Guest session. That request contains no account token, cookies, linked playlist ID or account visitor data. Account actions and history remain tied to the signed-in TV session. A sign-in, age or verification prompt stops the lookup. The build supports direct compatible files, segmented on-demand feeds and supported live manifests. It does not implement SmartTube's complete Android runtime, JavaScript signature processing or proof-of-origin service. Some videos may remain unavailable.

## Local development

Run these commands from `pstube-react-ps5/` on the configured macOS build machine.

- `sh scripts/test-smarttube.sh` checks generated profiles, app storage and the native resolver against two SmartTube fixtures.
- `sh scripts/test-host.sh` runs the UI and QuickJS renderer tests.
- `python3 scripts/test-player.py` checks navigation, accounts, browsing, adaptive streams and decoding.
- `python3 scripts/build.py` builds the title and preserves the matching ELF and manifest under `build/release-2.3.0/`.
- `python3 scripts/package.py` checks the executable, stages the five title files, verifies the archive and writes a SHA-256 receipt in `dist/`.

The build uses the existing PS5 SDK, FFmpeg, Pacbrew and the pinned sources in the workspace's `reference/` directory. See [third-party notices](THIRD_PARTY.md).

## Playback network engine

Under Settings → Network, select Playback network engine with Left or Right, then choose Save and apply. The setting applies to new direct on-demand video and audio requests. Sign-in, catalog, live and segmented streams keep their existing protocol selection. Test connection checks basic connectivity. The playback log shows which protocol the media server selected.

- Standard uses HTTP/1.1 and is the default for existing and new installs.
- HTTP/2 preferred negotiates HTTP/2 over TLS when available. It can return to HTTP/1.1 on negotiation or HTTP/2 protocol failure.
- Compatibility uses HTTP/1.1 with 2 MiB requests above 1440p, down from 4 MiB. This can increase the number of requests.
