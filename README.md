<p align="center"><img src="pstube-ps5/branding/GlossyBluePStubePlayButton.png" alt="PStube" width="180"></p>

# PStube v.1.2.0

**An ad-free YouTube experience for PlayStation 5, with no paid subscription required.**

Watch in 4K HDR, choose your video buffer, and browse your subscriptions while channel names load.
Launch directly from the PS5 home screen. **OnionHEN and websrv are not required.**
A compatible jailbroken PS5 and native app loader/registration setup, such as
ShadowMount, are still required. This is not an app for an unmodified retail PS5.

[Download 1.2.0](https://github.com/leetlamer/PStube/releases/tag/native-v1.2.0) ·
[Install or update](docs/NATIVE_INSTALL.md) · [Features and limits](docs/NATIVE_FEATURES.md)

## New in 1.2.0

- **Move to the next or previous video.** Next opens the next playable thumbnail in the list you came from. Previous restarts the video you are watching. Press it again within ten seconds of the picture returning to open the preceding video. On a live stream, Previous goes directly to the preceding video. The timeline and L2/R2 still let you seek within a video.
- **Choose how much to buffer.** Open Settings → Playback → Video buffer. Low, Medium, High and Highest aim to load 5, 30, 50 or 100 seconds ahead for regular videos. Medium is the default. Your choice applies to the next video and is saved across restarts. Actual read-ahead depends on the stream and connection.
- **See what is ready to play.** The red part of the timeline shows what you have played. The pale blue part shows how much video has already downloaded ahead of you.
- **Browse all your subscriptions more easily.** Fixed a cutoff that could stop the channel list after 96 entries. Names now appear as they arrive and nearby avatars load first. Highlight a channel briefly to see its videos, then press Right to browse them.
- **Fewer brief sound dropouts and repeated 4K pauses.** PStube keeps more audio ready to cover short delivery delays. When a 4K stream stalls several times, it can collect more video before resuming. Three playback runs on the test console, including 4K60, recorded zero audio underruns and zero video rebuffer events with the updated buffering.
- **Less waiting while browsing.** Thumbnail loading prioritizes the visible cards and does less work in the background. Returning from playback also avoids an extra screen copy.

## What you can do

- **Watch without ads:** browse and play YouTube videos without a Premium subscription.
- **Choose clearer video:** select 1080p, 1440p (2K) or 2160p (4K) sources, with up to 60 frames per second where available. Native VP9 decoding uses the console's video-decoder service.
- **Watch live broadcasts:** live AVC/AAC playback now works, with a separate audio/video timing fix. Live sources up to 1080p were observed on the test console.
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

| Area | Older software-decoder version | PStube v.1.2.0 |
|---|---|---|
| Starting | OnionHEN and websrv/Homebrew Launcher | Home-screen app through a compatible native loader |
| Video processing | CPU software decoding | Native VP9 decoder; audio, image conversion and live AVC still use software |
| Higher-quality sources | Often limited by CPU load above 1080p | Improved 2K/4K source playback on the tested PS5 Pro |
| Browsing | Earlier menu and thumbnail loading | Named shelves, retained thumbnails, fast held scrolling and watched-progress bars |
| Playback | Earlier player | Integrated seeking, preview images, chapter marks, info/stats panels and next/loop/stop control |
| Networking | DNS/proxy options | DNS/proxy options plus shared DNS caching and settings recovery |

## Compatibility and limits

Regular videos support up to 4K output and HDR10 on compatible displays. AV1 and automatic HDMI refresh-rate switching remain unsupported. Live streams, account feeds, metadata,
chapter marks, captions and previews depend on what YouTube supplies. Some streams
can still fail, including during network/DNS interruptions. Browsing is bounded to
1,000 videos and 40 rows per section. Automatic next plays the next playable item
in the loaded results and stops when no next item is available.

Tested on PS5 Pro firmware 13.00. Other PS5 models, firmware and loaders need their
own validation. The app does not install a jailbreak or modify console system files.
Internal diagnostics retain build **V200** and `/data/pstube-native-title-v200.log`.

## Downloads

- **Full ZIP:** first native installation; includes the app, public runtime, icon, title metadata and CA certificate.
- **Update ZIP:** executable and title metadata update for an already registered PPSA99921 native installation.
- **Source/Relink archive:** matching source, build configuration, dependency sources and link material for developers.
- **SHA256SUMS:** checksums to verify the downloads.

Get them from [the 1.2.0 release](https://github.com/leetlamer/PStube/releases/tag/native-v1.2.0).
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
