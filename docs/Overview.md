MVLFixes.asi 使用说明
更新日期：2026-09-12

MVLFixes 是给《侠盗猎车手：罪恶都市》的 Maxo’s Vehicle Loader（MVL）使用的共享修复插件。它负责模型加载、原始节点信息、tuning 和车漆相关修复；VehLights 或 VehLightsRemixPlusUpdatedMVL 负责具体的车灯效果。两者通过接口配合。

**1. 解除 7z 压缩包内单个文件的 12 MiB 检查**

MVL 原本会拒绝大于 12,582,912 字节的单个文件，例如较大的 TXD。这里限制的是压缩包内文件解压后的大小，不是整个 7z 的大小。

插件在 vehmod_retail.dll 刚载入时修改内存中的检查分支，提前放行超限文件，避免等到游戏主循环才打补丁、文件却已在启动扫描中被拒绝的问题。

不再设置一个新的固定大小上限，但仍受 32 位游戏地址空间、可用内存、解压器和模型格式限制，因此不等于任意大小的文件都能成功加载。

**2. 将 tuning 文件支持范围扩展到 tuning99.dff**

支持 tuning1.dff 至 tuning99.dff。超过原有九份 tuning 缓冲范围的文件由插件额外管理，并沿用 MVL 的读取和切换流程。

“99”是 tuning 文件编号范围，不代表每个独立部件必定有 99 个不同选项。实际可选内容取决于各份 DFF 中的部件结构。

**3. 修复 tuning 车漆材质数量超限**

MVL 的车漆材质记录使用固定容量的表。材质数量增加后，部分车漆材质可能没有被正确记录或更新，表现为露出绿色、粉红色等车漆识别颜色。

插件额外保存车漆材质引用，并在应用车辆颜色时同步更新，覆盖原表容量之外的材质。它处理的是材质数量问题，并非只对“第九份 tuning”做特殊处理。

**4. 保存、恢复网格的原始名称和灯光归属**

MVL 和游戏预处理可能将网格从原来的 frame 合并到部件 dummy 上，导致车灯插件只能看到 boot_dummy 等父级名称，认不出原来的 brake_m_ok。

插件在首次 DFF 读取及网格移动、克隆过程中保存原始名称和材质归属，供车灯插件恢复、识别。例如：

    boot_dummy
      brake_m_ok
      brake_m_dam

这类结构可以直接使用，不需要为了保留名字再通过 _boot 等后缀重新连接部件。具体灯光名称仍需符合车灯插件已有的命名规则，不是任意命名都会被识别为车灯。

材质归属记录也用于避免把替换进灯节点位置的普通 tuning 网格误当成灯光，从而错误地换成 lights/lightson。

**5. 根据真实层级组织 tuning 部件**

主部件及直接或间接连接在它下面的网格一起切换。例如：

    bump_rear_dummy
      bump_rear_hi_ok
        carplate_ok
      bump_rear_hi_dam
        carplate_dam

切换 bump_rear 时，保险杠和它所属的车牌随所选版本一起替换；恢复原版时，恢复原版这一组内容。

同一个部件 dummy 下的独立附属网格可以成为单独模块。例如 boot_dummy 下与 boot_hi_ok/dam 并列的 abc_ok/dam、ccc_ok/dam，可以成为 abc_boot、ccc_boot。若 ddd_ok/dam 挂在 ccc 下面，则作为依赖 ccc 的 ddd_boot_ccc 模块；父模块隐藏时，子模块也隐藏，其菜单项不再可选。

独立模块缺席于某份 tuning 文件时，该选项可表示隐藏此模块。主部件的选项按实际存在的整组内容收集，不应把每一份文件都理解成主部件的隐藏选项。

插件还维护正常、损坏、脱落状态，并在 tuning 切换后通知车灯插件重新收集当前实例的节点。

**6. 保留灯节点自身偏移，并跟随父级矩阵**

carplate 和符合现有命名规则的其他灯节点可以是空 dummy，也可以带网格。灯节点保留自己的局部位置和方向，通过父级层级计算最终坐标，不要求与父部件原点重合。

