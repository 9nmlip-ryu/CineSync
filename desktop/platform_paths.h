#pragma once
#include <QtGlobal>
namespace platform {
#ifdef Q_OS_MACOS
inline constexpr auto worker="/CineSyncTransfer", ffmpeg="/ffmpeg", player="本地播放器";
#else
inline constexpr auto worker="/CineSyncTransfer.exe", ffmpeg="/ffmpeg.exe", player="PotPlayer";
#endif
}
