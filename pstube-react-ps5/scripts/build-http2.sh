#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
app=$PWD
root=$(dirname "$app")
b=$app/build/ps5-http2
sdk=$root/vendor/ps5-payload-sdk
p=$root/vendor/pacbrew-v0.40.2/user/homebrew
cmake=$root/vendor/cmake-3.31.6-macos-universal/CMake.app/Contents/bin/cmake
mkdir -p "$b"
cd "$root/reference/archives"
echo 'ceb3210eb2fb7b7fe7f461fb128da4eb7e71214717d7418ecfd01149041e7822  curl-8.24.0.tar.bz2
0cdd35ecec77919b4b7b245f87fe8d2216e3d62da854eb0838c594ff058042fc  nghttp2-1.71.0.tar.gz' | shasum -a 256 -c -
for archive in curl-8.24.0.tar.bz2 nghttp2-1.71.0.tar.gz; do
    if [ ! -d "../${archive%.tar.*}" ]; then tar -xf "$archive" -C ..; fi
done
cd "$b"
cat >link.cmake <<EOF
set(CMAKE_C_LINK_EXECUTABLE "$root/build/tools/ld.lld -m elf_x86_64 -pie -e main -L$sdk/target/lib -o <TARGET> <OBJECTS> <LINK_LIBRARIES> -lc -lkernel -lSceLibcInternal")
EOF
cat >cross.cmake <<EOF
set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_USER_MAKE_RULES_OVERRIDE "$b/link.cmake")
set(CMAKE_SYSTEM_VERSION 9)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER /usr/bin/clang)
set(CMAKE_CXX_COMPILER /usr/bin/clang++)
set(CMAKE_C_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_CXX_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_AR "$b/ar" CACHE FILEPATH "")
set(CMAKE_RANLIB /usr/bin/true CACHE FILEPATH "")
set(CMAKE_C_FLAGS_INIT "-isysroot $sdk -isystem $sdk/target/include -isystem $p/include -fPIC -ffunction-sections -fdata-sections -fno-stack-protector -ffile-prefix-map=$root=.")
set(CMAKE_CXX_FLAGS_INIT "-isystem $sdk/target/include/c++/v1 \${CMAKE_C_FLAGS_INIT}")
set(CMAKE_FIND_ROOT_PATH "$sdk/target" "$p" "$b/prefix")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
echo '#!/bin/sh
shift
exec "'$root'/build/tools/elf-ar" rcs "$@"' >ar
chmod +x ar
common=(-DCMAKE_TOOLCHAIN_FILE="$b/cross.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$b/prefix" -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_TESTING=OFF -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON)
"$cmake" -S "$root/reference/nghttp2-1.71.0" -B ng "${common[@]}" -DENABLE_LIB_ONLY=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Libngtcp2,Libnghttp3,Systemd,Jansson,Libevent,LibXml2,Jemalloc}=ON -DENABLE_DOC=OFF
"$cmake" --build ng --target install -j6
# PStube provides these DNS entry points in console_curl.c, outside CMake's test links.
# Omit unused MIME code and keep the console import set unchanged.
"$cmake" -S "$root/reference/curl-8.24.0" -B curl --fresh "${common[@]}" -DHAVE_GETADDRINFO=1 -DHAVE_GETADDRINFO_THREADSAFE=1 -DHAVE_FREEADDRINFO=1 -DHAVE_MEMSET_S=0 -DCURL_DISABLE_MIME=ON -DCURL_USE_PKGCONFIG=OFF -DBUILD_CURL_EXE=OFF -DBUILD_EXAMPLES=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF -DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$p" -DOPENSSL_USE_STATIC_LIBS=ON -DUSE_NGHTTP2=ON -DCURL_USE_LIBPSL=ON -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON -DCURL_BROTLI=OFF -DCURL_ZSTD=ON -DCURL_ZLIB=ON -DCURL_USE_LIBSSH2=OFF -DCURL_CA_BUNDLE=none -DCURL_CA_PATH=none
for feature in USE_NGHTTP2 HAVE_GETADDRINFO HAVE_GETADDRINFO_THREADSAFE HAVE_FREEADDRINFO USE_RESOLV_THREADED USE_OPENSSL; do
    grep -q "^#define $feature 1" curl/lib/curl_config.h || { echo "Missing $feature"; exit 1; }
done
"$cmake" --build curl --target libcurl_static -j6

