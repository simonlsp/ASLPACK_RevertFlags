# 01  本轮会话分析与架构决策

> 日期：2026-12-21 · 配合原始逆向归档 [docs/research/](../research/README.md) 阅读。

## 1. BUG 成因是否已确定？

**静态机理已基本确定，运行时最后一环仍待实测闭环。**

- **已确定**：
  1. 引擎在运行期没有保留可靠的初始 `Disabled`（`formFlags` `0x800`）基线：`0x141FD8700` 仅来自 `BGSLocation` 的 ACID/LCID 正向列表；`0x141FD8730` 是运行期可变表且在 `35600` 读档时清空并按 chunk `105` 回填。
  2. `TESForm::Revert`（`14616`）为空，`TESObjectREFR::Revert`（`19532`）、`Actor::Revert`（`37653`）、`Character::Revert`（`40270`）主体代码中均未见恢复 `this+0x10` 的 `0x800`。
  3. `TESForm::LoadGame`（`14613`）只在目标 `changeFlags & 1`（`kFlags`）置位时才按掩码重写 `formFlags` 与 `inGameFormFlags`。
  4. 由此直接解释 T1–T7 对照：冷启动未污染正常（T4），目标含 `kFlags` 能覆盖正常（T6/T7），热读档回无 `kFlags` 存档时旧状态残留（T1/T2/T5）。
- **尚未实证**：
  - 真实存档（27/28/部署档/Save X）尚未用 ReSaver 核对；
  - 真实 T1/T5 是否一定带着 `old & 1` 进入 `19532`（排除 `35604` 清空对象指针、`O` 表丢失 bit 0 等）；
  - `19532` 之后是否存在回写（如 `35600` 内的异步任务队列 `36890`、`19530`/`20271` 父子传播）；
  - 观察到的 `Enable` 下一帧才生效仍未从 `19800 -> 14646`（同步写位）得到解释（`Disable` 已确认走异步任务队列 `37267 -> 36978`）。

## 2. 其他 Flags 是否存在类似问题？

