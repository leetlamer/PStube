# Testing Native Beta 1.0

Internal build163 is the release baseline. Hardware testing requires a compatible
jailbroken PS5, native loader and registered foreground title; running as a
websrv/ELF payload does not reproduce that environment.

Check Home/Search/category browsing, loading more rows/results, sign-in, account
sections, portrait Shorts, ordinary VP9 video at1080/1440/2160, pause/seek/previews,
controller trigger seeking and repeated stop/reopen. Test live separately: AVC/AAC
is experimental and capped at720p30. Test fresh-install registration separately
from an executable-only update. Current screen output is1080p SDR.

Build163 passed host UBSan catalog, pacing, mailbox, browse UI, seek UI, feature
parsing, live HLS and asynchronous-action suites. Additional checks covered
portrait scalar/split/parallel conversion, streamed large DVR compaction and
row/feed continuation tokens. These checks do not establish console performance.
The SELF container and deployed executable readback were verified before owner
testing. Remaining runtime issues are expected in this beta.

Raw logs, account data, signed media links and proprietary artifacts must remain
local. The app writes `/data/pstube-native-title-v163.log`; remove sensitive details
before filing a public issue. Preserve the debug ELF matching each distributed
executable for crash analysis.
