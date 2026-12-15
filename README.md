<p align="center"><img src="pstube-ps5/branding/GlossyBluePStubePlayButton.png" alt="PStube" width="180"></p>

# PStube 2.1.0

An ad-free YouTube experience for PlayStation 5.

[Download PStube 2.1.0](https://github.com/leetlamer/PStube/releases/tag/v2.1.0) · [Installation](docs/NATIVE_INSTALL.md) · [Source and build instructions](docs/BUILDING.md)

PStube uses PS React for browsing and the PS5 native decoder for VP9 video. It runs on a homebrew-enabled PS5 without a companion computer.

## What’s new in 2.1.0

- Fixed an issue that caused PStube to repeatedly ask you to verify your login.
- Moved the cache and metadata inside the PStube app folder. If you have trouble deleting the old `pstube-react-native-icons` and `pstube-react-metadata` folders from your homebrew setup, launch `PS5Upload.elf` from Payload Manager to run PS5Upload Minion. Set permissions on **only those two old folders** to `777`, then delete them. Sorry about that!

## Installation

Close PStube and download [PStube-2.1.0-PS5.zip](https://github.com/leetlamer/PStube/releases/download/v2.1.0/PStube-2.1.0-PS5.zip). Extract the included `homebrew/PPSA99922` folder into `/data/homebrew/`, merging with the existing title. Launch **PStube v.2.1.0** with a compatible native PS5 homebrew loader.

This release stores settings, cached images and metadata inside `/data/homebrew/PPSA99922/`. If you are upgrading from 2.0.0, you may need to sign in again. See the [app guide](pstube-react-ps5/README.md) for settings migration. To remove the old cache, close PStube first. Version 2.0.0 used `/data/pstube-react-native-icons` and `/data/pstube-react-metadata`. Leave the new app folder and its settings in place.

See [features and controls](docs/NATIVE_FEATURES.md) and the [changelog](CHANGELOG.md). The release also includes matching source and relink materials and a SHA256SUMS file.

PStube is independent of Sony and Google. See [LICENSE](LICENSE) and the [third-party credits](pstube-react-ps5/THIRD_PARTY.md).
