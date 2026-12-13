# AirHand Frame Keeper

An independent community toolbox for the **AirHand Windows host**, with static-desktop frame keeping, a picture privacy screen, monitor identification and local diagnostics. A changing pixel in the upper-left corner of the selected monitor improves typing feedback on a static desktop. The default is **one physical pixel at 15 updates per second**. [AirHand issue #80](https://github.com/sqlpxc/airhand/issues/80) · [Toolbox roadmap and privacy overlay experiments (Chinese)](ROADMAP.md)

[Download the stable Windows x64 release](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases/latest) · [简体中文](README.md)

<img src="docs/overview.png" width="738" alt="Example overview showing a direct connection with a 1×1 pixel at 15 FPS and controls to pause updates or enable the privacy screen">

## Install and use

1. Run the `windows-x64-setup.exe` release asset on the host. The installer supports English and Simplified Chinese. Choose a writable folder on the **Choose Install Location** page. The default is `%LOCALAPPDATA%\Programs\AirHandFrameKeeper`. Upgrades use the registered folder. Rerun setup and select a different folder to move the program, preferences and shortcuts while preserving your sign-in setting.
2. Select **Create a desktop shortcut** and **Start in the tray when I sign in to Windows** as desired. A fresh installation offers the desktop shortcut by default. Upgrades preserve your choice.
3. Open the app from the desktop shortcut, Start menu or tray icon. Use **会话概览** (Overview) to check the connection and live rates, pause or resume updates, and toggle the privacy screen during a session. Sign-in startup stays in the tray. Automatic mode goes idle when the last desktop controller disconnects. Session detection has been verified with the AirHand 0.4.3 Windows service installation.

Open **补帧设置** (Frame settings) to change the mode, captured monitor, pixel size or target rate. Choose automatic, continuous or paused operation, 1, 4, 8 or 16 pixels per side and 15 (default), 30, 60 or 120 FPS. Closing the window keeps the selected mode running. Right-click the tray icon to change the mode, monitor or target frame rate directly. The menu marks the current selection and stays in sync with the window. It also offers open, pause/resume and quit. The window follows the Windows light or dark app preference.

**测量像素** on Overview samples for six seconds. The result next to the button shows successful submissions and the observed DXGI pixel-change rate. The latter counts changes in one corner pixel. A 60 Hz display generally shows at most about 60 changes per second. Remote presentation and keystroke latency must be judged at the controller. Continuous capture can increase encoder use and network traffic.

The small gray marker is click-through and does not activate on update. Settings are saved beside the executable in `AirHandFrameKeeper.ini`. Select the correct monitor after switching screens in AirHand.

To conserve shared bandwidth, Frame Keeper warns and automatically limits painting to **1×1, up to 15 FPS** only when media is confirmed to be using the author's public relay at `39.105.40.56:4433`. Unknown paths, direct connections and other relays use your selected frame rate. Other relays show a traffic notice and offer an optional per-connection bandwidth saver. [Author’s note](https://www.v2ex.com/t/1258609)

Right-click the tray icon and choose **仅暂停本次连接** to pause the marker for the current connection. Simultaneous controllers share the marker. After the last one leaves, the previous mode resumes. The same menu also lets you resume early.

Under **补帧设置**, **识别显示器** shows the selected display number for two seconds while preserving input focus. **复制诊断信息** copies the toolbox version, operating mode, display dimensions, frame rates and connection counts by route. The summary uses fixed labels and numeric fields. Any clipboard synchronization already enabled on the machine may also sync this text.

## Custom privacy screen

The default screen is solid black with no text. On the host, go to **隐私屏保 → 选择图片** to choose a local JPG or PNG and see its thumbnail. Frame Keeper saves the path and reads the image locally. Choose **恢复纯黑** to restore solid black.

1. Keep the physical displays active and turn off AirHand's virtual-display privacy mode. Choose **试显 5 秒** for a five-second trial. Check that the physical displays show the picture and that you can still see, click and type on the desktop from the controller.
2. During an AirHand desktop connection, choose **开启屏保** on the Overview or Privacy page, or **开启隐私屏保** in the tray menu. The image fits each active display. On the host keyboard, hold either **Ctrl** key and tap **Esc** to restore the desktop. On the controller, choose **关闭隐私屏保** from the tray or use **Ctrl+Alt+F11** when the alternate shortcut is available.
3. The screen clears when the last desktop controller disconnects, session tracking is lost or Frame Keeper exits. Each new connection starts with the privacy screen off.

When the privacy screen closes, a four-second popup appears at the top right of each active display. It shows **隐私屏保已关闭** and the reason. Connected controllers see it in the desktop stream and can continue clicking and typing. Starting the privacy screen again dismisses the previous notice immediately.

Local input protection (**防止本机键鼠误触**) is on by default. It suppresses physical typing, clicks, mouse movement and scrolling on the ordinary desktop. Turn this setting off before starting the screen if both sides need to operate the desktop. The physical **Ctrl+Esc** shortcut works with either setting. Remote Esc, remote Ctrl+Esc and ordinary software-generated input still reach the desktop.

**隐藏被控端鼠标指针** (hide the host pointer) is off by default so the controller can follow the application's arrow, text caret and other pointer shapes. Turning it on hides the system pointer on the physical display. AirHand reads the same Windows pointer state, so some combinations of drivers and controllers may show a stale pointer or lose it. You can change this setting while the screen is active. Frame Keeper saves the choice. [Windows pointer capture in AirHand 0.4.3](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/host/capture/dxgi.rs#L608-L636)

The privacy screen moves above ordinary topmost popups as they appear. Higher-priority Windows UI, the secure desktop and exclusive full-screen content can still be visible. Windows 10 version 2004 or later is required.

For a physical screen with no desktop signal, AirHand's own privacy mode moves the desktop to a virtual display on hosts with its virtual display driver installed. Backlight power depends on the hardware. The picture screen needs the physical display to stay active. [AirHand privacy mode](https://github.com/sqlpxc/airhand/blob/v0.4.3/docs/usage.md#privacy-mode)

## Upgrade or remove

Choose **检查更新** at the bottom of the sidebar to check the latest stable GitHub Release on demand. Metadata, checksum and package requests try HTTPS directly and fall back to the current user's Windows proxy settings (static proxy or PAC). Downloads are bounded in size and verified against the release SHA-256 manifest. Only GitHub and its release asset hosts are accepted over HTTPS. After confirmation the installed copy upgrades in place, preserving preferences. The portable copy offers to save the verified file to a new location. Releases currently ship without an Authenticode signature. Manual upgrades and older versions are also available from Releases.

Use **登录 Windows 时启动** on the Frame settings page of an installed copy to toggle startup. To uninstall, choose **AirHand Frame Keeper → Uninstall** under **Settings → Apps → Installed apps** (Apps & features on Windows 10). This removes the installed program, INI, downloaded update cache, upgrade staging, license, uninstaller, startup and approval values, uninstall registration, Start menu shortcut and the installer's desktop shortcut, then removes the empty install directory. Files you added and installers you saved separately remain under your control.

The standalone `AirHandFrameKeeper.exe` asset also runs directly as a portable app. Exit it from its tray menu to remove the executable and its adjacent INI. The installer can take over a running portable copy using its original filename and import its pixel preferences on first install.

## Build

Use Visual Studio 2022 with Desktop development with C++ and a Windows SDK with C++/WinRT. From the repository root, run `build.cmd` for the x64 portable executable or `build.cmd setup` for the installer as well. The latter requires Unicode NSIS 3. If necessary, set `MAKENSIS` to the compiler's full path. Output files are in `build`. Verify release assets against `SHA256SUMS.txt`.

For unattended use the installer supports `/S`, `/NOLAUNCH`, `/NOSTARTUP`, `/DESKTOP` and `/NODESKTOP`. The last two opt in or out of the desktop shortcut. To choose a directory, pass `/D=D:\Apps\AirHand Frame Keeper` last, without quotes even when the path contains spaces. The uninstaller supports `/S`. Diagnostic command examples are in the [Chinese README](README.md#命令行). Source is available under the [MIT License](LICENSE).

Run `build.cmd test` for the offline route, policy and update-integrity regressions, or additionally run `build\KeeperRegression.exe --network` against the live public release. The installed executable supports `--startup on`, `--startup off` and `--startup status` (exit 0 when enabled, 1 when disabled).

On Windows 10 version 2004 or later, run `build.cmd test-ui` to check rate updates, selection changes, page repaints, the startup switch hit area and privacy screen teardown when desktop sessions end or change. The tests use a private desktop.
