# 背景测试程序

独立的小程序，用来决定软件的窗口背景要不要透出后面的真实内容。只在测试分支上，不进正式版。

- `backdrop.cpp`：跟 Windows 打交道的部分，单独编译成 `backdrop.dll`（需要微软的编译器）。
- `main.cpp`、`Main.qml`、`Panel.qml`：窗口和设置。界面是一张底色透明的图，取自演示“M&C 新界面”。
- “现在的壁纸毛玻璃”直接用 `desktop/ground.cpp`。
- `BackgroundTest.exe --check 目录`：在编译机上自动走一遍，存截图和占用。
