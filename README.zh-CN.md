# MVLFixes for GTA Vice City

MVLFixes 修复 Maxo's Vehicle Loader（MVL）的车辆加载、改装、车漆、反射和碰撞检测，也帮助 RemixCoreVC 识别原版和 MVL 载具的车灯并绑定到相应部件。

## 车灯

游戏预处理车辆模型时，MVLFixes 会保留车灯节点的原名、层级和局部偏移。RemixCoreVC 用这些信息把车灯绑定到正确的部件，例如让牌照灯跟随后保险杠移动。MVL 改装件切换后，MVLFixes 会通知 RemixCoreVC 刷新车灯绑定。[车灯 API](include/mvl_fixes_api.h)

## 其他功能

- 支持加载较大的 7z 压缩包条目，并在读档后恢复 MVL 模型槽。
- 支持改装文件至 `tuning99.dff`，并修复车漆材质和反射。
- 修复载具碰撞检测、Riot 任务结束时的清理问题，以及 WidescreenFix 限帧兼容问题。

## 安装

把 `MVLFixes.asi` 放到 GTA Vice City 目录，和 `gta-vc.exe` 放在一起。

## 环境要求

GTA Vice City 1.0 英文版、ASI Loader 和 MVL 0.98e。

## 编译

将 `PLUGIN_SDK_DIR` 设为 [plugin-sdk](https://github.com/DK22Pac/plugin-sdk) 的根目录，在 Visual Studio 中用 `Release GTA-VC | Win32` 构建 `MVLFixes.vcxproj`。

## 许可证

[MIT 许可证](LICENSE) · [第三方声明](THIRD_PARTY_NOTICES.md)
