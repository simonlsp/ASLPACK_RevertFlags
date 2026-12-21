# ASLPACK Skyrim Save Fix

2026-12-21 · 独立 SKSE 插件设计与逆向记录 · Skyrim SE/AE 1.6.1170.0（Windows x64）

## 本轮决定

目标是在引擎热读档撤销旧修改时，修复持久引用遗留的 Disabled 位。独立 DLL，不依赖 Institute Tablet 的随从状态、配置、前端或 SKSE 存档记录。玩家应能在同一进程直接读安装内容 MOD 之前的存档，前提是读档时该内容 MOD 仍处于加载状态。

第一版候选只恢复 TESForm::formFlags 的 0x800。kFlags 是一个变更类别，里面还包括删除等其他位。没有逐位证据前不回写整个字段，不扩展到生命、位置、背包、AI 等状态。现阶段未编写 DLL，未做运行时验证，不要求修改原项目。

**当前最小候选**是在 kDataLoaded 后、首次进入游戏世界前为已存在的符合条件的持久 ACHR 记录初始 Disabled，然后在一个已由 Address Library 定位的 Revert 入口按条件恢复这一位。若引擎自己保留了可靠的初始值，优先使用它。若无法证明该入口覆盖问题场景或写位能保持引擎内部状态一致，先验证，暂不发布写入补丁。

## 从这里继续

1. [补丁设计与判定条件](01_Design.md) 说明一个钩子能解决什么、基线怎么取、什么时候必须跳过。
2. [引擎证据与地址](02_Evidence.md) 汇总已知实现、反编译误区和 AE ID。
3. [下一轮提取与验收](03_Verification.md) 给出只读验证顺序。[08](08_Manager_Ghidra.txt) 与 [09](09_LoadManager_Ghidra.txt) 已定位两条撤销路径。[10](10_Location_Ghidra.txt) 显示位置列表不足以取代初始基线。[加载尾声](11_LoadTail.md) 已核对父子传播和 kLoading 分支。[12](12_PrepareForm_Ghidra.txt) 已核对目标记录的预处理。下一步待有运行环境再验证，暂无必需的反编译片段。

4. [原始实验摘录](04_Experiments.md) 保留 T1–T7、同帧 Disable 和原项目代码核对。摘录中的“决定性证实”属于原记录作者的解释。未解析真实 ESS，证据边界见第二篇。
5. [第一批有效伪代码](05_Revert_Ghidra.txt) 和 [第二批有效伪代码](06_Save_Load_Ghidra.txt) 是用户上传的原始文本。第三批会话内粘贴的关键逻辑已在第二篇按函数整理，保留不确定项。[第四批伪代码](07_Character_Revert_Ghidra.txt) 补齐了 Character::Revert，传参已用脱壳指令核实。

## 与用户的协作约定

- 静态分析统一使用用户指定的 `D:\Develop\SkyrimDecompile\SkyrimSE.exe.unpacked.exe`。文件哈希和核对范围见第二篇。

- 用户提供 Ghidra 提取结果。当前设备没有可用运行环境，暂不做运行时分析。仅按解决具体补丁决策的需要向下追踪。
- 既有实测可作依据，无须重做全套实验。原问题文档的后续计划不构成此项目需求。
- 现阶段只分析与写文档，不改旧项目代码。后续工作目录为 D:\Develop\ASLPACK_SkyrimSaveFix。
- 本机引用源码在 D:\Develop\ASLPACK_EP2_InstituteTablet_Backend\backend\lib\commonlibsse-ng。原始实验在该工作区 docs\Procedures\3_5_Procedure\11_ChangeForm_Reload_Sync.md。独立插件将来可自带依赖，以上路径只是研究出处。
