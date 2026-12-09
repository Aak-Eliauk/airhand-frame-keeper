# AirHand Frame Keeper

Windows 被控端的小型托盘工具。在 AirHand 远控静态桌面时，它在所选屏幕左上角持续改变一小块像素，让桌面复制能及时采到新画面，改善停顿后第一个字迟迟不回显的问题。默认只改变 **1×1 个物理像素，60 FPS**。这是独立的社区工具，适用于与官方 Issue #80 相似的现象。[问题背景](https://github.com/sqlpxc/airhand/issues/80)

[下载 Windows x64 版](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases/latest) · [English](README.en.md)

## 安装

1. 在 Releases 下载名称以 `windows-x64-setup.exe` 结尾的安装包，在 **AirHand 被控端**运行。适用于 Windows 10/11 x64，安装范围为当前用户。
2. 保留默认勾选的“登录 Windows 时在系统托盘待命”。安装完成后，任务栏通知区域会出现一个小显示器图标，也可能在隐藏图标菜单里。
3. 通过 AirHand 连接这台电脑。右击图标可查看桌面会话数、最近观察到的视频路径、实际生效的像素大小和刷新频率。最后一个桌面会话断开后，自动模式回到待命状态。

安装目录为 `%LOCALAPPDATA%\Programs\AirHandFrameKeeper`。同一账户再次运行安装包即可升级，已有像素设置会保留。安装版可接管本会话内以原文件名运行的便携版，首次移交时导入它的尺寸、帧率和显示器选择。GitHub Releases 也提供单文件便携版 `AirHandFrameKeeper.exe`。直接运行便携版只在本次登录有效。

## 使用

| 托盘选项 | 作用 |
| --- | --- |
| 随桌面会话自动启停 | 当前有已认证的桌面控制端时刷新。纯终端连接保持待命。 |
| 手动持续启用 / 暂停 | 做本地打字对照；手动模式和命令行测量同样受流量保护。 |
| 像素大小 | 1×1、4×4、8×8、16×16。可先用 1×1。 |
| 目标帧率 | 30、60、120 FPS。若 30 FPS 已跟手，选它可减少采集与编码次数。 |
| 显示器 | 默认跟随主屏。远控切屏时可手动选到正在采集的屏幕。 |
| 测量此屏幕的像素变化 | 采样 6 秒，再次打开菜单可见 DXGI 实测值及提交频率。 |
| 登录 Windows 时启动 | 安装版可以直接勾选或取消，立即保存。便携版通过安装包启用这一功能。 |
| 检查 GitHub 更新… | 手动读取项目的最新稳定版。发现新版时可选择下载安装或保存便携版。 |

左上角的灰色像素实际可见。窗口置顶、鼠标穿透，使用禁止激活的窗口样式。每次启动进入会话自动模式。尺寸、帧率和屏幕选择只在修改时写入同目录的 `AirHandFrameKeeper.ini`。

**验证效果。** 在控制端打开同一个静态文本框，先“暂停”，停顿一两秒再敲一个字，然后切回自动模式重复。分别观察第一个字的回显和控制端状态栏的 FPS。托盘里的“提交”统计成功绘制，DXGI 测量统计本机实际采到的角落像素变化。60 Hz 输出上，即使每秒提交 120 次，实际可见变化一般也只有约 60 次。持续唤醒编码器会产生额外负载和流量，具体取决于显示器、编码器与其他画面内容。

## 视频路径与中转流量