例如车牌连接在后保险杠下面，可以相对保险杠有自己的偏移；保险杠移动时车牌随之移动。Remix 光源使用恢复后的灯节点世界坐标，原版光源也通过车灯客户端读取该节点坐标。

插件对比原始 DFF 与处理后网格的顶点数据：顶点仍在原始局部坐标中的网格保留原始节点变换；发生变化的网格走变换补偿路径，避免重复施加已有变换。此处理针对已验证的 MVL 模型处理流程，不是对任意第三方几何修改的通用还原器。

**7. 与车灯插件的具体分工**

| 内容 | 负责的插件 |
|---|---|
| 12 MiB 检查、tuning99、车漆材质扩展 | MVLFixes |
| 原始网格名称、tuning 层级、灯节点坐标恢复 | MVLFixes |
| 从车辆 TXD 查找 lights/lightson，递归切换灯子树贴图 | VehLights / VehLightsRemixPlusUpdatedMVL |
| 各车辆实例的灯光材质隔离 | 车灯插件 |
| H 开关、转向灯、刹车灯、siren_dash 颜色逻辑 | 车灯插件 |
| 原版 corona、pointlight、额外尾气 | 原版 VehLights |
| RTX Remix 光源和相关特效 | VehLightsRemixPlusUpdatedMVL |
| 视锥剔除、背后渲染、之前的高清模型/LOD 加载修复 | 对应的 GTAVC_NoCull_MVL 插件 |

MVLFixes 本身不绘制 corona、pointlight 或 RTX 光源，也不单独完成 lights/lightson 切换。只安装它不会自动生成整套车灯效果。

**安装与配套**

把 MVLFixes.asi 放在 gta-vc.exe 所在目录，由现有 ASI Loader 加载；保留 MVL 本身。当前使用路径为：

- J:\测试用：MVLFixes.asi + 原版 VehLights 编译的 vehlights.asi。
- J:\Unmodded Grand Theft Auto Vice City：MVLFixes.asi + VehLightsRemixPlusUpdatedMVL 编译的 vehlights.asi。

两种车灯版本选择与游戏环境匹配的一种；它们的安装文件都叫 vehlights.asi。原来的 MVLArchiveLimitFix.asi 已被 MVLFixes 取代，不要再重复安装。不要把旧的、内部仍包含同一批 MVL hook 的车灯版本混入当前配套。

目前没有单独的用户配置 INI，功能在满足对应加载条件时自动安装。更新 ASI 后需要重新启动游戏，已经错过的首次模型加载不能通过原地等待补回来。

本版针对当前已核对的 VC/MVL 二进制地址与指令编写，不保证兼容任意其他版本。部分 hook 有指令匹配检查，匹配失败时不会强行覆盖。

**是否修改 vehmod_retail.dll？**

当前版本只修改进程内存，不改写磁盘上的 DLL。两个游戏目录的 vehmod_retail.dll 都保留已核对的原版文件。关闭游戏后，该次内存补丁随进程结束。

**日志与排查**

MVLFixes_Archive.log：检查压缩包限制补丁。当前提前安装成功时会出现：

    stage=DLL load notification
    PASS: archive cap disabled before MVL DLL initialization

如果显示 Waiting 或 Unsupported，应检查插件是否配套、MVL 是否载入、二进制是否匹配。只有 gameProcess fallback 的 PASS 不能证明启动时超限文件已成功加载，还要查看 mvl\debug.log 中对应载具是否 LOADED。

MVLFixes.log：记录名称捕获、恢复以及部分 tuning 切换状态。rawReader 表示读取 hook 是否存在，rawClumps 表示经过捕获的原始 clump 数量。已加载 MVL 模型但 rawClumps 始终为 0，是需要排查的信号。recovered 只统计旧名称恢复分支；新坐标恢复路径不都计入这个数字，因此 recovered 为 0 不能单独判定失效。

若再次出现问题，请保留对应 7z/DFF、节点完整名称、所选 tuning 编号和上述日志。区分“没有网格”“网格位置错误”“贴图不切换”“光源位置错误”，可以更快定位负责的处理阶段。
