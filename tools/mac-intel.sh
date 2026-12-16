#!/bin/bash
# Homebrew no longer provides up-to-date Intel bottles for the transfer dependencies.
set -euo pipefail
prefix="$HOME/cine-intel"
echo "CMAKE_PREFIX_PATH=$prefix" >> "$GITHUB_ENV"
echo "PKG_CONFIG_PATH=$prefix/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig" >> "$GITHUB_ENV"
if [[ -f "$prefix/.built" ]]; then exit 0; fi
mkdir -p "$prefix" intel-src
cd intel-src
fetch() {
  local url=$1 name=$2 sha=$3
  curl --fail --retry 3 --silent --show-error --location --proto '=https' "$url" -o "$name"
  echo "$sha  $name" | shasum -a 256 -c -
}
build() {
  local src=$1
  shift
  cmake -S "$src" -B "$src/build" -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" "$@"
  cmake --build "$src/build" --parallel 4
  cmake --install "$src/build" > "$src/install.log"
}
fetch https://codeload.github.com/xiph/opus/tar.gz/refs/tags/v1.6.1 opus.tgz bf0b97ec7a65890b8db90ef94c4d6c18de12584c3085031953a10986f5917745
tar xf opus.tgz
build opus-1.6.1 -DOPUS_BUILD_SHARED_LIBRARY=ON
fetch https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0 json.tgz 4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187
tar xf json.tgz
build json-3.12.0 -DJSON_BuildTests=OFF
fetch https://archives.boost.io/release/1.89.0/source/boost_1_89_0.tar.bz2 boost.tbz 85a33fa22621b4f314f8e85e1a5e2a9363d22e4f4992925d4bb3bc631b5a0c7a
tar xf boost.tbz boost_1_89_0/boost boost_1_89_0/LICENSE_1_0.txt
mv boost_1_89_0/boost "$prefix/include/"
cp boost_1_89_0/LICENSE_1_0.txt "$prefix/"
fetch https://codeload.github.com/arvidn/libtorrent/tar.gz/refs/tags/v2.1.3 lt.tgz 305e923bba621cf02214d7f04edbb7311d68a1bd00cf92d702008956e665715c
fetch https://codeload.github.com/arvidn/try_signal/tar.gz/105cce59972f925a33aa6b1c3109e4cd3caf583d try.tgz 6f111b0d77429a8051be4faed06cf23fb03cf6ee233967c84fdd9d8d3b42ba8e
tar xf lt.tgz
tar xf try.tgz -C libtorrent-2.1.3/deps/try_signal --strip-components=1
# The desktop worker accepts BitTorrent/magnets, not browser WebRTC peers.
build libtorrent-2.1.3 -Dwebtorrent=OFF -DBoost_INCLUDE_DIR="$prefix/include" -DBoost_NO_BOOST_CMAKE=ON -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)" -DCMAKE_POLICY_DEFAULT_CMP0167=OLD
touch "$prefix/.built"
