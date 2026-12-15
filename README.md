<p align="center"><img src="pstube-ps5/branding/GlossyBluePStubePlayButton.png" alt="PStube" width="180"></p>

# PStube 2.1.1 for PS5

Watch Ad Free YouTube on a homebrew-enabled PS5 or PS5 Pro. Browse from the couch, follow live broadcasts and pick up where you left off. PStube runs directly on your console.

**[Download for PS5](https://github.com/leetlamer/PStube/releases/download/v2.1.1/PStube-2.1.1-PS5.zip)** · [All downloads](https://github.com/leetlamer/PStube/releases/tag/v2.1.1) · [Install or upgrade](docs/NATIVE_INSTALL.md) · [Controls](docs/NATIVE_FEATURES.md#controller-shortcuts)

Have feedback? Contact me anytime in [#Aus on Discord](https://discord.gg/STHz3MExNa).

## What’s new in 2.1.1

- Fixed an issue that could stop a video and incorrectly suggest lowering the resolution.
- Fixed an out-of-memory error that could prevent audio from starting or interrupt playback.
- Improved seeking. You now have three seconds after your last adjustment to choose a time. Press Cross to jump immediately or Circle to cancel.
- Renamed the app folder from `PPSA99922` to `PStube`.

**New title ID — `PTUB50001`.** The old ID is also used by [Snes9x PS5](https://github.com/MisterTemaki/snes9xPS5). Before upgrading, check that `PPSA99922` belongs to PStube. Leave any Snes9x folder untouched. [Follow the upgrade guide](https://github.com/leetlamer/PStube/blob/main/docs/NATIVE_INSTALL.md) to keep your settings.

**PKG update** — The replacement `PStube-2.1.1-PS5.pkg` installed and launched successfully on PS5. If you saw `CE-100096-6` with the original package, download the PKG again. The ZIP is unchanged. Use only one install method at a time because both use the same title ID.

## What you can do with PStube

### Find something to watch

- Browse Home, Music, Gaming, News, Live and Shorts. Hold Up or Down to move quickly through the side menu.
- Search with the on-screen keyboard. Guest and each saved account have separate recent searches.
- See video length, live badges and how much you’ve already watched. Pictures and details load as you browse.
- Open a subscribed channel to see its latest uploads, with active live broadcasts at the top.

### Keep your place

- Watch as a guest or sign in with a phone and a pairing code. Switch between saved accounts on the same PS5.
- Open your subscriptions, playlists, liked videos and YouTube watch history. Signed-in viewing can update your YouTube history.
- Save favorites on the console, revisit local history and resume unfinished videos.
- Like or dislike a video, subscribe to a channel, or add a video to a playlist you can edit.

### Control playback

- Watch ad-free on the PS5 without a companion computer. Use a DualSense controller or a compatible TV remote.
- Choose a maximum quality of 1080p, 1440p or 4K. Compatible videos support up to 60 frames per second and HDR10 on supported displays. Compatible live broadcasts can also reach 4K.
- Pause, resume, restart, or move to the previous or next video. Choose whether to play the next video, repeat the current one or stop at the end.
- Tap Left or Right for 10-second steps. Hold L2 or R2 for bigger jumps. See preview pictures and chapter marks when available. Each adjustment restarts a three-second countdown. Press Cross to jump now or Circle to cancel.
- Turn on available captions, read comments, open the channel or check the video description. Open Stats to see the actual resolution and frame rate.
- Check the timeline to see how far ahead the app has loaded. Choose one of four buffer sizes and optionally correct frame timing when a video reports an unusual frame rate.

### Make it yours

- **SponsorBlock** can skip sponsor messages, intros and outros marked by other viewers. Choose which sections to skip, how long they have to be and whether to show a notice.
- **DeArrow** lets you choose community-written titles and alternative thumbnails independently.
- **Community ratings** can show estimated dislike counts through Return YouTube Dislike.
- **Network settings** let you choose encrypted DNS or a proxy just for PStube.
- **Local storage** keeps settings, cached images, video details and logs together in the PStube folder.

Available streams, account actions, captions, comments and previews depend on what YouTube supplies. Some videos may still require verification.

## Screenshots

Select an image to see it full size. These captures are from PStube 2.0.33.

Home | Account pairing
:---: | :---:
[![Home with recommendations and the side menu](docs/Home_Example.jpg)](docs/Home_Example.jpg) | [![Google and YouTube sign-in with the pairing code hidden](docs/Google_Login_Support.png)](docs/Google_Login_Support.png)

Search keyboard | Search results
:---: | :---:
[![On-screen keyboard and recent searches](docs/Search_Example.jpg)](docs/Search_Example.jpg) | [![Search results for 4K HDR](docs/Search_Results_Example.jpg)](docs/Search_Results_Example.jpg)

Gaming | Music
:---: | :---:
[![Gaming recommendations](docs/Gaming_Menu_Example.jpg)](docs/Gaming_Menu_Example.jpg) | [![Music mixes and top videos](docs/Music_Menu_Example.jpg)](docs/Music_Menu_Example.jpg)

Live broadcasts | 4K HDR playback
:---: | :---:
[![Live broadcasts](docs/Live_Videos_Example.jpg)](docs/Live_Videos_Example.jpg) | [![4K HDR playback with a peacock and player controls](docs/4k_HDR_Playback_Example1.jpg)](docs/4k_HDR_Playback_Example1.jpg)

Playback controls | Video information
:---: | :---:
[![4K HDR playback with parrots and the timeline](docs/4K_HDR_Playback_Example2.jpg)](docs/4K_HDR_Playback_Example2.jpg) | [![4K HDR playback with a lynx and video details](docs/4K_HDR_Playback_Example3.jpg)](docs/4K_HDR_Playback_Example3.jpg)


## Installation

**Upgrading from 2.1.0?** The new PS5 title ID is `PTUB50001`. Your PS5 may show a new tile. Close PStube and check the title name in `/data/homebrew/PPSA99922/sce_sys/param.json` before moving anything. [Snes9x PS5](https://github.com/MisterTemaki/snes9xPS5) also uses that old folder. Leave it alone if it belongs to Snes9x or you are unsure.

If the old folder belongs to PStube, back up its `settings/` folder. For a ZIP upgrade, rename the old PStube folder to `PStube` before merging the new files. If both folders already exist, back up both and keep the settings you want. For a PKG upgrade, copy just your PStube settings into `/data/homebrew/PStube/settings/` and keep the old PStube app backup outside the folders your loader scans.

### ZIP installation

Extract `PStube-2.1.1-PS5.zip` and copy the included `homebrew/PStube` folder into `/data/homebrew/`. Merge with the existing folder and replace the app files. Check that the executable is at `/data/homebrew/PStube/eboot.bin`. Open **PStube v.2.1.1** with a compatible native PS5 homebrew loader. Keep the folder name exactly as shown.

### Optional PS5 homebrew PKG

Use the ZIP or the PKG, one at a time. Both have the same title ID. The [updated 2.1.1 PKG](https://github.com/leetlamer/PStube/releases/download/v2.1.1/PStube-2.1.1-PS5.pkg) installed and launched successfully on PS5. It needs a compatible PS5 homebrew package installer and a writable `/data/homebrew/` directory. If the original package gave you `CE-100096-6`, download the replacement and check it against `SHA256SUMS` on the release page. Back up your settings before changing installation methods.

[Changelog](CHANGELOG.md) · [Build instructions](docs/BUILDING.md) · [Third-party credits](pstube-react-ps5/THIRD_PARTY.md) · [License](LICENSE)

PStube is an independent project and is unaffiliated with Sony or Google.
