# Installing PStube 2.1.1

[Download the release](https://github.com/leetlamer/PStube/releases/tag/v2.1.1).

**Upgrading from 2.1.0?** The new PS5 title ID is `PTUB50001`. Your PS5 may show a new tile. Close PStube and check the title name in `/data/homebrew/PPSA99922/sce_sys/param.json` before moving anything. [Snes9x PS5](https://github.com/MisterTemaki/snes9xPS5) also uses that old folder. Leave it alone if it belongs to Snes9x or you are unsure.

If the old folder belongs to PStube, back up its `settings/` folder. For a ZIP upgrade, rename the old PStube folder to `PStube` before merging the new files. If both folders already exist, back up both and keep the settings you want. For a PKG upgrade, copy just your PStube settings into `/data/homebrew/PStube/settings/` and keep the old PStube app backup outside the folders your loader scans.

### ZIP installation

Extract `PStube-2.1.1-PS5.zip` and copy the included `homebrew/PStube` folder into `/data/homebrew/`. Merge with the existing folder and replace the app files. Check that the executable is at `/data/homebrew/PStube/eboot.bin`. Open **PStube v.2.1.1** with a compatible native PS5 homebrew loader. Keep the folder name exactly as shown.

### Optional PS5 homebrew PKG

Use the ZIP or the PKG, one at a time. Both have the same title ID. The [updated 2.1.1 PKG](https://github.com/leetlamer/PStube/releases/download/v2.1.1/PStube-2.1.1-PS5.pkg) installed and launched successfully on PS5. It needs a compatible PS5 homebrew package installer and a writable `/data/homebrew/` directory. If the original package gave you `CE-100096-6`, download the replacement and check it against `SHA256SUMS` on the release page. Back up your settings before changing installation methods.

See the [app guide](../pstube-react-ps5/README.md) for local storage and older upgrades.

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
