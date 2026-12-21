# PStube changelog

## 2.3.0

- Improved playback performance and stability.
- Improved recovery when YouTube returns a 403 error during playback or after a long seek.
- Corrected chapter text and formatting in the playback controls.
- Refined seeking so holding a direction gradually speeds up the preview.
- Updated the interface with a loading spinner and a confirmation prompt when you press Back twice.
- Added a **Sponsor** button to the left menu with a QR code for GitHub Sponsors.

## 2.2.0

- Stability and performance fixes for video playback, seeking and transitions between videos.
- Added **Clear cache** and **Clear metadata** under **Settings → Storage**. You can clear either one without losing your accounts, favourites, history or settings.

## 2.1.1

- Fixed an issue that could stop a video and incorrectly suggest lowering the resolution.
- Fixed an out-of-memory error that could prevent audio from starting or interrupt playback.
- Improved seeking. You now have three seconds after your last adjustment to choose a time. Press Cross to jump immediately or Circle to cancel.
- Renamed the app folder from `PPSA99922` to `PStube`.

**New title ID — `PTUB50001`.** The old ID is also used by [Snes9x PS5](https://github.com/MisterTemaki/snes9xPS5). Before upgrading, check that `PPSA99922` belongs to PStube. Leave any Snes9x folder untouched. [Follow the upgrade guide](https://github.com/leetlamer/PStube/blob/main/docs/NATIVE_INSTALL.md) to keep your settings.

**PKG update** — The replacement `PStube-2.1.1-PS5.pkg` installed and launched successfully on PS5. If you saw `CE-100096-6` with the original package, download the PKG again. The ZIP is unchanged. Use only one install method at a time because both use the same title ID.

## 2.1.0

- Fixed an issue that caused PStube to repeatedly ask you to verify your login.
- Moved the cache and metadata inside the PStube app folder. If you have trouble deleting the old `pstube-react-native-icons` and `pstube-react-metadata` folders from your homebrew setup, launch `PS5Upload.elf` from Payload Manager to run PS5Upload Minion. Set permissions on **only those two old folders** to `777`, then delete them. Sorry about that!

## 2.0.0

PS React browsing interface, keyboard and per-account search history, UHD live improvements, menu clock, portrait Shorts and channel ordering. [Full release notes](docs/RELEASE_2.0.0.md).

## 1.2.0

- **Move to the next or previous video.** Next opens the next playable thumbnail in the list you came from. Previous restarts the video you are watching. Press it again within ten seconds of the picture returning to open the preceding video. On a live stream, Previous goes directly to the preceding video. The timeline and L2/R2 still let you seek within a video.
- **Choose how much to buffer.** Open Settings → Playback → Video buffer. Low, Medium, High and Highest aim to load 5, 30, 50 or 100 seconds ahead for regular videos. Medium is the default. Your choice applies to the next video and is saved across restarts. Actual read-ahead depends on the stream and connection.
- **See what is ready to play.** The red part of the timeline shows what you have played. The pale blue part shows how much video has already downloaded ahead of you.
- **Browse all your subscriptions more easily.** Fixed a cutoff that could stop the channel list after 96 entries. Names now appear as they arrive and nearby avatars load first. Highlight a channel briefly to see its videos, then press Right to browse them.
- **Fewer brief sound dropouts and repeated 4K pauses.** PStube keeps more audio ready to cover short delivery delays. When a 4K stream stalls several times, it can collect more video before resuming. Three playback runs on the test console, including 4K60, recorded zero audio underruns and zero video rebuffer events with the updated buffering.
- **Less waiting while browsing.** Thumbnail loading prioritizes the visible cards and does less work in the background. Returning from playback also avoids an extra screen copy.

## 1.1.0 · 6 December 2026

- **Watch in 4K and HDR.** On a compatible TV, regular videos can now display at up to 4K and 60 frames per second. Turn HDR on or off in the player for supported 1440p and 4K HDR10 videos. Stats shows the source picture size and what the PS5 is sending to the TV.
- **Pick up on another device.** When you watch a regular video while signed in, PStube saves it to your YouTube account history. You can find it later on your phone, tablet or TV. Cross-device history was confirmed in the release test.
- **Use the controls during playback.** Opening the controls or Stats costs less time per frame, especially in 4K. Controls felt more responsive in console testing.
- **Start, seek and change quality more reliably.** PStube buffers video and audio ahead, handles larger 4K frames and can retry temporary connection failures. Seek previews can load when you move beyond the pictures already downloaded.
- **Read comments while watching.** Open Comments to read alongside the video, with clearer text, line wrapping and support for common emoji. Comments are read-only. The channel button shows its picture when available.
- **Browse with fewer waits.** PStube gives nearby thumbnails priority and remembers downloaded pictures, channel icons and video details. Lists scroll more smoothly and use a more readable font.
- **Use a compatible TV remote.** With HDMI Device Link enabled, supported remotes can navigate the app and control playback. Choose **Quit PStube** from the side menu to exit. Available buttons depend on the TV.
- **Watch clearer live broadcasts.** Live playback can select better streams than the previous 720p release. The highest live source seen in release testing was **1080p**. Higher-resolution live playback remains unconfirmed.


Built from the owner-approved V171 native app. OnionHEN and websrv are no longer
needed to launch it: use the PS5 home-screen entry with a compatible jailbreak and
native loader such as ShadowMount.

## New since Native Beta 1.0

- Live broadcasts now play, with corrected audio/video timing and stronger buffer handling.
- Like, Dislike and Subscribe work while the video keeps playing.
- Topic rows show their names instead of repeating “Featured videos”.
- Channel browsing checks for current live broadcasts and puts detected live cards first.
- Hold Up/Down for faster channel and thumbnail scrolling.
- Loaded thumbnails stay cached while browsing back through a section.
- Red bars on thumbnails show how much of a video has been watched.
- Choose Play next, Loop or Stop at end directly in playback controls; Play next is the default.
- View video information and technical stats in side panels, and chapter marks in the seek bar.
- App-only DNS/proxy settings and connection recovery are available.

## Included

Native VP9 playback of 1080p/2K/4K sources where available, up to 60fps; Google code/QR
sign-in and saved accounts; subscriptions, history, liked videos and playlists;
search, categories and Shorts; seeking with previews and trigger controls; captions;
optional SponsorBlock, DeArrow and frame-rate timing corrections. No PC server needed.

## Choose your download

- **PStube-Native-1.0.0-Full.zip** — new native installation.
- **PStube-Native-1.0.0-Update.zip** — existing registered PPSA99921 installation; replace only eboot.bin.
- **PStube-Native-1.0.0-Source-Relink.tar.gz** — matching source and relinking material.
- **SHA256SUMS** — file checksums.

Close the app before updating and preserve your saved account/settings files.
See the repository installation guide for registration and file layout.

## Compatibility

Tested on PS5 Pro firmware 13.00. A compatible jailbroken console/native loader is
required; this is not for an unmodified retail console. Screen output remains
1080p SDR, with higher-resolution sources scaled to fit. Live is capped at 720p30.
HDR, AV1, native 4K HDMI output and HDMI refresh switching are not implemented.
Stream availability, metadata and previews depend on YouTube; network errors can
still interrupt playback. Other console/loader combinations need validation.

Internal executable/log version remains V171. The owner confirmed the release build
working; host regressions, SELF integrity and installed executable segment checks
passed. No account files or console logs are included.


---

# Native Beta 1.0 — 2026-12-03

Native build163 becomes the public development baseline. Uses the PS5 native VP9
decoder service and home-screen title launch. OnionHEN/websrv launch is no longer
required; a compatible jailbreak/native loader is still necessary. Rebuilt player,
seek previews, account actions, portrait fit, continuation loading and channel icon
cache. Experimental live loading keeps a bounded live edge. See README and native
installation/feature guides for limits and differences from beta0.20.

---

# Changelog

## 0.20 — 2026-11-14

- Keep playback controls responsive during video reads and audio-start/pacing waits; cancel remaining adaptive audio before joining.
- Clear transitions with an animated spinner and restore clean paused frames before overlays.
- Populate visible-card metadata without selection; clip icons to prevent sidebar overlap.
- Restore four-column Subscriptions, History and Liked Videos.
- Add optional storyboard seek previews and accelerated L2/R2 seek selection.
- Preserve known creator names when upstream returns a generic Channel label.
- Update the README with current console screenshots.


## 0.19 — beta

Changes since the published 0.17 beta:

- Add bounded startup/refill buffering and independent audio-clock handling during video starvation.
- Add persisted Low, Normal, High and Maximum VOD buffer presets; protect the shorter live policy.
- Show four complete landscape cards across search/results and correct shelf end positions.
- Add a sliding sidebar, vertical scrolling, consistent account-feed cards and portrait Shorts.
- Move settings into a dedicated hub and fix playback Back navigation.
- Restore available channel, view/date, like and subscriber information on cards/playback.
- Keep unavailable counts explicit; preserve available local history/favorite metadata.

Native 4K/live remain experimental. HDR, hardware decoding and HDMI refresh switching are
not implemented. Some streams can still be rejected with HTTP403.

## 0.17 — beta

Published baseline with bounded HTTP reconnection, selectable decoder threads, rounded cards,
animated shelves, playback information and source/relink release materials.
