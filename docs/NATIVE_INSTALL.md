# Installing PStube 2.1.0

Close PStube and download [PStube-2.1.0-PS5.zip](https://github.com/leetlamer/PStube/releases/download/v2.1.0/PStube-2.1.0-PS5.zip). Extract the included `homebrew/PPSA99922` folder into `/data/homebrew/`, merging with the existing title. Launch **PStube v.2.1.0** with a compatible native PS5 homebrew loader.

This release stores settings, cached images and metadata inside `/data/homebrew/PPSA99922/`. If you are upgrading from 2.0.0, you may need to sign in again. See the [app guide](../pstube-react-ps5/README.md) for settings migration. To remove the old cache, close PStube first. Version 2.0.0 used `/data/pstube-react-native-icons` and `/data/pstube-react-metadata`. Leave the new app folder and its settings in place.

- Fixed an issue that caused PStube to repeatedly ask you to verify your login.
- Moved the cache and metadata inside the PStube app folder. If you have trouble deleting the old `pstube-react-native-icons` and `pstube-react-metadata` folders from your homebrew setup, launch `PS5Upload.elf` from Payload Manager to run PS5Upload Minion. Set permissions on **only those two old folders** to `777`, then delete them. Sorry about that!

## Archived instructions for the 1.x app

# Install PStube v.1.2.0

Use a compatible homebrew-enabled PS5 with an existing native app loader such as ShadowMount. PStube launches from the home screen. Console testing used PS5 Pro firmware 13.00. Internet access is required for streaming.

## First installation

1. Download the Full ZIP from the [release page](https://github.com/leetlamer/PStube/releases/tag/native-v1.2.0).
2. Extract and copy its complete `homebrew/PPSA99921` folder into `/data/homebrew/` on the console. Keep the included runtime, icon and certificate with the executable.
3. Register the title using your existing native loader and launch **PStube v.1.2.0**.

## Update an existing native installation

1. Close PStube and download the Update ZIP.
2. Merge the contents of its `homebrew/PPSA99921` folder into your existing `/data/homebrew/PPSA99921` folder. The two updated files are `eboot.bin` and `sce_sys/param.json`. Keep the rest of the installed folder, your accounts and preferences.
3. Launch PStube. If your launcher caches the previous name, refresh the title using the loader's normal interface.

SHA256SUMS on the release page contains the download checksums. When reporting an issue, include the console model, firmware, video quality and reproduction steps. Internal build 200 writes `/data/pstube-native-title-v200.log`. Remove private account and playback details before sharing excerpts.
