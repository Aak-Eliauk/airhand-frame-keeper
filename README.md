# AirHand Frame Keeper

Windows 被控端的轻量补帧工具。在 AirHand 远控静态桌面时，它在所选屏幕左上角持续改变一小块像素，让桌面复制能及时采到新画面，改善停顿后第一个字迟迟不回显的问题。默认以 **15 FPS** 更新 **1×1 个物理像素**。这是独立的社区工具，适用于与官方 Issue #80 相似的现象。[问题背景](https://github.com/sqlpxc/airhand/issues/80)

[下载 Windows x64 版](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases/latest) · [English](README.en.md)

## 安装

1. 在 Releases 下载名称以 `windows-x64-setup.exe` 结尾的安装包，在 **AirHand 被控端**运行。适用于 Windows 10/11 x64，安装范围为当前用户。
2. 在安装向导勾选所需选项：「创建桌面快捷方式」和「登录 Windows 时在系统托盘待命」。下一页可选择安装目录。全新安装默认勾选桌面快捷方式，升级会沿用桌面上已有的选择。
3. 双击桌面快捷方式、从开始菜单启动，或单击托盘图标，均可打开主窗口。登录自启时工具在托盘待命。AirHand 接入桌面会话后自动补帧，最后一个桌面会话断开后自动待命。已在 AirHand 0.4.3 Windows 服务版上验证。

默认目录为 `%LOCALAPPDATA%\Programs\AirHandFrameKeeper`。升级会沿用上次的目录和已保存的帧率。想换盘时，重新运行安装包并选择新目录即可，设置、登录启动项和快捷方式会随程序迁移。安装版可接管本会话内以原文件名运行的便携版，首次移交时导入它的尺寸、帧率和显示器选择。GitHub Releases 也提供单文件便携版 `AirHandFrameKeeper.exe`。直接运行便携版只在本次登录有效。

## 使用

「概览」显示会话状态、生效帧率、实际提交频率和正在使用的显示器。「设置」可直接点选模式、帧率和像素大小。窗口随 Windows 应用配色切换浅色或深色。关窗或按 Esc 后，工具会按当前模式继续运行。

右击托盘可以直接切换 **运行模式、显示器和目标帧率**。菜单标记当前选择，主窗口会同步显示。也可以快速暂停、恢复或退出。

| 主窗口选项 | 作用 |
| --- | --- |
| 随远控会话自动启停 | 当前有已认证的桌面控制端时刷新。纯终端连接保持待命。 |
| 手动持续启用 / 暂停 | 随时启停补帧，方便对照打字回显。 |
| 像素大小 | 1×1、4×4、8×8、16×16。可先用 1×1。 |
| 目标帧率 | 15（默认）、30、60、120 FPS。如果 15 FPS 打字已经跟手，可以用它减少绘制和编码次数。 |
| 补帧显示器 | 默认跟随主屏。远控切屏时可手动选到正在采集的屏幕。 |
| 概览 → 测量像素 | 采样 6 秒，结果直接显示在按钮旁，包括 DXGI 像素变化和实际提交频率。 |
| 登录 Windows 时启动 | 安装版可以直接勾选或取消，立即保存。便携版通过安装包启用这一功能。 |
| 设置 → 检查更新 | 手动读取项目的最新稳定版。发现新版时可选择下载安装或保存便携版。 |

左上角的灰色像素实际可见。窗口置顶、鼠标穿透，使用禁止激活的窗口样式。每次启动进入会话自动模式。尺寸、帧率和屏幕选择只在修改时写入同目录的 `AirHandFrameKeeper.ini`。

**验证效果。** 在控制端打开同一个静态文本框，先“暂停”，停顿一两秒再敲一个字，然后切回自动模式重复。分别观察第一个字的回显和控制端状态栏的 FPS。概览中的“实际提交”统计成功绘制，DXGI 测量统计本机实际采到的角落像素变化。60 Hz 输出上，即使每秒提交 120 次，实际可见变化一般也只有约 60 次。持续唤醒编码器会产生额外负载和流量，具体取决于显示器、编码器与其他画面内容。

