#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
app=pstube-react-ps5
build="$app/build/release-2.3.0"
js=reference/quickjs-2026-06-04
python3 "$app/scripts/bundle.py"
node "$app/tests/react-ui.test.mjs"
make -s -C "$js" -j4 libquickjs.a
mkdir -p "$build/host/quickjs-include"
cp "$js/quickjs.h" "$build/host/quickjs-include/"
ffmpeg_prefix=$(brew --prefix ffmpeg)
clang++ -I"$ffmpeg_prefix/include" -L"$ffmpeg_prefix/lib" -std=c++17 -O2 -g -fsanitize=undefined -fno-sanitize-recover=all -isystem "$build/host/quickjs-include" -I"$build" -I"$app/third_party" "$app/tests/render.cpp" "$app/native/react_surface.cpp" "$app/src/shared/app_ui.cpp" "$app/src/shared/app_state.cpp" "$app/src/shared/core.cpp" "$app/src/shared/json.cpp" "$js/libquickjs.a" -lavcodec -lavutil -o "$build/host/render-test"
"$build/host/render-test" "$build/preview" pstube-ps5/test-results/native-v151-run/pstube-native-thumbnail-last.jpg pstube-ps5/test-results/native-v154-run/pstube-native-thumbnail-last.jpg
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all "$app/tests/loading_indicator.cpp" -lpthread -o "$build/host/loading-indicator"
"$build/host/loading-indicator" "$build/preview-loading-ring.ppm"
