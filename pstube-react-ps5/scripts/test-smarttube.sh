#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
python3 scripts/smarttube_profiles.py --check
out=build/release-2.1.0/host
mkdir -p "$out"
fixtures=../reference/MediaServiceCore-db543d4d5d639cbf3084e3870b0dac6e4e2524a1/youtubeapi/src/test/resources/player/web
set -- -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all src/shared/core.cpp src/shared/json.cpp src/shared/tv_oauth.cpp
clang++ "$@" -DPSTUBE_STORAGE_TEST '-DPSTUBE_ROOT="PPSA99922"' tests/title_storage.cpp src/shared/oauth.cpp src/shared/app_state.cpp -o "$out/title-storage"
"$out/title-storage"
clang++ "$@" tests/smarttube_resolver.cpp -lcurl -lexpat -o "$out/smarttube-resolver"
"$out/smarttube-resolver" "$fixtures/2025.11.10_player_regular.json" "$fixtures/2025.11.10_player_sabr_only.json"
