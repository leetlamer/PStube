# PStube 2.0.0

PStube 2.0.0 brings a new living-room interface built with **PS React (PS5 React)** and keeps native PS5 video decoding. The home-screen icon is now **PStube v.2.0.0**.

### What’s new since 1.2.0

- **A new way to browse.** Home, Gaming, Music, News and Live show named rows. As you move down, the selected row stays near the center with a glimpse of the rows above and below. Shorts use tall, phone-shaped cards, including in Home. Hold Up or Down to move faster through the side menu.
- **A TV keyboard with saved search history.** Open Search to see recent terms beneath the search box. The keyboard rises from the bottom and includes uppercase letters, symbols and a centered spacebar. Each account and Guest keep their own last 32 searches on this PS5.
- **Better live video support.** PStube can play 1440p and 4K VP9 live streams when YouTube offers a compatible source. It starts with the best available track within your quality setting, checks eligible broadcasts again for a higher quality, and returns to the working track if an upgrade fails. Live uses your existing sign-in. Quality varies by broadcast and some streams still require verification.
- **A clock and date in the menu.** Open the side menu to see a large clock with the date underneath. Both slide away when you return to the videos.
- **Thumbnails and details load in the background.** PStube reuses cached details and loads ratings separately, so waiting for ratings on one video doesn’t hold up the next card. Cards show available channel details, duration or live status, and watch progress.
- **Newest channel uploads first.** Highlight a subscribed channel to see its videos. An active broadcast stays pinned at the top, followed by uploads in newest-first order when the channel’s uploads feed is available. The playback controls also show the channel picture when available.
- **Simpler settings and better first-install defaults.** Settings groups Playback, SponsorBlock, DeArrow, Accounts and Network. SponsorBlock skips marked sponsor segments by default. DeArrow shows community titles and thumbnails where available. Updating a React release candidate preserves your choices.

### Playback and accounts

Regular videos retain native VP9 playback at up to 4K and 60 fps, plus HDR10 on compatible content and displays. Four buffer settings, seek previews, chapter marks, captions, previous/next controls and account history carry over from the native player. Open Technical stats to see the actual source resolution.

### Download and install

Download **PStube-2.0.0-PS5.zip**, close PStube, and extract the included `homebrew/PPSA99922` folder into `/data/homebrew/` with your compatible native PS5 loader. Open **PStube v.2.0.0** from the home screen. A compatible homebrew-enabled PS5 and native loader are required. The app launches without OnionHEN or websrv.

- **Coming from 1.2.0?** Version 2.0.0 has a separate title ID and can sit beside 1.2.0. Pair your account in the new app.
- **Coming from a React release candidate?** Install over `PPSA99922` to keep saved accounts, settings and searches.
- **For developers:** the repository includes the React UI and native player source. The source/relink download includes additional build materials. Use **SHA256SUMS** to verify the downloads.

## Local development

Run from the workspace root on the existing macOS build machine.

- `python3 pstube-react-ps5/scripts/build.py` bundles the JSX and builds and inspects the console executable. It reuses the existing PS5 SDK, FFmpeg build and public network libraries. The matching ELF and build manifest are in `build/release-2.0.0/` inside this project.
- `pstube-react-ps5/scripts/test-host.sh` runs layout regressions and the native renderer with real QuickJS, fonts and sample images. `python3 pstube-react-ps5/scripts/test-player.py` checks playback navigation, buffering, subscription pagination and account-history requests.
- `python3 pstube-react-ps5/scripts/package.py` produces the upload directory and a verified full-install ZIP in this project's `dist/`.

The interface lives in `ui/app.jsx`. It uses the Embedded React mutation renderer from the PS5 React dependency lock and PS5 React's list-windowing code. The host adapter in `native/react_surface.cpp` composes the UI onto the existing native surface, using a retained list of drawing commands. Navigation and presentation share one controller and display owner. Media, thumbnails, audio clocks and account tokens remain in native code. The desktop preview exercises the production bundle and canvas with local sample data.

Dependency archive hashes are in `dependencies.json`. Upstream sources are in the workspace's `reference/` directory. See [third-party notices](THIRD_PARTY.md).
