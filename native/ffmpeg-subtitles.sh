#!/usr/bin/env bash
# Run in the extracted ffmpeg-8.1.4 directory with MinGW-w64 and a POSIX shell.
set -e
bash ./configure --arch=x86_64 --target-os=mingw32 --enable-cross-compile --cc=gcc --disable-pthreads \
  --ar=ar --ranlib=ranlib --strip=strip --nm=nm --windres=windres --enable-w32threads \
  --disable-debug --disable-doc --disable-x86asm --disable-inline-asm --disable-network --disable-autodetect \
  --disable-everything --disable-ffprobe --disable-ffplay --disable-avdevice --disable-swscale --enable-small \
  --enable-static --disable-shared --enable-ffmpeg --enable-protocol=file,pipe --enable-muxer=pcm_s16le,srt,ass,webvtt,sup \
  --enable-encoder=pcm_s16le,srt --enable-demuxer=matroska,mov,mpegts,mpegps,avi,flv,ogg,mp3,wav,flac,aac,ac3,eac3,dts \
  --enable-decoder=mov_text,aac,aac_latm,ac3,eac3,dca,mlp,truehd,flac,opus,vorbis,alac,mp3,mp2,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_s16be,pcm_s24be,pcm_bluray \
  --enable-parser=aac,aac_latm,ac3,dca,flac,mpegaudio,opus,vorbis,mlp,h264,hevc,av1,mpegvideo \
  --enable-filter=aresample,anull,aformat,atrim --extra-cflags="-ffunction-sections -fdata-sections -Os" --extra-ldflags="-s -static"
mingw32-make -j6 SHELL=sh.exe ffmpeg.exe
