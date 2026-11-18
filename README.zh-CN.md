# MVLFixes for GTA Vice City

MVLFixes 是《侠盗猎车手：罪恶都市》的 Maxo's Vehicle Loader（MVL）修复插件，负责车辆模型加载、改装、车漆和碰撞方面的修复。它也帮助 RemixCoreVC 和兼容的车灯插件识别原版载具及 MVL 载具上的车灯节点。

## 原版载具与 MVL 载具的车灯支持

游戏预处理车辆模型时，可能会把 `brake_m_ok` 这样的灯网格合并到 `boot_dummy` 等父节点。MVLFixes 会记录原始节点名、父子层级和灯节点自身的偏移。RemixCoreVC 绑定车灯时，通过 `MVLFixes_GetApi` 读取这些信息。例如，挂在后保险杠上的牌照灯可以跟随后保险杠移动。MVL 改装件切换后，MVLFixes 也会通知 RemixCoreVC 重新绑定车灯。

## 功能

- **修复 Riot 任务结束动画卡死。** 淡出时设置动画删除标志，保留 MVL 回调和清理流程。已集成原 `RiotAnimFix.asi` 的修复。[技术说明](docs/RiotAnimFix.md)
- **解除 7z 压缩包内的 12 MiB 单文件限制。** 在 MVL 扫描压缩包前安装补丁，使较大的 TXD 可以正常加载。
- **读档后恢复 MVL 扩展模型槽。** 等待玩家和游戏世界加载完成后，重新注册压缩包模型信息并处理排队请求，避免重启流程覆盖恢复的模型槽。
- **修复载具碰撞球漏检。** 修正 MVL 0.98e 的 `CCollision::ProcessColModels` 中 Model B 的球体查找。按加载后的 DLL 基址匹配 Windows 重定位过的球表指令，恢复人物与载具间的碰撞检测。
- **改装支持扩展至 `tuning99.dff`。** 负责原 9 个改装槽之外的文件，保留 MVL 读取与切换流程，按模型层级处理部件的正常、损坏和脱落状态。
- **扩大车漆材质容量。** 更新原表容量之外的材质，避免车辆显示绿色、粉色等标记色。
- **修复车漆反射。** 已集成原 MVLEnvMapFix，在车辆渲染时处理反射节点。[技术说明](docs/EnvMapFrame.md)
- **WidescreenFix 兼容修复。** 解决限帧冲突。[技术说明](docs/WidescreenFix.md)
- **其他修复。** 包括 Stinger 清理及重启、原版车灯层级记录，以及 RenderWare 网格原始名称恢复。

## 插件 API

`MVLFixes.asi` 导出 `MVLFixes_GetApi(version)`。第 1 版向调用方提供以下函数。

```cpp
struct MVLFixesApiV1 {
    uint32_t size, version;
    bool (__cdecl* ready)();
    void (__cdecl* prepareVehicle)(CVehicle*);
    bool (__cdecl* allowMaterialChange)(RpAtomic*);
    void (__cdecl* applyVisibility)(CVehicle*);
    bool (__cdecl* subscribe)(void (__cdecl*)(CVehicle*));
    const char* (__cdecl* originalName)(RpAtomic*);
};
```

## 环境要求

- GTA Vice City 1.0 英文版、ASI Loader，以及 MVL 0.98e（`vehmod_retail.dll`）。
- 编译需 Visual Studio 2022 或 2026，以及 [plugin-sdk](https://github.com/DK22Pac/plugin-sdk)。

## 安装

1. 退出游戏并备份已有的 `MVLFixes.asi`。
2. 将 `MVLFixes.asi` 放到 `gta-vc.exe` 所在目录，由 ASI Loader 加载。保留 MVL。
3. 如果以前单独安装过 `MVLArchiveLimitFix.asi` 或 `MVLEnvMapFix.asi`，改用 `MVLFixes.asi` 内的集成修复。
4. 重启游戏。插件会自动加载，无需单独的 INI。

MVLFixes 在进程内存中检查目标指令并安装补丁。磁盘上的 `vehmod_retail.dll` 保持原样。

## 编译

1. 将 `PLUGIN_SDK_DIR` 环境变量设为 plugin-sdk 的根目录。
2. 用 Visual Studio 打开 `MVLFixes.vcxproj`，选择 `Release GTA-VC | Win32`。
3. 构建 `MVLFixes.asi`。导出函数由 `MVLFixes.def` 定义。

## 日志与资料

- `MVLFixes_Archive.log` 记录压缩包限制修复。成功时会输出 `PASS: archive cap disabled before MVL DLL initialization`。
- `MVLFixes.log` 记录网格原始名称的捕获与恢复，以及改装件切换。
- [功能概览](docs/Overview.md)
- [使用说明](docs/Usage.md)
- [重启游戏后的车辆反射修复](docs/EnvMap-Restart-Fix.md)
- [旧后缀绑定的移除](docs/Legacy-Suffix-Binding-Removal.md)

## 从主菜单退出时的碰撞模型池保护

在读档初始化 `CPools::ms_pColModelPool` 前从主菜单退出时，MVL 0.98e 可能会销毁静态碰撞模型。此时 RVA `0x6C83C` 的成员查询会访问空指针。

`colmodel_pool_exit.h` 校验 DLL 大小和指令后，重定向 RVA `0x6BC62` 的析构调用。模型池缺失时沿用 MVL 的非池对象清理路径；模型池有效时调用 RVA `0x6C800` 的原成员查询。挂钩在 DLL 加载时安装，也可在启动、RenderWare 初始化或游戏循环阶段补装。加载通知回调避免记录日志和调用 CRT 分配内存。

已用 Release GTA-VC Win32 构建验证重定向调用和 `0x9753C0` 的模型池地址。模型池为空时，从主菜单退出和关闭窗口均记录了 `Game closed.`。另一次读档测试中，模型池已初始化，船坞正常渲染并顺利退出。此修复针对碰撞模型清理。

## 许可证

[MIT License](LICENSE)。第三方组件见[第三方声明](THIRD_PARTY_NOTICES.md)。
