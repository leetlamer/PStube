#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
python3 scripts/smarttube_profiles.py --check
out=build/release-2.3.0/host
mkdir -p "$out"
fixtures=../reference/MediaServiceCore-ea0e04ad45427eff455eb1f2eb1323c697be4e6a/youtubeapi/src/test/resources/player/web
set -- -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all src/shared/core.cpp src/shared/json.cpp src/shared/tv_oauth.cpp
clang++ "$@" -DPSTUBE_STORAGE_TEST '-DPSTUBE_ROOT="PStube"' tests/title_storage.cpp src/shared/oauth.cpp src/shared/app_state.cpp -o "$out/title-storage"
"$out/title-storage"
clang++ "$@" tests/smarttube_resolver.cpp -lcurl -lexpat -o "$out/smarttube-resolver"
"$out/smarttube-resolver" "$fixtures/2025.11.10_player_regular.json" "$fixtures/2025.11.10_player_sabr_only.json"
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all tests/startup_sponsor.cpp src/shared/json.cpp -lpthread -o "$out/startup-sponsor"
"$out/startup-sponsor"
clang++ "$@" tests/subscriptions.cpp -o "$out/subscriptions"
"$out/subscriptions" "$fixtures"/../../browse/tv/*subscriptions*.json
echo "PASS: subscriptions feed selection, pagination, channel names and UTF-8 bounds"
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all tests/vod_adaptation.cpp -o "$out/vod-adaptation"
"$out/vod-adaptation"
echo "PASS: opt5 4K delivery rate, reserve drain, transient dips, cooldown and track eligibility"
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all tests/denied_tail.cpp -lpthread -o "$out/denied-tail"
"$out/denied-tail"
echo "PASS: buffered packet order after HTTP refusal, user cancellation and ordinary demux failure"
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all tests/decoder_queue_retry.cpp -o "$out/decoder-queue-retry"
"$out/decoder-queue-retry"
echo "PASS: bounded queue rebuild, other errors, partial acquisition and cleanup"
clang++ "$@" tests/next_video_preparation.cpp -lpthread -o "$out/next-video"
"$out/next-video"
echo "PASS: selected and autoplay details, cancellation, invalid response and account isolation"
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all tests/preview_pool.cpp -lcurl -o "$out/preview-pool"
"$out/preview-pool"
