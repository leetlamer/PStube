# PStube 2.3.0 features

## Find something to watch

- Browse Home, Music, Gaming, News, Live and Shorts. Hold Up or Down to move quickly through the side menu.
- Search with the on-screen keyboard. Guest and each saved account have separate recent searches.
- See video length, live badges and how much you’ve already watched. Pictures and details load as you browse.
- Open a subscribed channel to see its latest uploads, with active live broadcasts at the top.

## Keep your place

- Watch as a guest or sign in with a phone and a pairing code. Switch between saved accounts on the same PS5.
- Open your subscriptions, playlists, liked videos and YouTube watch history. Signed-in viewing can update your YouTube history.
- Save favorites on the console, revisit local history and resume unfinished videos.
- Like or dislike a video, subscribe to a channel, or add a video to a playlist you can edit.

## Control playback

- Watch ad-free on the PS5 without a companion computer. Use a DualSense controller or a compatible TV remote.
- Choose a maximum quality of 1080p, 1440p or 4K. Compatible videos support up to 60 frames per second and HDR10 on supported displays. Compatible live broadcasts can also reach 4K.
- Pause, resume, restart, or move to the previous or next video. Choose whether to play the next video, repeat the current one or stop at the end.
- Tap Left or Right for 10-second steps. Use L2 or R2 for 30-second jumps. Hold any seek direction to speed up gradually. On videos with chapters, the chapter number and title follow the seek preview. Each adjustment restarts a three-second countdown. Press Cross to jump now or Circle to cancel.
- Turn on available captions, read comments, open the channel or check the video description. Open Stats to see the actual resolution and frame rate.
- Check the timeline to see how far ahead the app has loaded. Choose one of four buffer sizes and optionally correct frame timing when a video reports an unusual frame rate.

## Make it yours

- **SponsorBlock** can skip sponsor messages, intros and outros marked by other viewers. Choose which sections to skip, how long they have to be and whether to show a notice.
- **DeArrow** lets you choose community-written titles and alternative thumbnails independently.
- **Community ratings** can show estimated dislike counts through Return YouTube Dislike.
- **Network settings** let you choose encrypted DNS, a proxy or a playback mode. Try HTTP/2 preferred or Compatibility if direct streams are slow.
- **Storage controls** let you clear cached images or video details separately without losing your account, favourites or settings.

Available streams, account actions, captions, comments and previews depend on what YouTube supplies. Some videos may still require verification.

## Remote and menu

Press Back or Circle twice within 1.5 seconds while browsing to see the exit prompt. No is selected first. Choose Yes and press OK or Cross to close PStube.

Select Sponsor at the bottom of the left menu to see the GitHub Sponsors QR code. The version is shown below Sponsor. Press Back to return to the menu.

## Controller shortcuts

| Where | What to press |
| --- | --- |
| Browsing | D-pad to move, Cross to play, Square to toggle a favorite, Triangle to search |
| Watching | Cross to pause or resume, Triangle for quality, Circle to close |
| Choosing a time | Left or Right for ten seconds, L2 or R2 for bigger jumps, Cross to confirm, Circle to cancel |

## Historical 1.x feature matrix

# PStube v.1.2.0 features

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

