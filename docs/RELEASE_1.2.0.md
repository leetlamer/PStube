# PStube 1.2.0

Choose how far ahead videos load, browse long subscription lists, and move between videos from the playback controls. This release packages native build 200, tested on PS5 Pro firmware 13.00.

## What changed since 1.1.0

- **Move to the next or previous video.** Next opens the next playable thumbnail in the list you came from. Previous restarts the video you are watching. Press it again within ten seconds of the picture returning to open the preceding video. On a live stream, Previous goes directly to the preceding video. The timeline and L2/R2 still let you seek within a video.
- **Choose how much to buffer.** Open Settings → Playback → Video buffer. Low, Medium, High and Highest aim to load 5, 30, 50 or 100 seconds ahead for regular videos. Medium is the default. Your choice applies to the next video and is saved across restarts. Actual read-ahead depends on the stream and connection.
- **See what is ready to play.** The red part of the timeline shows what you have played. The pale blue part shows how much video has already downloaded ahead of you.
- **Browse all your subscriptions more easily.** Fixed a cutoff that could stop the channel list after 96 entries. Names now appear as they arrive and nearby avatars load first. Highlight a channel briefly to see its videos, then press Right to browse them.
- **Fewer brief sound dropouts and repeated 4K pauses.** PStube keeps more audio ready to cover short delivery delays. When a 4K stream stalls several times, it can collect more video before resuming. Three playback runs on the test console, including 4K60, recorded zero audio underruns and zero video rebuffer events with the updated buffering.
- **Less waiting while browsing.** Thumbnail loading prioritizes the visible cards and does less work in the background. Returning from playback also avoids an extra screen copy.

## Downloads

- **Full.zip** for a first installation.
- **Update.zip** for an existing native PStube installation. Close PStube and merge the included app files into the installed folder. Your accounts and preferences carry over.
- **Source-Relink.tar.gz** for developers who want the matching source and build materials.
- **SHA256SUMS** to verify the downloads.

A compatible homebrew-enabled PS5 and native loader are required. Regular videos support up to 4K and HDR10 on compatible displays. The highest confirmed live source is 1080p. [Installation guide](https://github.com/leetlamer/PStube/blob/native-v1.2.0/docs/NATIVE_INSTALL.md).