为节省共享带宽，让大家都能流畅使用，只有确认媒体正经过作者的公共中转 `39.105.40.56:4433` 时，工具才会提醒并自动限制为 **1×1、最多 15 FPS**。路径未知、直连和其他中转均沿用所选帧率。其他中转会提醒流量消耗，可在概览中手动开启本次连接的省流量模式。[作者说明](https://www.v2ex.com/t/1258609)

## 更新和卸载

在主窗口的「设置」中选择「检查更新」。检查版本、读取 SHA-256 清单和下载软件包时，程序优先使用 HTTPS 直连，失败会尝试 Windows 当前用户的系统代理策略，支持系统配置的手动代理和 PAC。校验通过并经用户同意后，安装版执行就地升级，便携版可另存到新的文件名或目录。两条路径均不可用或校验失败时会提示重试。更新仅在手动点击时访问网络。

更新器从本项目 GitHub Releases 取稳定版本，只接受 GitHub 及其发布资源域名的 HTTPS 响应；SHA-256 用来核对下载完整性，发布包目前未作 Authenticode 签名。可在 [Releases](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases) 手动下载安装或取回旧版。

在 **Windows 设置 → 应用 → 已安装的应用**（Windows 10 为“应用和功能”）中找到 **AirHand Frame Keeper**，选择“卸载”。也可运行安装目录的 `Uninstall.exe`。卸载会退出本工具，删除程序、INI、许可文件、更新暂存包、升级暂存 EXE、卸载器、登录启动项及其启动批准记录、卸载登记、开始菜单快捷方式及安装包创建的桌面快捷方式，最后删除已空的安装目录。自行存放在安装目录的其他文件及自行下载的安装包由用户管理。

便携版可以在托盘选择“退出 Frame Keeper”，再删除便携 EXE 和同名 INI。仅想本次停用，可以在托盘选择“暂停补帧”。

## 从源码构建

安装 Visual Studio 2022 C++ 桌面工具及含 C++/WinRT 的 Windows SDK。构建安装包还需要 Unicode NSIS 3（已用 3.11 验证）。在源码根目录运行：

```bat
build.cmd
build.cmd setup
build.cmd test
```

前两条分别生成便携 EXE 和安装包。第三条运行离线测试，覆盖混合会话、64 位会话 ID、官方中转识别与帧率限制、更新代理回退和损坏下载拒绝。可另运行 `build\KeeperRegression.exe --network` 检查真实的公开 Release。NSIS 位于自定义目录时，将环境变量 `MAKENSIS` 指向 `makensis.exe`。发布页的 `SHA256SUMS.txt` 可用 `Get-FileHash -Algorithm SHA256` 核对下载。

在 Windows 桌面会话中运行 `build.cmd test-ui` 可验证读数刷新、选项同步和切页重绘。测试使用独立桌面，无需连接 AirHand。

## 命令行

托盘已经运行时，此命令将状态写入指定文件。会话数为 -1 表示暂时无法读取被控端状态。报告文件请使用专用文件名。

```powershell
Start-Process .\AirHandFrameKeeper.exe -ArgumentList '--status','keeper-status.txt' -WindowStyle Hidden -Wait
```

退出托盘后可做限时独立测量。参数依次为目标 FPS、边长、秒数、报告文件，可再追加显示器设备名。FPS 为 0 时测量桌面基线。

```powershell
Start-Process .\AirHandFrameKeeper.exe -ArgumentList '--probe','60','1','6','pixel-test.txt' -WindowStyle Hidden -Wait
```

安装包支持 `/S` 静默安装、`/NOLAUNCH` 本次不启动和 `/NOSTARTUP` 取消登录启动。`/DESKTOP` 创建桌面快捷方式，`/NODESKTOP` 取消该选项。指定目录可用 `/D=D:\Apps\AirHand Frame Keeper`，放在最后一个参数，路径包含空格时也不加引号。安装版 EXE 支持 `--startup on`、`--startup off` 和 `--startup status`，最后一个命令以退出码 0 表示已启用，1 表示已关闭。卸载程序支持 `/S`。软件按 [MIT 许可证](LICENSE) 发布。
