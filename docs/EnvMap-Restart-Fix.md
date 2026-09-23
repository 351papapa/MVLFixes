# 新游戏重置后的车辆环境反射 frame 修复（2026-09-24）

## 问题与现场

开始新游戏后，MVL 缓存车辆材质可能保留已经失效的环境反射 frame，导致 VC 1.0 在 RwFrameGetLTM 的 0x644D8B 访问无效内存。完整转储中，正在绘制的实体为模型 4794（Buffalo，buffalos.7z）；两个材质引用 frame 1B51ACFC，而当前共享 frame 为 1B726B38。fastman92 的最后加载文件 kaufman.dff 不是该渲染实体的证据。

需要区分：完整 CGame::Shutdown 会释放共享 frame，ShutDownForRestart 函数本身没有直接调用该函数。本次用户在菜单选择新游戏后，日志确认实际走到了完整 shutdown 回调并替换共享节点；不能只根据一个函数名推断完整流程。实现同时覆盖实际 frame 构造/析构和两条清理路径。

## 实现

新增 include/envmap_restart.h 与 envmap_restart_policy.h，在 attachRwPluginsEvent 注册材质插件 0x4D564546 和零附加数据的 frame 生命周期插件 0x4D564547。

- 每个材质附加 12 字节状态，构造/析构维护存活材质链表；材质复制仅继承待恢复标记，不复制链表关系。
- frame 构造/析构维护存活地址注册表，反射绘制及普通新游戏清理前标记材质引用的 frame。实际析构一个被引用的 frame 时，在其地址被复用前解除相关材质绑定；不解引用失效地址。
- 普通重置入口 0x4A47F4 在世界清理前检查缓存和未绘制材质；绘制入口同时检测未登记为存活的 frame，处理漏过此前可见性检查的绑定。合法且存活的自定义 frame 保持原样。
- 在 0x4A4AA3 调用 ShutdownEnvironmentMaps 前，遍历存活材质，只解除 MatFX ENVMAP 槽中与当前共享 frame 完全相同的绑定，并记录待恢复槽位。不会解引用即将过期的 frame。
- 在环境反射绘制入口 0x6765C8 和 bump+env 路径 0x675ABD 前，恢复待处理材质到当前存活的共享 frame。未创建有效共享节点时保留 null，使用原生空 frame 路径，待后续绘制再恢复。已销毁自定义节点无法恢复原有变换，此处使用共享默认反射作为降级。
- 自定义 frame、贴图、反射系数和 alpha 参数不变；待恢复期间其他代码明确修改绑定/效果类型时，保留该修改。
- 正常反射绘制对两个效果槽进行存活表查询，不逐帧遍历全部模型。重置和被材质引用的 frame 析构时才遍历材质链表。旧 frame 仍由原版正常释放。
- 四个调用点检查原始五字节指令，不支持的布局不安装补丁。

不能再次调用完整 SetDefaultEnvironmentMapCB：该回调会修改反射系数，连续重置会累积变化。

## 构建与测试

使用 MVLFixes.vcxproj，Release GTA-VC / Win32，PLUGIN_SDK_DIR=I:\plugin-sdk。测试源 tests/envmap_restart.cpp，通过 include 路径指定项目 include 文件夹。

单元测试覆盖：旧节点解除、重复清理、节点暂缺、克隆待恢复状态、连续换代、两个效果槽、显式自定义修改、反射系数与贴图保持。

Release 编译与上述单元测试通过（仅已有 SDK 编码及 fopen 弃用警告）。启动进入存档；用户手动完成一次菜单新游戏及 Alt+3 刷车，画面可见 Buffalo，未出现 0x644D8B 崩溃。

第一轮日志：旧共享 frame=1B580F6C，shutdown 前解除 97 个材质绑定；刷车后 FIRST render 将保留材质恢复到新 frame=1B770540。日志只打印本轮第一次恢复，不代表只修复了一个材质。

完整内存核对：Buffalo 模型 4794 的缓存 clump 有 67 个 atomic、29 个带环境反射的独立材质；20 个绑定当前有效共享节点，9 个保持 frame=null、pending=1，等待对应几何被绘制。没有仍指向旧 frame 的绑定；反射 coefficient 均为 0x3E51EB85。未绘制材质延迟恢复是设计行为。快照采集与用户刷车回复并发，两个快照都已包含恢复后的部分材质，不将它们误报为严格的刷车前/后差分。

第二轮用户再次完成新游戏及 Alt+3 刷车：旧共享 frame=1B88DCFC，shutdown 前解除 97 个绑定，首次绘制恢复到新 frame=1BAB45E8；核对时游戏与 Bridge 均响应，fastman92 日志未记录新异常。两轮之间游戏进程曾重新启动，因此结论是两次进程内新游戏后刷车通过，不等同于同一进程连续两次新游戏已验证。

## 部署与回退

仅替换游戏目录 MVLFixes.asi，不更换 DXVK 或磁盘上的 vehmod_retail.dll，不修改模型及存档。

旧 ASI 备份：backup/mvl_envmap_restart_20260924/MVLFixes.asi。

当前修订版 SHA-256：C3BF5C2B4C1A6BA12855DE78481E979A1FED221D621BDDC05D6D82FC298F69ED。

日志 logs/MVLFixes_EnvMap.log 遵循 PluginLogging.ini 的 [MVLFixes] EnableLog。关键记录：INSTALLED、BEFORE shutdown（detached 数量）、FIRST render（恢复开始）。诊断结束后恢复原有日志开关。

首版测试在进入暂停菜单时遇到另外的 Bridge 等待，游戏线程栈位于 D3D8/D3D9 Bridge，未发生本次 frame 异常且尚未进入重置回调。转储保存于 Codex 工作目录 outputs/envmap-test-menu-hang；本补丁不宣称修复该等待。

此补丁针对反射 frame 的失效生命周期；不宣称修复任意内存破坏，也不涉及此前 DXVK 灯光调试互斥锁卡死。
