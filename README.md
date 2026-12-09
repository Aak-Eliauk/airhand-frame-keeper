# AirHand Frame Keeper

Windows 被控端的小型托盘工具。在 AirHand 远控静态桌面时，它在所选屏幕左上角持续改变一小块像素，让桌面复制能及时采到新画面，改善停顿后第一个字迟迟不回显的问题。默认只改变 **1×1 个物理像素，60 FPS**。这是独立的社区工具，适用于与官方 Issue #80 相似的现象。[问题背景](https://github.com/sqlpxc/airhand/issues/80)

[下载 Windows x64 版](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases/latest) · [English](README.en.md)

## 安装

1. 在 Releases 下载名称以 `windows-x64-setup.exe` 结尾的安装包，在 **AirHand 被控端**运行。适用于 Windows 10/11 x64，安装范围为当前用户。
2. 保留默认勾选的“登录 Windows 时在系统托盘待命”。安装完成后，任务栏通知区域会出现一个小显示器图标，也可能在隐藏图标菜单里。
3. 通过 AirHand 连接这台电脑。右击图标可查看桌面会话状态和每秒成功绘制的次数。最后一个桌面会话断开后，像素会消失，工具回到待命状态。

安装目录为 `%LOCALAPPDATA%\Programs\AirHandFrameKeeper`。同一账户再次运行安装包即可升级，已有像素设置会保留。安装版可接管本会话内以原文件名运行的便携版，首次移交时导入它的尺寸、帧率和显示器选择。GitHub Releases 也提供单文件便携版 `AirHandFrameKeeper.exe`。直接运行便携版只在本次登录有效。

## 使用

| 托盘选项 | 作用 |
| --- | --- |
| 随桌面会话自动启停 | 当前有已认证的桌面控制端时刷新。纯终端连接保持待命。 |
| 手动持续启用 / 暂停 | 手动启停。适合做打字对照或用于无法自动识别的安装方式。 |
| 像素大小 | 1×1、4×4、8×8、16×16。可先用 1×1。 |
| 目标帧率 | 30、60、120 FPS。若 30 FPS 已跟手，选它可减少采集与编码次数。 |
| 显示器 | 默认跟随主屏。远控切屏时可手动选到正在采集的屏幕。 |
| 测量此屏幕的像素变化 | 采样 6 秒，再次打开菜单可见 DXGI 实测值及提交频率。 |
| Windows 登录启动设置 | 安装版直接打开系统的“启动应用”页面，供下次登录时启用或禁用。 |

左上角的灰色像素实际可见。窗口置顶、鼠标穿透，使用禁止激活的窗口样式。每次启动进入会话自动模式。尺寸、帧率和屏幕选择只在修改时写入同目录的 `AirHandFrameKeeper.ini`。

**验证效果。** 在控制端打开同一个静态文本框，先“暂停”，停顿一两秒再敲一个字，然后切回自动模式重复。分别观察第一个字的回显和控制端状态栏的 FPS。托盘里的“提交”统计成功绘制，DXGI 测量统计本机实际采到的角落像素变化。60 Hz 输出上，即使每秒提交 120 次，实际可见变化一般也只有约 60 次。持续唤醒编码器会产生额外负载和流量，具体取决于显示器、编码器与其他画面内容。

## 卸载

在 **Windows 设置 → 应用 → 已安装的应用**（Windows 10 为“应用和功能”）中找到 **AirHand Frame Keeper**，选择“卸载”。卸载会退出安装版，清理它的程序、INI 设置、登录启动项及开始菜单快捷方式。也可直接运行安装目录下的 `Uninstall.exe`。

便携版可以在托盘选择“退出 Frame Keeper”，再删除便携 EXE 和同名 INI。仅想本次停用，可以在托盘选择“暂停”。

## 会话识别与兼容性

已验证 **AirHand 0.4.3 的 Windows 系统服务安装方式**。工具只读订阅本 Windows 会话的 AirHand 托盘状态管道，核对管道所有者，内存中解析状态快照，只保留非终端控制端的数量。无状态、格式无法识别或连接断开时会停止自动绘制，并重试连接。其他安装模式或后续版本如显示“等候 AirHand 被控端状态”，可使用手动模式。管道的状态信息不包含控制端选择的屏幕。[AirHand 托盘接口](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/winsvc/ipc.rs) · [会话结构](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/status.rs)

正常绘制复用一个小位图和可等待定时器。只有手动测量时才打开 DXGI 观察器，将目标角落的一个像素读回计数。工具在本机工作，采集结果以数值呈现，无需网络服务、管理员权限或另外安装驱动。

## 从源码构建

安装 Visual Studio 2022 C++ 桌面工具及含 C++/WinRT 的 Windows SDK。构建安装包还需要 Unicode NSIS 3（已用 3.11 验证）。在源码根目录运行：

```bat
build.cmd
build.cmd setup
```

第一条生成 `build\AirHandFrameKeeper.exe`，第二条同时生成版本化的安装包。NSIS 位于自定义目录时，将环境变量 `MAKENSIS` 指向 `makensis.exe`。发布页的 `SHA256SUMS.txt` 可用 `Get-FileHash -Algorithm SHA256` 核对下载。

## 命令行

托盘已经运行时，此命令将状态写入指定文件。会话数为 -1 表示暂时无法读取被控端状态。报告文件请使用专用文件名。

```powershell
Start-Process .\AirHandFrameKeeper.exe -ArgumentList '--status','keeper-status.txt' -WindowStyle Hidden -Wait
```

退出托盘后可做限时独立测量。参数依次为目标 FPS、边长、秒数、报告文件，可再追加显示器设备名。FPS 为 0 时测量桌面基线。

```powershell
Start-Process .\AirHandFrameKeeper.exe -ArgumentList '--probe','60','1','6','pixel-test.txt' -WindowStyle Hidden -Wait
```

安装包支持 `/S` 静默安装、`/NOLAUNCH` 本次不启动和 `/NOSTARTUP` 取消登录启动。卸载程序支持 `/S`。软件按 [MIT 许可证](LICENSE) 发布。
