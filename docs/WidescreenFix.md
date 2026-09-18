# MVLFixes：新版 WidescreenFix 限帧兼容修复

2026-09-13。保留原 MVLFixes 的模型、节点、tuning 与材质修复及导出接口。

新增 `widescreen_compat.h`，由 `source/Main.cpp` 启动。支持本次核对的 VC 1.0 retail EXE 与 MVL 0.99D retail DLL。

## 修复方式

MVL 初始化末尾的 RVA `0x7C73C` 原本将游戏地址 `0x60047E` 写成 `90 90`，覆盖新版 WidescreenFix 的 `EB 1C`。新版关闭限帧又会将原版 `maxFPS` 写为 0，导致原版主循环计算 `1000 / 0`，跳过所有游戏更新。

MVLFixes 将 MVL 的这条写入指令接到一个兼容处理函数，运行时识别新版 WidescreenFix：

- 新版已初始化：保留 `EB 1C`，不会重新启用原版检查。
- 新版已映射、尚未初始化：保留 `74 1C`，让新版仍能找到自己的原版特征码。
- MVL 已先运行、新版才加载：在新 ASI 初始化前恢复 `74 1C`。
- MVLFixes 后加载，两个插件均已初始化：当已核对的 WidescreenFix 拥有 Idle 调用点时，将 MVL 的 `90 90` 修回完整 `EB 1C`。
- 没有识别到新版：保留 MVL 原来的 SI 写入行为。
- 未知分支、MVL 指令版本不匹配：拒绝盲目覆盖。

没有后台轮询线程，不依靠游戏更新事件修复卡死。DLL 通知只进行有界内存检查及补丁；文件日志放在正常游戏事件中。钩子保留整数寄存器、标志及 FXSAVE/FXRSTOR 浮点/SIMD 状态。

识别通过模块名和新版两个特征字符串进行；不是对所有未来 WidescreenFix 版本的兼容承诺。当前同一新版 ASI 若启用其内置 Legacy 模式，仍可被识别为新版文件；在尚无新版 Idle hook 时只恢复原版条件跳转，不会强制启用新版限帧器。

## 安装

使用现有 ASI Loader，每个游戏目录只放一份 MVLFixes.asi：

- K 盘当前 Loader 设置 `LoadFromScriptsOnly=1`，所以放在 `scripts\MVLFixes.asi`。
- J 盘替换根目录已有 `MVLFixes.asi`。

不需要修改磁盘上的 WidescreenFix ASI、INI 或 MVL DLL。撤销时恢复备份的旧 MVLFixes；K 盘如果原本没有它，移除新装的这一个 ASI 即可。

## 日志

ASI 所在目录生成 `MVLFixes_Widescreen.log`。关键字段：

- `installed=1`：MVL 初始化写入钩子已安装。
- `modern_wsf=1`：识别到新版。
- `status=3`：保留/恢复了新版的绕过跳转。
- `branch=1CEB`：内存的两个字节是 `EB 1C`（按小端整数显示）。
- 此时 `maxFPS=0` 仍可出现，因为新版自身的“不限帧”语义未被改成 30 FPS；原版零除路径已被跳过。

其他状态说明直接写在日志中。

## 验证

已通过 Release Win32 编译和隔离 x86 测试：无 WSF、新版先加载、新版待初始化、MVL 先加载、MVLFixes 后加载、未知第三方分支、未知 MVL 指令、fixframewait hook、DLL 名匹配。实际执行了被替换的 MVL 初始化尾部指令副本，并核验整数寄存器、算术标志、x87 和 XMM0。

隔离测试没有执行游戏、MVL 或 WidescreenFix 的入口点。实机验证结果另见本次输出的验证记录。