对照 [06_Save_Load_Ghidra.txt](../research/06_Save_Load_Ghidra.txt#L13-L36) 与 CommonLibSSE-NG 的 `TESForm.h` / `TESObjectREFR.h`，`kFlags`（`changeFlags` bit 0）管控的全部位如下：

- **`TESForm::formFlags`（`this+0x10`）**
  - 非引用（`AsReference2 == nullptr`，掩码 **`0x10860`**）：`0x20` (`kDeleted`)、`0x40` (`kKnown` 等按 FormType 复用)、`0x800` (`kDisabled`)、`0x10000` (`kRandomAnim` / `kIsFullLOD` / `kNeverFades`)。
  - 引用 `REFR` / `ACHR`（`AsReference2 != nullptr`，掩码 **`0x912860`**）：除上述 4 位外，额外包括 `0x2000` (`kEmpty` / `kResetDestruction` / `kHarvested` / `kStartUnconscious` / `kSkyMarker`)、`0x100000` (`kIgnoreFriendlyHits`)、`0x800000` (`kDestroyed`)。
- **`TESForm::inGameFormFlags`（`this+0x18`，掩码 **`0x3F`**）**
  - `0x01` (`kWantsDelete`)、`0x02` (`kForcedPersistent`)、`0x10` (`kNoFavorAllowed`)、`0x20` (`kIsSkyObject`)（`bit 2/3` 未命名；`bit 6 = kRefOriginalPersistent`、`bit 7 = kRefPermanentlyDeleted` 不在掩码内）。

**结论与策略**：
- 从状态机原则上看，任何旧世界修改穿透到读档后都是 bug（且原生 `LoadGame` 在有 `kFlags` 时确实整组写回 `0x912860` / `0x10860` / `0x3F`）。
- 但在工程落地时不能直接盲目全掩码回写，原因有二：① `kDeleted`/`kWantsDelete`/`kForcedPersistent`/`kDestroyed`/`kHarvested` 等位绑定了伴随状态（`ExtraData`、3D 节点、Cell 列表、任务别名），只改位可能造成状态不一致或崩溃；② `old & 1` 只说明至少有一位变过，不排除其他位在 `kDataLoaded` 后存在未进 `kFlags` 的合法修改。
- **折中方案**：`kDataLoaded` 基线直接保存完整 `formFlags`（4 字节）与 `inGameFormFlags`（2 字节）；探针输出完整掩码 diff；写入掩码由 INI 配置化（默认仅 `0x800` / `0x0`，按实测逐组放开）。

## 3. 能否在 `kFlags` 修改时“全量恢复整个对象”？

**不建议。**
- **内存快照覆盖 / 销毁重建对象**：`TESObjectREFR`/`Actor` 缠绕着 `data3D`、`parentCell`、`AIProcess*`、`ExtraDataList`、Havok、句柄表、Papyrus VM 引用计数等大量活指针，直接覆盖或替换地址几乎必崩。
- **在 `Revert` 内重调 `ClearData() + Load(TESFile*)`**：缺少幂等无副作用的 `ResetFromRecord()`；涉及多插件覆盖顺序、读档锁内文件 I/O 与其他 mod 的 `Load` 钩子重入；且 `kFlags` 只是 32 位 `ChangeFlags` 中的一类，扩大到整对象清零风险远高于收益。
- **结论**：若未来发现其他字段漏撤销，优先在 `kDataLoaded` 采集对应字段的轻量基线，而不是在读档中重读 `TESFile`。

## 4. `TemporalReference`（临时引用 / 动态引用）分析

现有证据（[08_Manager_Ghidra.txt](../research/08_Manager_Ghidra.txt#L129-L157)、[12_PrepareForm_Ghidra.txt](../research/12_PrepareForm_Ghidra.txt#L65-L140)）**尚不能保证**读档时所有临时引用已从内存清理：
- **动态引用（`FormID >= 0xFF000000`）**：`35566` 跳过它们，但 `35604` 专门处理了对象仍在内存但 base form 不匹配时的清理（`FUN_140605410`）。
- **插件临时引用（`FormID < 0xFF000000`，`kRefOriginalPersistent == 0`）**：若被 `kPromoted`（bit 25）提升或所属 `CELL` 仍在已加载集合 `DAT_1431872c8` 中，`35566` 仍会对其调用 `Revert`。`35600` 开头的 `FUN_140614ba0` 等函数是否已先卸载所有 Cell 尚未静态核实。
- **应对**：不在 v1 猜测或过度设计，直接在 `Telemetry` 中新增统计项 `nonBaseOldKFlags[dyn, temp, persist, nonRef]`，实测一眼判定是否有未清理的临时/动态引用进入 `Revert`。

## 5. Hook 方案与时机决策

| 方案 | 结论 |
|---|---|
| `write_call<5>` 挂 `Actor::Revert` 内的 `0xE8` | 需维护 `VariantOffset`，且漏掉普通 `TESObjectREFR`；同时 `35600`/`35566` 的调用点是 `FF 90 90 00 00 00` 间接虚调用，不适用 `write_call<5>/<6>`。 |
| 虚表 Hook（`write_vfunc`）仅挂 `VTABLE_TESObjectREFR` | **不能**级联覆盖子类（C++ 子类各自拥有独立虚表，且 `Character -> Actor -> REFR` 走直接 `call`），必须逐个挂多个虚表，容易漏子类。 |
| **函数体 Detour（MinHook）挂 `TESObjectREFR::Revert`** | **采用**。一处覆盖 `TESObjectREFR`、`Actor`、`Character` 及所有复用父类 `Revert` 的子类；通过 `RE::VTABLE_TESObjectREFR[0]` 槽 `0x12` 解析目标地址，**零硬编码函数 ID、零函数内偏移**，天然兼容 SE / AE / VR（Address Library）。 |

**Pre vs Post 执行时机**：detour wrapper 同时持有 Pre 与 Post。Pre 负责采样入口状态与 `extraList`（`0x36`/`0x37`），Post 负责采样原生 `Revert` 返回值并默认在此执行按掩码补写；INI 提供 `bWriteBeforeOriginal` 可一键切到 Pre 验证对比。

## 6. 本机关键风险点（待实测日志核实）

1. `35566` 复用 `BGSLoadFormBuffer` 且未逐轮清零 `+0x40`（`target`）：探针已埋点 `revertOnlyNonZeroTarget`。
2. `35600` 直调 `Revert` 时 `old` 已合并新表 `N` 的位。
3. `35566` 另有非读档调用者（`22900`、`35585`）：已通过 `BGSSaveLoadGame+0x340` 的 `kLoading` 位（`0x2`）过滤。
4. `36890` 任务队列及 `19530`/`20271` 父子传播是否会在 `Revert` 后覆写：已在 `kPostLoadGame` 自动二次采样对比。
