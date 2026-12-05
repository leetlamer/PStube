# Install PStube v.1.1.0

Use a compatible homebrew-enabled PS5 with an existing native app loader such as ShadowMount. PStube launches from the home screen. Console testing used PS5 Pro firmware 13.00. Internet access is required for streaming.

## First installation

1. Download the Full ZIP from the [release page](https://github.com/leetlamer/PStube/releases/tag/native-v1.1.0).
2. Extract and copy its complete `homebrew/PPSA99921` folder into `/data/homebrew/` on the console. Keep the included runtime, icon and certificate with the executable.
3. Register the title using your existing native loader and launch **PStube v.1.1.0**.

## Update an existing native installation

1. Close PStube and download the Update ZIP.
2. Merge the contents of its `homebrew/PPSA99921` folder into your existing `/data/homebrew/PPSA99921` folder. The two updated files are `eboot.bin` and `sce_sys/param.json`. Keep the rest of the installed folder, your accounts and preferences.
3. Launch PStube. If your launcher caches the previous name, refresh the title using the loader's normal interface.

SHA256SUMS on the release page contains the download checksums. When reporting an issue, include the console model, firmware, video quality and reproduction steps. Internal build 196 writes `/data/pstube-native-title-v196.log`. Remove private account and playback details before sharing excerpts.
