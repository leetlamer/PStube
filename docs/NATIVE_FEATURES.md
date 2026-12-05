# PStube v.1.1.0 features

## New since 1.0.0

- **Watch in 4K and HDR.** On a compatible TV, regular videos can now display at up to 4K and 60 frames per second. Turn HDR on or off in the player for supported 1440p and 4K HDR10 videos. Stats shows the source picture size and what the PS5 is sending to the TV.
- **Pick up on another device.** When you watch a regular video while signed in, PStube saves it to your YouTube account history. You can find it later on your phone, tablet or TV. Cross-device history was confirmed in the release test.
- **Use the controls during playback.** Opening the controls or Stats costs less time per frame, especially in 4K. Controls felt more responsive in console testing.
- **Start, seek and change quality more reliably.** PStube buffers video and audio ahead, handles larger 4K frames and can retry temporary connection failures. Seek previews can load when you move beyond the pictures already downloaded.
- **Read comments while watching.** Open Comments to read alongside the video, with clearer text, line wrapping and support for common emoji. Comments are read-only. The channel button shows its picture when available.
- **Browse with fewer waits.** PStube gives nearby thumbnails priority and remembers downloaded pictures, channel icons and video details. Lists scroll more smoothly and use a more readable font.
- **Use a compatible TV remote.** With HDMI Device Link enabled, supported remotes can navigate the app and control playback. Choose **Quit PStube** from the side menu to exit. Available buttons depend on the TV.
- **Watch clearer live broadcasts.** Live playback can select better streams than the previous 720p release. The highest live source seen in release testing was **1080p**. Higher-resolution live playback remains unconfirmed.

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

| Area | Older software-decoder version | PStube v.1.1.0 |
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
Internal diagnostics retain build **V196** and `/data/pstube-native-title-v196.log`.

