<p align="center"><img src="pstube-ps5/branding/GlossyBluePStubePlayButton.png" alt="PStube" width="180"></p>

# PStube Native Beta 1.0

**An ad-free YouTube experience for PlayStation 5, with no paid subscription required.**

PStube Native runs directly as a PS5 application from the console's home screen.
**OnionHEN and websrv are no longer required to launch this version.** You still need
a compatible jailbroken PS5 and a native-app loading/registration setup such as
ShadowMount. This is not an application for an unmodified retail console.

[Download Native Beta 1.0](https://github.com/leetlamer/PStube/releases/tag/native-v1.0.0-beta.1) ·
[Installation](docs/NATIVE_INSTALL.md) · [Feature status](docs/NATIVE_FEATURES.md)

All future development in this repository is based on the native version. Older
software-decoder releases remain available in Releases and Git history.

## What you can do

- **Watch without advertising:** browse and play YouTube videos without paid Premium membership.
- **Watch higher-quality video:** choose a maximum source quality of 1080p, 1440p (2K) or 2160p (4K), up to 60 frames per second when available. The current screen output is 1080p SDR, so higher-resolution sources are scaled to fit; HDR and 4K HDMI output are not implemented.
- **Browse from the couch:** use the PS5 controller with a blue interface, black background, sliding sidebar, larger video cards and animated scrolling.
- **Explore by category:** Home, Music, Gaming and News, plus search, channels and portrait-format Shorts. Extra results load as you browse where YouTube provides them.
- **Sign in to Google:** link using a code or QR code, keep saved accounts, and return to your saved sign-in after restarting where the service allows it.
- **See your library:** subscriptions, channels, playlists, liked videos and account history, plus local favorites and local viewing history.
- **Browse subscribed channels:** select a channel from the left-hand list and view its videos on the right. Channel pictures are cached to reduce repeat downloads.
- **Control playback:** play/pause, move backwards or forwards, change source quality and close the video using on-screen controller buttons. Controls hide during normal viewing.
- **Preview a seek:** see a small storyboard image while choosing a new time, where the video supplies one. L2/R2 move faster; the selected time applies after a short pause in input.
- **Read video details:** titles, channel details, views, upload dates and ratings when supplied by the service. Optional community dislike counts can be enabled; missing data is not invented.
- **React to videos:** like, dislike or subscribe while playback continues, with a confirmation message when YouTube accepts the action. Sign-in is required.
- **Save to a playlist:** add a video to an editable playlist returned for your signed-in account. This action may temporarily leave playback.
- **Use captions:** turn on available closed captions. Availability and language tracks depend on each video.
- **Skip sponsor segments:** optional SponsorBlock jumps over community-marked sections, with skip categories, minimum length, notices and colored timeline markers.
- **Try clearer titles and thumbnails:** optional DeArrow community replacements can reduce misleading titles and preview pictures. Coverage varies by video.
- **Keep playback timing consistent:** an optional frame-rate correction setting handles 24/30/60-rate timing. It does not change the TV's HDMI refresh mode.
- **Stream on the console:** video loads progressively into bounded buffers; no PC companion or transcoding server is required.

## How this differs from the older homebrew version

| Area | Older software-decoder homebrew | Native Beta 1.0 |
|---|---|---|
| Starting the app | OnionHEN and websrv/Homebrew Launcher | PS5 home-screen application through a compatible native loading setup |
| Video decoding | Main video decoded by the general-purpose CPU | Uses the PS5 native video-decoder service for VP9 video; audio, image conversion and experimental live AVC still use software paths |
| Higher resolutions | 1080p recommended; 2K/4K often limited by CPU load | 2K/4K source playback has improved through native decoder testing; performance still depends on the video and console |
| Viewing experience | Earlier homebrew interface/player | Rebuilt native player, integrated seek controls, preview images, channel rail and portrait playback |
| Loading more videos | Earlier menu implementation | Row/feed pagination, a moving thumbnail working set and persistent channel-icon cache |
| Settings | Included DNS/proxy and selectable buffer presets | Native settings focus on quality, content services, accounts and timing; the old DNS/proxy and buffer-preset pages have not been ported |
| Feature parity | Earlier feature set | Some earlier options, including automatic-next/loop modes and chat/comments, are not part of this release |

## Beta limitations

This is a public **beta**, not a finished 1.0 stable release. Some videos can still
fail or have seek/playback issues. Live is an experimental AVC/AAC path capped at
720p30, and recent live-crash corrections need wider testing. Live, Shorts and account
feeds depend on what YouTube returns and may be incomplete. Pagination is bounded to
1,000 results and 40 rows per browse session. Storyboard previews are supplied by
YouTube and can be coarse or missing. No HDR, AV1 playback, HDMI auto-refresh switching,
native 4K screen output, or complete feature parity is claimed.

Tested during development on PS5 Pro firmware 13.00. Other PS5 models, firmware
versions and native loaders need their own testing. The app does not install a
jailbreak or change console system files. The tested V163 executable is the baseline
for this release; the internal interface/log identifier may still say candidate 163.

## Install or update

Download the **Full** ZIP for a first installation, or **Update** ZIP if the native
PPSA99921 application is already registered. Follow [the installation guide](docs/NATIVE_INSTALL.md).
Do not launch the native executable as a websrv payload or overwrite the older
`PStube-PS5-Test/eboot.elf`. Saved account files are not included in downloads.

## Source and development

Source files and documentation are on `main`; installation ZIPs and the source/relink
archive belong in Releases. The native entry point is
`pstube-ps5/experimental/native-decoder/payload_probe.cpp`; shared UI/account logic
is under `pstube-ps5/src/`. The historical directory name does not indicate a separate
future software-decoder branch. See [Building](docs/BUILDING.md).

PStube is GPL-3.0-or-later. Third-party components retain their required notices:
[LICENSE](LICENSE), [THIRD_PARTY.md](THIRD_PARTY.md). PStube is independent of Sony
and Google and is not an official YouTube client.
