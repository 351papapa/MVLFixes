# MVLFixes — shared fixes for MVL (Maxo's Vehicle Loader)

《侠盗猎车手：罪恶都市》**MVL（Maxo's Vehicle Loader）** 的共享修复插件：修复模型加载、原始节点名称、tuning 与车漆相关的问题，并通过 API 与车灯类插件（VehLights / VehLightsRemixPlus）配合。

A shared fix plugin for MVL (Maxo's Vehicle Loader) on GTA: Vice City. It fixes model loading, atomic naming, tuning and paint issues, and exposes a small API consumed by vehicle-light plugins.

## Features

- **Riot 任务结束动画卡死修复**：修正安装 MVL 的环境中已复现的 Riot 动画清理问题；淡出时设置删除标志，保留 MVL 的回调和析构流程。已集成进 MVLFixes，无需另装 `RiotAnimFix.asi`（见 `docs/RiotAnimFix.md`）。

- **解除 7z 内单文件 12 MiB 检查**：在 MVL DLL 初始化前安装（DLL load notification），避免启动扫描阶段就已拒绝超限 TXD
- **读档后恢复 MVL 扩展模型槽**：MVL 在 `CGame::InitialiseWhenRestarting` 入口过早刷新模型表，随后游戏重建会把部分槽位覆盖。插件等待玩家和世界加载完成，再重新注册 MVL archive model infos，并消费此前排队的模型请求
- **修复载具碰撞球漏检**：MVL 0.98e 的 `CCollision::ProcessColModels` 替换版在筛选 model B 球体时误用了 model A 的球表和 model B 的包围盒。插件只修正该参数设置，恢复人物与载具的完整球体碰撞，保留其余 MVL 碰撞逻辑
- **tuning 支持扩展到 `tuning99.dff`**：超出原 9 份 tuning 缓冲的文件由插件额外管理，沿用 MVL 读取/切换流程
- **修复车漆材质数量超限**：额外保存并同步更新原表容量之外的材质，避免出现绿色/粉色识别色
- **保存/恢复网格原始名称与灯光归属**：MVL/游戏预处理把网格合并到 dummy 后（如 `boot_dummy` 下的 `brake_m_ok`），仍可恢复原名供车灯插件识别
- **按真实层级组织 tuning 部件**：主部件与其下挂网格、独立附属模块（`abc_boot`、依赖模块 `ddd_boot_ccc`）按实际结构切换；维护正常/损坏/脱落状态并在切换后通知车灯插件
- **保留灯节点自身偏移并跟随父级矩阵**：`carplate` 等灯节点可为空 dummy 或带网格，位置随父级（如后保险杠）移动
- **WidescreenFix 限帧兼容修复**（见 `docs/WidescreenFix.md`）
- 其它：stinger 清理/重启、原版灯光层级、原子名读取器等（`include/` 内各模块）

## 车漆反射节点修复

已集成原 MVLEnvMapFix 功能，复用车辆渲染事件；不要同时安装独立 MVLEnvMapFix.asi。详见 [docs/EnvMapFrame.md](docs/EnvMapFrame.md)。

## Plugin API

`MVLFixes.asi` 导出 `MVLFixes_GetApi(version)`，当前为 `MVLFixesApiV1`：

```c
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

## Requirements

- GTA: Vice City 1.0 (EN) + ASI Loader + **MVL / vehmod_retail.dll 0.98e**
- 构建：Visual Studio 2022/2026、[plugin-sdk](https://github.com/DK22Pac/plugin-sdk)（MIT）

## Build

1. 设置环境变量 `PLUGIN_SDK_DIR` 指向 plugin-sdk 根目录
2. 打开 `MVLFixes.vcxproj`（无 sln，VS 可直接打开工程），选择 `Release GTA-VC | Win32` 构建
3. 产物为 `MVLFixes.asi`（含 `MVLFixes.def` 导出）

## Install

1. 退出游戏，备份已有的 `MVLFixes.asi`
2. 将 `MVLFixes.asi` 放入 `gta-vc.exe` 所在目录，由 ASI Loader 加载；保留 MVL 本身
3. 原 `MVLArchiveLimitFix.asi` 已被本插件取代，**不要重复安装**
4. 无独立 INI，满足加载条件时自动安装；更新后需重启游戏

本插件只修改进程内存，**不改写磁盘上的 `vehmod_retail.dll`**；针对已核对的 VC/MVL 二进制编写，hook 带指令匹配检查，不匹配时不强行覆盖。

## Logs

- `MVLFixes_Archive.log`：压缩包限制补丁（期望 `PASS: archive cap disabled before MVL DLL initialization`）
- `MVLFixes.log`：名称捕获/恢复与 tuning 切换（`rawReader` / `rawClumps`）

## Docs

- [docs/EnvMap-Restart-Fix.md](docs/EnvMap-Restart-Fix.md)：新游戏后车辆反射 frame 生命周期修复

- [docs/Overview.md](docs/Overview.md)（完整功能与分工说明）
- [docs/Usage.md](docs/Usage.md)
- [docs/WidescreenFix.md](docs/WidescreenFix.md)
- [docs/Legacy-Suffix-Binding-Removal.md](docs/Legacy-Suffix-Binding-Removal.md)

## Credits & License

MIT License，见 [LICENSE](LICENSE)；第三方组件见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## Collision-model pool guard on frontend exit

MVL 0.98e can destroy a static collision model when quitting the frontend
before a save has initialized CPools::ms_pColModelPool. Its membership query
dereferenced the null pool at RVA 0x6C83C (ECX == 0).

`colmodel_pool_exit.h` redirects only the destructor call at RVA 0x6BC62.
A missing pool means the model is not a pool member; MVL then follows its
existing non-pool cleanup path. A valid pool still calls the original
membership function at RVA 0x6C800. Image size and both callsite/callee bytes
must match before patching. No on-disk MVL binary is modified.

The hook installs on DLL load (before static initialization), with startup,
RenderWare initialization and game-process fallbacks. The loader callback
does not log or allocate through the CRT.

Validation: Release GTA-VC Win32 build; inspected the live redirected call
and pool-global address 0x9753C0; pool was null in the frontend. Both the
frontend Exit action and normal window-close exited with `Game closed.`
and no exception entry. This guard does not address NRC or GPU memory growth.


A save-load smoke test also rendered the boatyard normally with a non-null pool; closing that session likewise logged `Game closed.` without an exception.
