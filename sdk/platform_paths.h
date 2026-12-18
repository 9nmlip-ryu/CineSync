#pragma once
#include <QtGlobal>
namespace platform {
#ifdef Q_OS_MACOS
inline constexpr auto ffmpeg="/ffmpeg", player="本地播放器";
#else
inline constexpr auto ffmpeg="/ffmpeg.exe", player="PotPlayer";
#endif
}
