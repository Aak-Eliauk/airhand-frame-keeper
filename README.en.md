# AirHand Frame Keeper

A small Windows tray app for the **AirHand host**. A changing pixel in the upper-left corner of the captured monitor keeps Desktop Duplication producing frames while typing on an otherwise static desktop. The default is **one physical pixel at 60 updates per second**. This independent community project addresses the symptoms described in [AirHand issue #80](https://github.com/sqlpxc/airhand/issues/80).

[Download for Windows x64](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases/latest) · [简体中文](README.md)

## Install and use

1. Run the `windows-x64-setup.exe` release asset on the host. The installer supports English and Simplified Chinese. It installs for the current Windows user under `%LOCALAPPDATA%\Programs\AirHandFrameKeeper`.
2. Leave **Start in the tray when I sign in to Windows** selected. The app enters standby in your interactive desktop after sign-in. Look for a small monitor icon in the notification area, including hidden icons.
3. Connect to the host with AirHand. The tray shows the latest observed media path for active desktop sessions and the effective drawing rate. Automatic mode goes idle when the last desktop controller disconnects. Terminal-only connections keep it idle.

Right-click the icon for the tray menu (Simplified Chinese). **随桌面会话自动启停** enables session detection, **手动持续启用** enables the marker manually and **暂停** pauses it. **显示器** selects the captured monitor. It follows the primary monitor by default. **像素大小** selects 1, 4, 8 or 16 physical pixels per side. **目标帧率** selects 30, 60 or 120 FPS. Try 1×1 at 60 first and compare the first keystroke after a pause with the marker on and off.

**测量此屏幕的像素变化** measures for six seconds. Reopen the menu to see successful submissions and the observed DXGI pixel-change rate. The latter counts changes in one corner pixel. A 60 Hz display generally shows at most about 60 changes per second. Remote presentation and keystroke latency must be judged at the controller. Continuous capture can increase encoder use and network traffic.

The small gray marker is click-through and does not activate on update. Settings are saved beside the executable in `AirHandFrameKeeper.ini`. Select the correct monitor after switching screens in AirHand.

## Direct and relayed video

Direct video uses the host's upload and the controller's download. A relay also has to receive and forward that video. A connection to the upstream signaling server can coexist with direct media. The AirHand author described the rented default relay as a free public test service. Frame Keeper recognizes the default endpoint or pinned fingerprint shipped in the official 0.4.3 binaries. Other servers have unverified ownership. [Author's note](https://www.v2ex.com/t/1258609) · [Upstream media selector](https://github.com/sqlpxc/airhand/blob/v0.4.3/crates/airhand-link/src/direct/host.rs)

| Observed desktop media path | Effective behavior |
| --- | --- |
| Every session confirmed direct | Your chosen pixel size and 30, 60 or 120 FPS. |
| Any confirmed relay on the upstream default or on a server with missing identity | Notify and pause the marker. Resume once the current paths allow it. |
| A confirmed relay on another endpoint | Notify and limit painting to 1×1 at 15 FPS. |
| A session with unknown path | Limit to 1×1 at 15 FPS and notify if the state persists. Select Pause for zero extra painting. |
| No desktop sessions / status unavailable | Automatic mode stays idle. Manual mode permits unrestricted local tests with confirmed zero sessions and caps an unavailable host at 15 FPS. |

All controllers share one desktop. The strictest applicable limit wins and also applies to manual mode and command-line probes. The FPS limit controls local painting. Network bitrate depends on AirHand's encoder and the desktop content.

For the **AirHand 0.4.3 Windows service installation**, the app subscribes to the local read-only tray pipe and checks its owner. AirHand exposes desktop session IDs there. While desktop sessions are active, Frame Keeper listens to the per-session Windows DBWIN channel, filters by the agent PID from that pipe, and matches the agent's media-selection messages to active session IDs. It discards raw messages and never writes or uploads peer identities or control codes. A reader already using the channel, late startup, filtering by AirHand's log level, and upstream format changes can leave the path unknown until another event. Disconnects clear cached paths. [Upstream status pipe](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/winsvc/ipc.rs)

## Upgrade or remove

Select **检查 GitHub 更新…** to check the latest stable GitHub Release on demand. Metadata, checksum and package requests try HTTPS directly and fall back to the current user's Windows proxy settings (static proxy or PAC). Downloads are bounded in size and verified against the release SHA-256 manifest. Only GitHub and its release asset hosts are accepted over HTTPS. After confirmation the installed copy upgrades in place, preserving preferences. The portable copy offers to save the verified file to a new location. Releases currently ship without an Authenticode signature. Manual upgrades and older versions are also available from Releases.

Use **登录 Windows 时启动** in the installed tray menu to toggle startup. To uninstall, choose **AirHand Frame Keeper → Uninstall** under **Settings → Apps → Installed apps** (Apps & features on Windows 10). This removes the installed program, INI, downloaded update cache, upgrade staging, license, uninstaller, startup and approval values, uninstall registration and Start menu shortcut, then removes the empty install directory. Files you added and installers you saved separately remain under your control.

The standalone `AirHandFrameKeeper.exe` asset also runs directly as a portable app. Exit it from its tray menu to remove the executable and its adjacent INI. The installer can take over a running portable copy using its original filename and import its pixel preferences on first install.

## Build

Use Visual Studio 2022 with Desktop development with C++ and a Windows SDK with C++/WinRT. From the repository root, run `build.cmd` for the x64 portable executable or `build.cmd setup` for the installer as well. The latter requires Unicode NSIS 3. If necessary, set `MAKENSIS` to the compiler's full path. Output files are in `build`. Verify release assets against `SHA256SUMS.txt`.

For unattended use the installer supports `/S`, `/NOLAUNCH` and `/NOSTARTUP`. The uninstaller supports `/S`. Diagnostic command examples are in the [Chinese README](README.md#命令行). Source is available under the [MIT License](LICENSE).

Run `build.cmd test` for the offline route, policy and update-integrity regressions, or additionally run `build\KeeperRegression.exe --network` against the live public release. The installed executable supports `--startup on`, `--startup off` and `--startup status` (exit 0 when enabled, 1 when disabled).
