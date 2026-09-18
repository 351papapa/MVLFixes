# 旧后缀部件绑定移除说明

VehLights、VehLightsRemixPlusUpdatedMVL 和 MVLFixes 已移除按 _boot、_brear 等名称后缀识别/连接车灯的兼容机制。改用 DFF 实际父子层级，保留车灯自己的局部坐标。

例如 carplate_brear_ok 改为 carplate_ok，直接放在 bump_rear_hi_ok 或 bump_rear_dummy 下。brake_m_boot_ok 改为 brake_m_ok，放在 boot 部件层级下。

_ok/_dam、警灯颜色和时序名称、tuning 菜单生成的模块标签均保留。模型文件不会自动改名。本次不修改 vehmod_retail.dll 磁盘文件。
