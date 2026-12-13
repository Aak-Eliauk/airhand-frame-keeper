# 社区工具箱的下一步

## 自定义图片遮罩

AirHand 0.4.3 的 Windows 防窥会启用虚拟显示器，再从活动显示配置中移除物理显示器。物理显示器因失去桌面信号而黑屏，远端操作虚拟屏。普通窗口只能画在活动屏幕上，因此图片遮罩需要在物理屏仍连接桌面时使用。上游已有用户提出保留显示拓扑并使用自定义图片。[AirHand 防窥说明](https://github.com/sqlpxc/airhand/blob/v0.4.3/docs/usage.zh-CN.md#防窥模式) · [Issue #99](https://github.com/sqlpxc/airhand/issues/99)

网易 UU 远程和 ToDesk 都展示了本地使用自定义隐私图片的交互。社区工具可以让用户从本机选一张 JPG 或 PNG，按比例铺在各个屏幕上，同时保留原分辨率、刷新率和窗口布局。[UU 远程公告](https://www.sina.cn/news/detail/5300679765919934.html) · [ToDesk 自定义隐私屏](https://www.todesk.com/helpcenter/questions-336.html)

在一台 Windows 被控机的主屏做了单像素对照测试。使用一块 40×28 像素的普通桌面测试窗，屏上盖着洋红色。标准 DXGI 桌面复制和 AirHand 优先使用的 `DuplicateOutput1` 都先采到了洋红色。对遮罩窗口设置 `WDA_EXCLUDEFROMCAPTURE` 后，两条路径都采到了下层绿色，再把下层改成蓝色，两者都随之变蓝。撤销属性后又采到洋红色。用预览版的自定义 PNG 遮住整个主屏后，`DuplicateOutput1` 也采到了下层两个颜色的变化，鼠标命中下层测试窗。多屏、HDR、显卡切换和显示器热插拔仍待端到端验证。[AirHand Windows 采集实现](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/host/capture/dxgi.rs) · [Microsoft 捕获排除说明](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity)

0.5.0 支持本地 JPG/PNG、图片预览和五秒试显。确认控制端效果后，可通过会话概览、隐私屏保页或托盘为本次连接开启遮罩，最后一台桌面控制端断开时自动恢复。捕获排除使用 Windows 10 2004 起支持的窗口属性。[Windows 版本说明](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity)

0.5.0-preview.1 已由用户在真实 AirHand 控制端验证选图、桌面可见、打字和断开恢复。后续预览版加入纯黑默认图、普通悬浮窗遮挡和可关闭的本机键鼠防误触。被控端用 Ctrl+Esc 退出，连接中的控制端可看到退出原因提示。0.5.0-preview.4 默认保留系统指针，支持在屏保期间切换指针隐藏。Windows 系统高层界面和独占全屏仍有遮挡限制。

## 可独立实现的增强

| 建议 | 触发和行为 | 使用场景 |
| --- | --- | --- |
| 本机连接提醒 | 允许被控端选择在首个桌面会话接入、最后一个断开时各提醒一次。 | 工具收在托盘时，也能知道这台机器正在被远控。[#186](https://github.com/sqlpxc/airhand/issues/186) |
| 显示器与虚拟屏体检 | 按需列出当前活动输出、主屏、分辨率及虚拟显示驱动状态，分别提示已连接但无可采集屏、分辨率变化等情况。 | 黑屏或双屏切换异常时，先知道该查显示器还是连接。[#191](https://github.com/sqlpxc/airhand/issues/191) · [#101](https://github.com/sqlpxc/airhand/issues/101) |
| 本地扬声器静音并恢复 | 为“连接期间仅本机静音”验证 Windows 音频回环能否继续送出声音，断开后恢复原音量并尊重用户期间的手动调整。 | 办公室里远程看视频时，避免声音从工位播放。[#171](https://github.com/sqlpxc/airhand/issues/171) |
