#pragma once
// The part of the test that talks to Windows: what stands behind the window, seen
// through it. Built by itself because Microsoft's headers for it need their compiler.
#include <windows.h>
#ifdef BACKDROP_BUILD
#define BACKDROP_API extern "C" __declspec(dllexport)
#else
#define BACKDROP_API extern "C" __declspec(dllimport)
#endif

enum BackdropKind {
    BackdropNone=0,
    BackdropReal=1,         // composition's host backdrop: the real picture behind, already blurred by Windows
    BackdropAcrylic=2,      // the ready-made material of Windows 11
    BackdropBlur=3          // the undocumented plain blur
};
struct BackdropLook {
    int kind;
    float blur;             // extra blur in pixels on top of the one of Windows, 0: none (kind 1)
    int whole;              // 0: only the side bar and the title bar (kind 1)
    int trial;              // for the check: 1 the older permission, 2 the brush of the own window, 4 the frame drawn in
    int side,top;           // their size in pixels
};
struct BackdropLoad {double gpuAll,gpuDwm,gpuSelf,cpuDwm,cpuSelf;};     // per cent, negative: not known

// Before the first window: lets the interface be drawn above the backdrop.
BACKDROP_API long __stdcall backdropStart();
BACKDROP_API long __stdcall backdropShow(HWND window,const BackdropLook *look);
// Before the program ends.
BACKDROP_API void __stdcall backdropStop();
// Averages since the call before.
BACKDROP_API long __stdcall backdropLoad(BackdropLoad *load);
// Windows build, graphics card, transparency effects, power saving; one line each.
BACKDROP_API void __stdcall backdropSystem(wchar_t *text,int room);
