<p align="center"><img src="pstube-ps5/branding/GlossyBluePStubePlayButton.png" alt="PStube" width="180"></p>

# PStube 2.0.0

An ad-free YouTube experience for PlayStation 5.

[Download PStube 2.0.0](https://github.com/leetlamer/PStube/releases/tag/v2.0.0) · [Installation](docs/NATIVE_INSTALL.md) · [Source and build instructions](docs/BUILDING.md)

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

PStube is independent of Sony and Google. See [LICENSE](LICENSE) and the [third-party credits](pstube-react-ps5/THIRD_PARTY.md).
