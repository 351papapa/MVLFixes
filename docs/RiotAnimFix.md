# Riot 任务完成后卡死

用户在安装 MVL 后遇到此问题：Riot 任务输入 BIGBANG 后任务成功，游戏停止响应。现场 18 个行人保留零权重、仍运行的 RIOT 动画关联，节点引用旧动画序列，在 0x4026C0 持续推进异常关键帧。

已确认的机制是 ClearWaitState 的 Riot 分支只设置淡出速度，未设置淡出删除位 0x04；UpdateBlend 因此绕过删除路径。MVL 也参与动画创建与回调，不能仅凭该清理函数位于游戏 EXE 就排除其触发作用。尚未单独对不加载 MVL 的环境做对照测试。

`source/RiotAnimFix.cpp` 在 0x4F329B 处安装带字节验证的补丁：设置删除位并保留 -1000 淡出速度，保存寄存器和 EFLAGS，继续使用原有 UpdateBlend、MVL 回调与析构。未知指令或已有竞争钩子会拒绝安装。

先前独立版已在 MVL 保持启用的情况下从任务前存档复测通过：BIGBANG 完成任务，不再卡死，清理计数 23。此次将相同实现编译进 MVLFixes。集成版安装时必须移走独立 `RiotAnimFix.asi`，以免重复钩子。

日志：`rtx-remix/logs/MVLFixes_Riot.log`。导出计数器 `RiotAnimFixCleared` 可用于验证实际命中。

原 EXE、main.scm 与 MVL DLL 均不需修改。回滚时恢复部署前的 MVLFixes.asi；如需退回已验证的独立版，同时恢复独立 RiotAnimFix.asi。

## 本机构建验证

本机 `PLUGIN_SDK_DIR=G:\plugin-sdk-master` 的 plugin_vc.lib 需要 MSVC 14.44；14.51 会报告 C1047。集成构建命令：

```powershell
& 'F:\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' .\MVLFixes.vcxproj /t:Rebuild '/p:Configuration=Release GTA-VC' /p:Platform=Win32 /p:PlatformToolset=v143 /p:VCToolsVersion=14.44.35207 /m
```

在 x86 MSVC 14.44 命令环境中对集成源文件运行测试：

```
cl /std:c++17 /O2 /MT /W4 /EHsc /DRIOT_ANIM_FIX_TEST source\RiotAnimFix.cpp /Fe:RiotAnimFix-test.exe
RiotAnimFix-test.exe
```

集成源文件已通过删除标志、原淡出速度、EFLAGS 保留、计数器与指令匹配拒绝测试。
