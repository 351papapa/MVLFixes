# 车漆环境反射节点修复

修复原先独立的 MVLEnvMapFix.asi 已合并进 MVLFixes，勿重复安装。

include/envmap_frame.h 使用既有 plugin::Events::vehicleRenderEvent.before，在绘制 MVL 车辆前将 MatFX effect=2 的环境反射帧同步为当前有效的游戏共享帧。仅更新引用，不读取失效旧帧，也不重跑会缩放反射系数的完整材质初始化。通过 MVL 0.98e 模型信息虚表筛选车型；原版车辆和其他 effect 不受此模块处理。

source/Main.cpp 的构造函数调用 mvlenv::Install()；无额外 DllMain、独立 ASI 或手写的五处 CALL 挂钩。

日志：沿用 PluginLogging.ini 的 [MVLFixes] EnableLog 开关，开启时写入 logs/MVLFixes_EnvMap.log，支持运行时共享读取。修正记录中的 preserved=1 表示纹理、颜色以及 MatFX 帧指针以外的数据均保持不变。不开日志仍执行修复。

验证：Release GTA-VC / Win32 编译通过；tests/EnvMapTests.vcxproj 验证不可访问旧指针不会被解引用，且其余材质数据及非目标 effect 保持不变。独立版本的上一轮游戏日志已记录 Buffalo（4794）的实际修正，preserved 全为 1；合并版本尚未进行新一轮实车测试。

本机 G:/plugin-sdk-master/output/lib/Plugin_VC.lib 使用 v143 14.44.35207 工具链；构建 MVLFixes 时需给 MSBuild 传入 /p:PlatformToolset=v143 /p:VCToolsVersion=14.44.35207，以免与项目默认 v145 的 LTCG 对象不兼容。该命令行覆盖不改动项目原有工具链配置。

该修复阻止已观察到的失效材质引用进入渲染器。最初使旧节点失效的调用者仍未最终定位，不能把指针同步修复描述为已经证明 MVL 本体的某个析构函数有错。