直连和中转都会消耗被控端上行、控制端下行。中转还要由服务器接收并转发视频。选用默认服务器只说明它参与信令；媒体可以另外走 P2P。上游作者曾说明自己租用服务器，免费开放测试。识别依据是官方 0.4.3 发布包中的默认端点或固定证书指纹。其他端点的运营方无法据此判断。[作者说明](https://www.v2ex.com/t/1258609) · [上游构建配置](https://github.com/sqlpxc/airhand/blob/v0.4.3/docs/building.zh-CN.md)

| 托盘观察到的情况 | 补帧行为 |
| --- | --- |
| 所有桌面会话均已确认媒体直连 | 按所选尺寸和 30、60 或 120 FPS 绘制。 |
| 任一桌面会话已确认中转，服务器匹配上游默认部署，或缺少服务器信息 | 暂停绘制并提示。之后全部恢复直连时自动恢复所选设置。 |
| 已确认中转，使用其他服务器 | 提示两端及中转流量，限制为 1×1、15 FPS。 |
| 有桌面会话，尚未确认其视频路径 | 限制为 1×1、15 FPS；持续未知时提示。要避免任何额外补帧流量，可在托盘选“暂停”。 |
| 无桌面会话，或无法读取被控端状态 | 自动模式待命。手动模式下，确认零会话时可按所选频率本地测试；状态不可读时上限为 15 FPS。 |

多控制端共用同一块屏幕，取最严格的限制。15 FPS 是本地绘制上限，额外带宽取决于画面、编码器、AirHand 的帧率等设置。

## 更新和卸载

在托盘选择“检查 GitHub 更新…”。检查版本、读取 SHA-256 清单和下载软件包时，程序优先使用 HTTPS 直连，失败会尝试 Windows 当前用户的系统代理策略，支持系统配置的手动代理和 PAC。校验通过并经用户同意后，安装版执行就地升级，便携版可另存到新的文件名或目录。两条路径均不可用或校验失败时会提示重试。更新仅在手动点击时访问网络。

更新器从本项目 GitHub Releases 取稳定版本，只接受 GitHub 及其发布资源域名的 HTTPS 响应；SHA-256 用来核对下载完整性，发布包目前未作 Authenticode 签名。可在 [Releases](https://github.com/Aak-Eliauk/airhand-frame-keeper/releases) 手动下载安装或取回旧版。

在 **Windows 设置 → 应用 → 已安装的应用**（Windows 10 为“应用和功能”）中找到 **AirHand Frame Keeper**，选择“卸载”。也可运行安装目录的 `Uninstall.exe`。卸载会退出本工具，删除程序、INI、许可文件、更新暂存包、升级暂存 EXE、卸载器、登录启动项及其启动批准记录、卸载登记、开始菜单快捷方式，最后删除已空的安装目录。自行存放在安装目录的其他文件及自行下载的安装包由用户管理。

便携版可以在托盘选择“退出 Frame Keeper”，再删除便携 EXE 和同名 INI。仅想本次停用，可以在托盘选择“暂停”。

## 会话识别与兼容性

适配 **AirHand 0.4.3 的 Windows 系统服务安装方式**。工具只读订阅本登录会话的 AirHand 托盘管道，核对其所有者并读取被控端进程 ID，只关联非终端桌面会话。管道未提供媒体路径或被采集的屏幕。有活动桌面会话时，工具通过 Windows 本会话的 DBWIN 调试输出通道，先按被控端 PID 过滤，再将已知的媒体换路事件与当前会话 ID 对应。原始消息、对端身份和控制码均不写入文件、不上传。通道已被 DebugView 等程序占用时会退让。中途启动、日志级别过滤或上游格式变化都可能使路径显示“未知”，直到观察到新的有效事件。会话离开或状态管道断开时丢弃旧的路径记录。[托盘接口](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/winsvc/ipc.rs) · [媒体选路](https://github.com/sqlpxc/airhand/blob/v0.4.3/crates/airhand-link/src/direct/host.rs)

正常绘制复用一个小位图和可等待定时器。只有手动测量时才打开 DXGI 观察器，将目标角落的一个像素读回计数。工具在本机工作，采集结果以数值呈现，无需网络服务、管理员权限或另外安装驱动。

## 从源码构建

安装 Visual Studio 2022 C++ 桌面工具及含 C++/WinRT 的 Windows SDK。构建安装包还需要 Unicode NSIS 3（已用 3.11 验证）。在源码根目录运行：

```bat
build.cmd
build.cmd setup
build.cmd test
```

前两条分别生成便携 EXE 和安装包。第三条运行离线测试，覆盖混合会话、64 位会话 ID、保守限流、更新代理回退和损坏下载拒绝。可另运行 `build\KeeperRegression.exe --network` 检查真实的公开 Release。NSIS 位于自定义目录时，将环境变量 `MAKENSIS` 指向 `makensis.exe`。发布页的 `SHA256SUMS.txt` 可用 `Get-FileHash -Algorithm SHA256` 核对下载。

## 命令行

托盘已经运行时，此命令将状态写入指定文件。会话数为 -1 表示暂时无法读取被控端状态。报告文件请使用专用文件名。

```powershell
Start-Process .\AirHandFrameKeeper.exe -ArgumentList '--status','keeper-status.txt' -WindowStyle Hidden -Wait
```

退出托盘后可做限时独立测量。参数依次为目标 FPS、边长、秒数、报告文件，可再追加显示器设备名。FPS 为 0 时测量桌面基线。

```powershell
Start-Process .\AirHandFrameKeeper.exe -ArgumentList '--probe','60','1','6','pixel-test.txt' -WindowStyle Hidden -Wait
```

安装包支持 `/S` 静默安装、`/NOLAUNCH` 本次不启动和 `/NOSTARTUP` 取消登录启动。安装版 EXE 支持 `--startup on`、`--startup off` 和 `--startup status`，最后一个命令以退出码 0 表示已启用，1 表示已关闭。卸载程序支持 `/S`。软件按 [MIT 许可证](LICENSE) 发布。
