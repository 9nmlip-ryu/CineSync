#!/bin/bash
set -euo pipefail
root="$PWD"
qt="$HOME/Qt/6.8.3/macos"
cd build
app="$PWD/CineSync.app"
mac="$app/Contents/MacOS"
lib="$app/Contents/Frameworks"
res="$app/Contents/Resources"
mkdir -p "$lib" "$res/Licenses" CineSync.iconset
cp ffmpeg "$mac/ffmpeg"
cp "$root"/native/LICENSE-{Opus,libtorrent,FFmpeg}.txt "$root/LICENSE-Mumble.txt" "$res/Licenses/"
if [[ "$(uname -m)" == x86_64 ]]; then
  cp -L "$HOME/cine-intel/lib/libopus.0.dylib" "$lib/"
  cp "$HOME/cine-intel/LICENSE_1_0.txt" "$res/Licenses/Boost.txt"
else
  cp -L "$(brew --prefix opus)/lib/libopus.0.dylib" "$lib/"
fi
curl --fail --retry 3 -sS -o rnnoise.tgz https://codeload.github.com/xiph/rnnoise/tar.gz/refs/tags/v0.1.1
echo '1641712c9ae31f3b364e8b2f2e0ec3ce24330e76055c151f695941b0ea5d3987  rnnoise.tgz' | shasum -a 256 -c -
tar xf rnnoise.tgz
cp rnnoise-0.1.1/COPYING "$res/Licenses/RNNoise.txt"
clang -dynamiclib -O2 -DRNNOISE_BUILD -Irnnoise-0.1.1/include -Irnnoise-0.1.1/src rnnoise-0.1.1/src/*.c -o "$lib/librnnoise.dylib"
./CineSyncIcons "$root" "$PWD/mark.png"
for size in 16 32 128 256 512; do
  sips -z "$size" "$size" "$PWD/mark.png" --out "CineSync.iconset/icon${size}x${size}.png" >/dev/null
  sips -z "$((size*2))" "$((size*2))" "$PWD/mark.png" --out "CineSync.iconset/icon${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns CineSync.iconset -o "$res/CineSync.icns"
"$qt/bin/macdeployqt" "$app" -qmldir="$root/desktop" -executable="$mac/worker/CineSyncTransfer" -verbose=1
# macdeployqt collects the full SQL driver set. The library uses SQLite only.
mkdir -p unused-sql
for driver in "$app"/Contents/PlugIns/sqldrivers/*.dylib; do
  if [[ -f "$driver" && "${driver##*/}" != libqsqlite.dylib ]]; then
    mv "$driver" unused-sql/
  fi
done
test -f "$app/Contents/PlugIns/sqldrivers/libqsqlite.dylib"
python3 "$root/tools/mac-libs.py" "$app"
codesign --force --deep --sign - "$app"
codesign --verify --strict --deep --verbose=2 "$app"
mkdir -p image
ditto "$app" image/CineSync.app
ln -s /Applications image/Applications
disk="$PWD/CineSync-v1.0.0-macOS-$(uname -m).dmg"
hdiutil create -quiet -srcfolder image -volname CineSync -fs HFS+ -format UDZO "$disk"
hdiutil verify "$disk"
mount="$PWD/mounted"
hdiutil attach "$disk" -mountpoint "$mount" -readonly -nobrowse
detach_image() {
  for attempt in 1 2 3; do
    hdiutil detach "$mount" && return 0
    sleep 2
  done
  return 1
}
trap detach_image EXIT
codesign --verify --deep --strict "$mount/CineSync.app"
# The shipped Mac application uses Cocoa. Do not inherit a development Qt plugin path.
unset QT_PLUGIN_PATH QML2_IMPORT_PATH DYLD_LIBRARY_PATH DYLD_FRAMEWORK_PATH
export QT_QPA_PLATFORM=cocoa QT_QUICK_BACKEND=software
"$mount/CineSync.app/Contents/MacOS/CineSync" --smoke
"$mount/CineSync.app/Contents/MacOS/CineSync" --smoke-bt
"$mount/CineSync.app/Contents/MacOS/CineSync" --smoke-media
shasum -a 256 "$disk"
