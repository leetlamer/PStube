# PStube Native 1.0.0 — first stable release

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
