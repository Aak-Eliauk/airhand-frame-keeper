# 社区工具箱的下一步

## 自定义图片遮罩

AirHand 0.4.3 的 Windows 防窥会启用虚拟显示器，再从活动显示配置中移除物理显示器。物理显示器因失去桌面信号而黑屏，远端操作虚拟屏。普通窗口只能画在活动屏幕上，因此图片遮罩需要在物理屏仍连接桌面时使用。上游已有用户提出保留显示拓扑并使用自定义图片。[AirHand 防窥说明](https://github.com/sqlpxc/airhand/blob/v0.4.3/docs/usage.zh-CN.md#防窥模式) · [Issue #99](https://github.com/sqlpxc/airhand/issues/99)

网易 UU 远程和 ToDesk 都展示了本地使用自定义隐私图片的交互。社区工具可以让用户从本机选一张 JPG 或 PNG，按比例铺在各个屏幕上，同时保留原分辨率、刷新率和窗口布局。[UU 远程公告](https://www.sina.cn/news/detail/5300679765919934.html) · [ToDesk 自定义隐私屏](https://www.todesk.com/helpcenter/questions-336.html)

在一台 Windows 被控机的主屏做了单像素对照测试。使用一块 40×28 像素的普通桌面测试窗，屏上盖着洋红色。标准 DXGI 桌面复制和 AirHand 优先使用的 `DuplicateOutput1` 都先采到了洋红色。对遮罩窗口设置 `WDA_EXCLUDEFROMCAPTURE` 后，两条路径都采到了下层绿色，再把下层改成蓝色，两者都随之变蓝。撤销属性后又采到洋红色。检查范围是这台机器的主屏和普通桌面，尚缺真实控制端、多屏、HDR、显卡切换和显示器热插拔的端到端验证。[AirHand Windows 采集实现](https://github.com/sqlpxc/airhand/blob/v0.4.3/client/src-tauri/src/host/capture/dxgi.rs) · [Microsoft 捕获排除说明](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity)

排除遮罩窗口的属性从 Windows 10 2004 开始支持。更早的系统可能把该区域采成黑块。建议先做可退出的短时预览，让用户给每块屏幕确认远端效果，再启用本地 JPG 或 PNG。会话断开或工具退出时撤下遮罩。[Windows 版本说明](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity)

普通桌面的图片遮罩保留本地键鼠操作。锁屏、UAC 安全桌面和独占全屏需要分别验证。需要覆盖安全桌面并限制本地输入时，可使用 AirHand 自带的虚拟屏防窥。Frame Keeper 0.4.0 提供补帧、识屏和诊断，图片遮罩仍在验证阶段。

## 可独立实现的增强

| 建议 | 触发和行为 | 使用场景 |
| --- | --- | --- |
| 本机连接提醒 | 允许被控端选择在首个桌面会话接入、最后一个断开时各提醒一次。 | 工具收在托盘时，也能知道这台机器正在被远控。[#186](https://github.com/sqlpxc/airhand/issues/186) |
| 显示器与虚拟屏体检 | 按需列出当前活动输出、主屏、分辨率及虚拟显示驱动状态，分别提示已连接但无可采集屏、分辨率变化等情况。 | 黑屏或双屏切换异常时，先知道该查显示器还是连接。[#191](https://github.com/sqlpxc/airhand/issues/191) · [#101](https://github.com/sqlpxc/airhand/issues/101) |
| 本地扬声器静音并恢复 | 为“连接期间仅本机静音”验证 Windows 音频回环能否继续送出声音，断开后恢复原音量并尊重用户期间的手动调整。 | 办公室里远程看视频时，避免声音从工位播放。[#171](https://github.com/sqlpxc/airhand/issues/171) |
