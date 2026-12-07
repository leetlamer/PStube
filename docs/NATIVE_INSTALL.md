# Installing PStube 2.0.0

Download **PStube-2.0.0-PS5.zip**, close PStube, and extract the included `homebrew/PPSA99922` folder into `/data/homebrew/` with your compatible native PS5 loader. Open **PStube v.2.0.0** from the home screen. A compatible homebrew-enabled PS5 and native loader are required. The app launches without OnionHEN or websrv.

- **Coming from 1.2.0?** Version 2.0.0 has a separate title ID and can sit beside 1.2.0. Pair your account in the new app.
- **Coming from a React release candidate?** Install over `PPSA99922` to keep saved accounts, settings and searches.
- **For developers:** the repository includes the React UI and native player source. The source/relink download includes additional build materials. Use **SHA256SUMS** to verify the downloads.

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
