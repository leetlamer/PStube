<p align="center"><img src="pstube-ps5/branding/GlossyBluePStubePlayButton.png" alt="PStube" width="180"></p>

# PStube Native 1.0.0

**An ad-free YouTube experience for PlayStation 5, with no paid subscription required.**

The first stable PStube Native release is here, based on the owner-tested V171 build.
Launch directly from the PS5 home screen. **OnionHEN and websrv are not required.**
A compatible jailbroken PS5 and native app loader/registration setup, such as
ShadowMount, are still required. This is not an app for an unmodified retail PS5.

[Download 1.0.0](https://github.com/leetlamer/PStube/releases/tag/native-v1.0.0) ·
[Install or update](docs/NATIVE_INSTALL.md) · [Features and limits](docs/NATIVE_FEATURES.md)

## What you can do

- **Watch without ads:** browse and play YouTube videos without a Premium subscription.
- **Choose clearer video:** select 1080p, 1440p (2K) or 2160p (4K) sources, with up to 60 frames per second where available. Native VP9 decoding uses the console's video-decoder service.
- **Watch live broadcasts:** live AVC/AAC playback now works, with a separate audio/video timing fix. Live playback is limited to 720p30 and depends on the stream.
- **Find a channel's live broadcast:** active LIVE cards are placed before uploaded videos when detected, including subscription channel entries that need their true channel ID resolved.
- **Browse from the couch:** larger rounded cards, readable details, named category rows, a sliding sidebar and smooth scrolling. Hold Up or Down to scroll faster.
- **Keep browsing:** extra rows and videos load as you approach the end. Loaded thumbnails stay available while moving back through the current section.
- **See what you have watched:** red progress bars on video thumbnails show saved local progress or the watched percentage supplied by YouTube.
- **Explore more:** Home, Music, Gaming, News, Live, search and portrait-format Shorts.
- **Sign in easily:** use a pairing code or QR code; keep saved accounts and return to your sign-in after restarting where the service allows it.
- **Open your library:** subscriptions, channel lists, playlists, liked videos and account history, plus local favorites and history.
- **Control playback:** pause/resume, seek, change quality and close the video. Controls hide when unused; L2/R2 seek faster and preview pictures appear when supplied by the video.
- **Choose what happens next:** switch between Play next, Loop and Stop at end from playback controls. Play next is the default for new settings. Manual exit stops the sequence.
- **React while watching:** Like, Dislike and Subscribe work without reloading the current video, with confirmation when accepted.
- **Read more:** open video information and technical-stat panels; see chapters in the seek bar when available.
- **Use captions and playlists:** turn on available captions and add videos to editable account playlists. Some actions may temporarily leave playback.
- **Skip sponsor sections:** optional SponsorBlock jumps over community-marked segments, with configurable categories and coloured timeline markers.
- **Try alternative titles and thumbnails:** optional DeArrow community replacements; availability varies by video.
- **Adjust networking:** app-only DNS-over-HTTPS and proxy options, with recovery if saved settings cannot connect.
- **Keep timing consistent:** optional frame-rate corrections for 24/30/60-rate sources. This does not switch the TV's HDMI refresh mode.
- **Stream entirely on the PS5:** progressive buffered loading; no PC companion or transcoding server.

## Compared with the older homebrew app

| Area | Older software-decoder version | PStube Native 1.0.0 |
|---|---|---|
| Starting | OnionHEN and websrv/Homebrew Launcher | Home-screen app through a compatible native loader |
| Video processing | CPU software decoding | Native VP9 decoder; audio, image conversion and live AVC still use software |
| Higher-quality sources | Often limited by CPU load above 1080p | Improved 2K/4K source playback on the tested PS5 Pro |
| Browsing | Earlier menu and thumbnail loading | Named shelves, retained thumbnails, fast held scrolling and watched-progress bars |
| Playback | Earlier player | Integrated seeking, preview images, chapter marks, info/stats panels and next/loop/stop control |
| Networking | DNS/proxy options | DNS/proxy options plus shared DNS caching and settings recovery |

## Compatibility and limits

Current screen output is **1080p SDR**: higher-resolution sources are scaled to fit.
HDR, native 4K HDMI output, AV1 playback, HDMI auto-refresh switching and a full
chat/comments interface are not implemented. Live streams, account feeds, metadata,
chapter marks, captions and previews depend on what YouTube supplies. Some streams
can still fail, including during network/DNS interruptions. Browsing is bounded to
1,000 videos and 40 rows per section. Automatic next plays the next playable item
in the loaded results and stops when no next item is available.

Tested on PS5 Pro firmware 13.00. Other PS5 models, firmware and loaders need their
own validation. The app does not install a jailbreak or modify console system files.
Internal diagnostics retain build **V171** and `/data/pstube-native-title-v171.log`.

## Downloads

- **Full ZIP:** first native installation; includes the app, public runtime, icon, title metadata and CA certificate.
- **Update ZIP:** executable-only update for an already registered PPSA99921 native installation.
- **Source/Relink archive:** matching source, build configuration, dependency sources and link material for developers.
- **SHA256SUMS:** checksums to verify the downloads.

Get them from [the 1.0.0 release](https://github.com/leetlamer/PStube/releases/tag/native-v1.0.0).
Keep existing account and preferences files when updating. Follow the
[installation guide](docs/NATIVE_INSTALL.md); do not launch the native executable as
a websrv ELF or overwrite the old software app's `eboot.elf`.

## Source and development

Source and documentation live directly on `main`; downloadable archives are in
Releases. Native code is in `pstube-ps5/experimental/native-decoder/` and shared UI,
account and networking code is in `pstube-ps5/src/`. See [Building](docs/BUILDING.md).
Older releases remain available for rollback.

PStube is GPL-3.0-or-later. Preserve the required third-party notices in
[LICENSE](LICENSE) and [THIRD_PARTY.md](THIRD_PARTY.md). PStube is independent of Sony
and Google and is not an official YouTube client.
