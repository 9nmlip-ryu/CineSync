#!/bin/bash
set -euo pipefail
if [[ "$(uname -m)" == arm64 ]]; then
  brew install ninja pkgconf libtorrent-rasterbar nlohmann-json opus openssl@3
fi
if [[ ! -x "$HOME/Qt/6.8.3/macos/bin/macdeployqt" ]]; then
  python3 -m venv build-qt
  build-qt/bin/pip -q install 'aqtinstall>=3.2,<4'
  build-qt/bin/aqt install-qt mac desktop 6.8.3 clang_64 -O "$HOME/Qt" -m qtmultimedia qtwebsockets qtshadertools
fi
if [[ ! -x "$HOME/cine-tools/ffmpeg" ]]; then
  mkdir -p "$HOME/cine-tools"
  unzip -q native/FFmpeg-8.1.4-source.zip -d "$HOME/cine-tools"
  cd "$HOME/cine-tools"
  tar xf ffsrc/ffmpeg-8.1.4.tar.xz
  cd ffmpeg-8.1.4
  ./configure --disable-debug --disable-doc --disable-x86asm --disable-network --disable-autodetect \
    --disable-everything --disable-ffprobe --disable-ffplay --disable-avdevice --disable-swscale --enable-small \
    --enable-static --disable-shared --enable-ffmpeg --enable-protocol=file,pipe --enable-muxer=pcm_s16le \
    --enable-encoder=pcm_s16le --enable-demuxer=matroska,mov,mpegts,mpegps,avi,flv,ogg,mp3,wav,flac,aac,ac3,eac3,dts \
    --enable-decoder=aac,aac_latm,ac3,eac3,dca,mlp,truehd,flac,opus,vorbis,alac,mp3,mp2,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_s16be,pcm_s24be,pcm_bluray \
    --enable-parser=aac,aac_latm,ac3,dca,flac,mpegaudio,opus,vorbis,mlp,h264,hevc,av1,mpegvideo \
    --enable-filter=aresample,anull,aformat,atrim
  make -j3 ffmpeg > ../compile.log
  cp ffmpeg ../ffmpeg
fi
