# PStube 2.1.0 features

- Fixed an issue that caused PStube to repeatedly ask you to verify your login.
- Moved the cache and metadata inside the PStube app folder. If you have trouble deleting the old `pstube-react-native-icons` and `pstube-react-metadata` folders from your homebrew setup, launch `PS5Upload.elf` from Payload Manager to run PS5Upload Minion. Set permissions on **only those two old folders** to `777`, then delete them. Sorry about that!

## Browsing and playback

- **A new way to browse.** Home, Gaming, Music, News and Live show named rows. As you move down, the selected row stays near the center with a glimpse of the rows above and below. Shorts use tall, phone-shaped cards, including in Home. Hold Up or Down to move faster through the side menu.
- **A TV keyboard with saved search history.** Open Search to see recent terms beneath the search box. The keyboard rises from the bottom and includes uppercase letters, symbols and a centered spacebar. Each account and Guest keep their own last 32 searches on this PS5.
- **Better live video support.** PStube can play 1440p and 4K VP9 live streams when YouTube offers a compatible source. It starts with the best available track within your quality setting, checks eligible broadcasts again for a higher quality, and returns to the working track if an upgrade fails. Signed-in playback first checks the TV clients and can use a separate public media request for compatible streams. Quality varies by broadcast and some streams still require verification.
- **A clock and date in the menu.** Open the side menu to see a large clock with the date underneath. Both slide away when you return to the videos.
- **Thumbnails and details load in the background.** PStube reuses cached details and loads ratings separately, so waiting for ratings on one video doesn’t hold up the next card. Cards show available channel details, duration or live status, and watch progress.
- **Newest channel uploads first.** Highlight a subscribed channel to see its videos. An active broadcast stays pinned at the top, followed by uploads in newest-first order when the channel’s uploads feed is available. The playback controls also show the channel picture when available.
- **Simpler settings and better first-install defaults.** Settings groups Playback, SponsorBlock, DeArrow, Accounts and Network. SponsorBlock skips marked sponsor segments by default. DeArrow shows community titles and thumbnails where available.

### Playback and accounts

Regular videos retain native VP9 playback at up to 4K and 60 fps, plus HDR10 on compatible content and displays. Four buffer settings, seek previews, chapter marks, captions, previous/next controls and account history carry over from the native player. Open Technical stats to see the actual source resolution.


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

