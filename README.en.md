# AirHand Frame Keeper

A small Windows tray app for the **AirHand host**. A changing pixel in the upper-left corner of the captured monitor keeps Desktop Duplication producing frames while typing on an otherwise static desktop. The default is **one physical pixel at 60 updates per second**. This independent community project addresses the symptoms described in [AirHand issue #80](https://github.com/sqlpxc/airhand/issues/80).

[Download for Windows x64](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases/latest) · [简体中文](README.md)

## Install and use

1. Run the `windows-x64-setup.exe` release asset on the host. The installer supports English and Simplified Chinese. It installs for the current Windows user under `%LOCALAPPDATA%\Programs\AirHandFrameKeeper`.
2. Leave **Start in the tray when I sign in to Windows** selected. The app enters standby in your interactive desktop after sign-in. Look for a small monitor icon in the notification area, including hidden icons.
3. Connect to the host with AirHand. In automatic mode the marker appears when a desktop controller connects and disappears when the last controller disconnects. Terminal-only connections keep it idle.

Right-click the icon for the tray menu (Simplified Chinese). **随桌面会话自动启停** enables session detection, **手动持续启用** enables the marker manually and **暂停** pauses it. **显示器** selects the captured monitor. It follows the primary monitor by default. **像素大小** selects 1, 4, 8 or 16 physical pixels per side. **目标帧率** selects 30, 60 or 120 FPS. Try 1×1 at 60 first and compare the first keystroke after a pause with the marker on and off.

**测量此屏幕的像素变化** measures for six seconds. Reopen the menu to see successful submissions and the observed DXGI pixel-change rate. The latter counts changes in one corner pixel. A 60 Hz display generally shows at most about 60 changes per second. Remote presentation and keystroke latency must be judged at the controller. Continuous capture can increase encoder use and network traffic.

The small gray marker is click-through and does not activate on update. Settings are saved beside the executable in `AirHandFrameKeeper.ini`. Automatic detection uses the read-only tray status stream of the **AirHand 0.4.3 Windows service installation**. The app retains the number of non-terminal controllers. It goes idle on disconnect or unrecognized status and retries the local connection. Use manual mode for unsupported host installations. Select the correct monitor after switching screens in AirHand.

## Upgrade or remove

Run a newer installer over the existing installation to keep pixel settings. To change login startup, use **Windows 登录启动设置…** in the tray or **Settings → Apps → Startup**. To uninstall, choose **AirHand Frame Keeper → Uninstall** under **Settings → Apps → Installed apps** (Apps & features on Windows 10). This removes the installed executable, its settings, startup entry and Start menu shortcut.

The standalone `AirHandFrameKeeper.exe` asset also runs directly as a portable app. Exit it from its tray menu to remove the executable and its adjacent INI. The installer can take over a running portable copy using its original filename and import its pixel preferences on first install.

## Build

Use Visual Studio 2022 with Desktop development with C++ and a Windows SDK with C++/WinRT. From the repository root, run `build.cmd` for the x64 portable executable or `build.cmd setup` for the installer as well. The latter requires Unicode NSIS 3. If necessary, set `MAKENSIS` to the compiler's full path. Output files are in `build`. Verify release assets against `SHA256SUMS.txt`.

For unattended use the installer supports `/S`, `/NOLAUNCH` and `/NOSTARTUP`. The uninstaller supports `/S`. Diagnostic command examples are in the [Chinese README](README.md#命令行). Source is available under the [MIT License](LICENSE).
