# 02  引擎证据与地址索引

## 证据边界

后续统一使用用户指定的 `D:\Develop\SkyrimDecompile\SkyrimSE.exe.unpacked.exe`，SHA-256 为 `80C1EA737D33C6BFAC09B101B8D77AB0F9F6630128C3ED052F9D945BED54E7E4`。已按该文件重新核对下表 18 处引用对应的 16 个 .pdata 区间、三个 Revert 区间及 Character、Actor、REFR 主虚表 +0x90，结果与此前记录一致。Address Library 仅用于 ID 映射。

- 依据为原项目实测、用户提供的有效 Ghidra 伪代码、本机 CommonLibSSE-NG 头文件和实现、1.6.1170 Address Library 及原程序只读虚表和 PE 异常表。社区讨论只提供相似现象，没有用作结论。
- 首次直接分析带 SteamStub 的磁盘代码区得到的 halt_baddata、RETF、空 Actor::Revert 等均废弃。有效版本以附件 05、06、07 与第三批粘贴为准。05 中 Character::Revert 和普通 ShouldPerformRevert 标为 Not a function，不等于函数不存在。
- 现有证据证明了目标 kFlags 分支和变位登记路径，尚未证明 T1/T5 一定执行了某个具体 Revert，也没有证明错误发生在 Revert 内部。后续重新应用缓存、外层漏发任务、采样时机都应保留为可能原因。原始存档 27/28/X 未直接检查，T7 同时改变了位置、所属 Cell 和 AI 等，不能单独证明 X 的具体字段。
- 示例来自旧项目 mod_content/build 导出的 PlacedNpc，ASLPACK_EP2_PlacedFollower_YEL，000A01:ASLPACK_EP2_InstituteForce.esp，原始 3072 = 0x400 Persistent | 0x800 InitiallyDisabled。实测时仍需核实具体引用的运行时 ID、覆盖插件和属性，不能把 000A01 当运行时 ID。旧项目用弱句柄重新取对象读取当前标志。部署先移动 Actor 和 HomeMarker，再 Enable、EvaluatePackage。撤回先 Disable 再移动。SanityCheck 在 NewGame/PostLoadGame 立即执行。
- 旧项目 HIDDEN、LOCKED、AVAILABLE、DISPATCHED 要求禁用，IDLE、FOLLOWING 要求启用且存活，OFFLINE 无固定要求。仅作为症状背景，独立插件不读取这些状态。

## 布局与读档行为

| 字段 | 位置与意义 |
|---|---|
| TESForm.formFlags | this+0x10，Disabled = 0x800，Persistent = 0x400，Deleted = 0x20 |
| FormID / FormType | +0x14 / +0x1A，'>' 即 0x3E ACHR |
| TESObjectREFR | base +0x40，cell +0x60，loadedData +0x68，extraList +0x70 |
| BGSLoadFormBuffer | BGSLoadFormData 子对象从 +0x28 开始。相对整个 buffer 的 +0x40 changeFlags，+0x44 oldChangeFlags，+0x48 控制标志。相对子对象分别是 +0x18、+0x1C、+0x20。 |
| 控制标志 | 0x1 SkipForm，0x2 FormPending，0x4 RevertOnly，0x8 ConstructedForm，0x10 CellChanged，0x20 LoadingPackageFromExtraData |
| 变更类别 | TESForm::ChangeFlags::kFlags = 1；Actor::ChangeFlags::kLifeState = 0x400。与上面的 RecordFlags 和控制标志是不同字段。 |

CommonLib 的 IsDisabled 与 IsInitiallyDisabled 都读当前 formFlags 的 0x800；二者都无法单独恢复历史值。保存缓冲和加载缓冲的偏移不同。

### 05 中的 Revert

1. TESForm::Revert 空。REFR::Revert 入口调用它。REFR 主体处理 ExtraData、背包、动画等，0xA6021C40 / 0xA6061840 都不含 kFlags。未见直接恢复 this+0x10 的 0x800。不排除辅助函数。
2. Actor::Revert 在 05 第 199–203 行比较旧、新 bit 17（肢解），旧有新无时执行专门处理，然后直接调用 19532。第 234–249 行在 oldChangeFlags bit 10 和非 Alive 时调用 0x140680BF0，另调用 0x1406CEFC0(this+0xC0, buffer)。AE 的 lifeState 位于 +0xC8 的 bit 21–24。随后 Health(24) 和另一条件可将它设为 Dead(2)，另一分支清 +0xE8 的 BOOL_BITS::kDead。此处 0xFFFFF7FF 清的不是 +0x10 的 Disabled。这解释了为何不能将热读档残留推广到所有首次修改。0x1402DD710 是否判断 StartsDead 尚未证实。
3. 05 第 327–340 行 ShouldPerformRevert 在 0x1402DD710 和 IsInRagdollState 同时成立时返回 false。REFR 末尾已在动画图相关路径使用 0x7C 槽。没有证据将其当作整个读档撤销的总开关。

### 07 补齐 Character::Revert（40270）

- 第 2–10 行先无条件调用 0x140688AA0，随后虚调主表 +0x650（0xCA 槽，CommonLib Character.h 对应 OnArmorActorValueChanged）。再清 this+0xE8 的 bit 30（longlong* 的 0x1D 个元素，AE Actor.h 的 boolBits，kGuard），将 this+0x279 的一个字节清零。两处直接写入都不涉及 this+0x10。虚调用内部副作用未核实。Character.h 的 Revert 空实现注释与该版本伪代码冲突。
- 07 的 Actor 和 REFR 与 05 在相关分支上一致。Actor 检查新旧 bit 17 后，两路汇合到 19532(this, buffer)。因此进入 Character::Revert 且正常执行到该处时，19532 可观察这条路径。管理器是否对 T1/T5 的旧引用调用 Character::Revert 仍未知。
- Ghidra 把 Character 显示成单参，且把 Actor 调用显示成空参数，但 Actor 函数体读取第二参，CommonLib 两个声明也都有 BGSLoadFormBuffer*。第六批已核实 RDX 原样传入，不能按伪代码生成单参 Hook。

### 06 中的保存、加载、启用与禁用

- 第 2–10 行 TESForm::SaveGame 检查保存缓冲 +0x1B 的低位，写 this+0x10 的四字节和 +0x18 的两字节。CommonLib 对保存缓冲该部分标为 unk18，不用加载缓冲的偏移套用。
- 第 13–37、529 行 TESObjectREFR::LoadGame 调用 TESForm::LoadGame。仅在目标 changeFlags & 1 时读取上述六字节。虚槽 0x2C AsReference2 对 REFR 返回 this，使用 0x912860，另一分支 0x10860。两掩码都包含 0x800。等价公式 new = (current & ~mask) | (saved & mask)。无该变更位时此函数不写该字段。没有证据说明所有无条目的对象都会进入 LoadGame。
- 第 65–77、295 行起 Enable/Disable 按当前 bit 11 短路。实际变位路径调用 SetAltered(true) 和 14646(this, false/true)。对无 ExtraEnableStateParent（0x36）的引用还有下述独立表访问。Enable 伪代码漏第三参，需汇编确认，不能把它默认为 0。

### 第三批粘贴的函数摘要（以下为等价逻辑与关键偏移）

- **14646** 先比较位，相同立即返回。否则先写 formFlags = disabled ? old | 0x800 : old & ~0x800，再尾跳虚表 +0x50（槽 0x0A）调用 AddChange(this, 1)。Ghidra 的间接跳转告警不影响槽位判定。SetDisabled 为语义命名。
- **14607** 取 0x14317ABA8 的 BGSSaveLoadGame 指针，空则返回 false；否则调用 35576(manager, form, mask, 0)。**14608** 同路但传最后参数 1。它仅绕过部分限制。
- **35576** 非强制路径检查 TLS+0x670 及 manager+0x340 低位。按粘贴中的取反表达式，两者任一低位置位会在普通路径提前返回，先不要用枚举名反推极性。还会过滤 0x4000、零 ID 和特定已删除对象。通过时调用 35507(manager->saveLoadChanges, formID, mask) 后返回 1。manager+0x330 是 BGSSaveLoadChangesMap*。此链没有传递旧 Disabled 值，不能据此排除其他地方已有原始数据。登记尝试、成功登记和最终写盘是三个不同事实。
- **19777** 提取从 0x1402EA084 开始，正确起点早四字节；开头栈和寄存器不可信。后半有更改 formFlags 0x2 的操作。不能用此片段断言完整职责。
- **18376** 先 18374(formID, &record)，再按第三参数设置或清除首个 uint32 的 1 << (bitIndex & 31)。在 0x1430FDAB8 锁下以 18402 写入 0x141FD8730。Disable 传 bitIndex=1、value=1。表中 bit 1 对应 0x2，和 formFlags 的 Altered 位属于不同容器。这里有运行时写入，未证明该表保存初始值、跨档残留或驱动重新应用。
- **37267** 玩家或已禁用早退，否则调用 36978(*0x1431993A0, actor)。CommonLib src/RE/T/TaskQueueInterface.cpp 将 403759 标为 TaskQueueInterface 单例。与同帧未禁用、后续帧生效吻合，尚不能断言每次必定异步。

## 08 管理器派发

### 35566（0x140602D00）遍历旧变更表

管理器把 +0x330 保存到 +0x338，将第二参或新建的空表装入 +0x330。随后遍历 +0x338 的占用槽（步长 0x20），取槽 +0 的 ID 和 +8 的旧掩码。结束时释放旧表并清空 +0x338。这里的「旧」相对于换表时刻，调用者可能已经筛过记录。

第 137–140 行以前置条件通过为前提。0x1401E01A0(ID) 必须返回对象，0x1401BE0E0(DAT_1420F6320, ID) 必须返回零。接着取虚表 +0x160 的引用指针。非引用、0x1402DE5A0(ref) 为真、旧 bit 25 未置位、或 Cell 非空且通过 0x14019CDF0 检查，四者满足其一即可。CommonLib 的 REFR 变更 bit 25 是 kPromoted，与 formFlags 无关。其他分支可能走 0x140605410 或 0x140605570，未核实其内部行为。

| 栈变量 | 相对 local_c8 | 调用前操作 |
|---|---|---|
| local_90 | +0x38 | 写入 form 指针 |
| 未单列 | +0x40 | 本循环未见显式赋 changeFlags |
| local_84 | +0x44 | 写入 local_108，即旧掩码，未见剥离 bit 0 |
| local_80 | +0x48 | 控制字段低 16 位 OR 4，设置 kRevertOnly |

随后以 form、local_c8 调用主虚表 +0x90（Revert）。该分支没有显式要求新表中存在对应 ID，也没有展示目标记录一定缺失。旧掩码在此处可见，进入 19532 时是否保持仍需验证。缓冲区在循环外构造一次，0x140624880(local_a0) 的实参是 buffer+0x28。即便构造清零，也要考虑前一次虚调用对复用字段的写入。未见逐项填写 buffer.formID，应从 form 本身核对 ID。不能据 kRevertOnly 推断目标 ESS 无 kFlags。

### 35567 和 35568

35567 遍历管理器 +0x318 数组（计数 +0x328），复制 0x28 字节到 buffer+0x28。第 289 行调用 +0x80 InitLoadGame，第二轮受 0x140648CB0 返回值及删除位等条件限制，第 329 行调用 +0x88 FinishLoadGame。未见直接调用 +0x90。35568 构造栈缓冲并把地址作为第三参传给 0x1406037A0（35569），随后清理。仅据包装函数无法确定内层职责或完整 ABI。

## 第六批：脱壳文件指令与用户提供的 XREF、35984 伪代码

### Revert 参数与入口

0x140727D89 直接 call 37653，之前只保存 RBX、调整栈并复制 RCX，RDX 保持传入值。37653 入口将 RDX 存入 RBP、RCX 存入 RDI，0x140688C77 起以 48 8B D5 / 48 8B CF 恢复 RDX、RCX，0x140688C7D 直接 call 19532。19532 首三条指令是 48 89 5C 24 10 / 48 89 6C 24 18 / 48 89 74 24 20，分别保存 RBX、RBP、RSI。入口参数路径已核实，尚未验证运行时补丁兼容性。

### 初始化与两处派发

35984（0x140624880）以 48 89 41 18 将零写入子对象 +0x18 的连续八字节，同时清零完整 buffer 的 +0x40 与 +0x44。另清子对象 +0x20 至 +0x22，未触及 +0x23 的 version。35566 中第一次派发前没有看见再写目标掩码，旧掩码则逐项赋值。不能从初值推出每轮都为零或目标档没有记录。

| 35566 调用点 | 所在入口 / AE ID | 调用前的 RDX、R8 |
|---|---|---|
| 14036BFA0 | 14036BF90 / 22900 | 0、0 |
| 1406046DB | 1406046B0 / 35585 | 0、0 |
| 140606673 | 140605F90 / 35600 | RSI、RBP+0x90，RSI 从 [RSP+0x40] 取回 |

三个 E8 相对目标均为 0x140602D00。0x143652594 为异常表数据。前两处会走 35566 的空表创建分支，调用场景待定。

35600 在 0x140606446 写 [RSI+0x1C]，0x140606554 起复制 0x28 字节到 [RBP-0x58]，即栈上 buffer+0x28。0x14060657E 的 FF 90 90 00 00 00 以 RCX=R12、RDX=RBP-0x80 调用主表 +0x90。后面另有 0x140606673 调用 35566，0x14060690F 调用 35567。不同位置的 RSI 用途不能混同。需核实分支可达性、两张表的分工和 0x1406065E4 调用 0x140600EC0 对旧条目的影响，不能断言同一对象经过两次撤销。

## 第七批 09_LoadManager_Ghidra.txt 与脱壳指令

35600 包含 Loading game 和 Finished loading game 日志。以下为通过前置检查后的正常路径。记 O 为进入时的旧表，N 为本轮新建表。管理器暂把 O 移到 +0x338 并把 N 放到 +0x330，执行一段加载后将 N 保存在 local_418，恢复 +0x330=O，清空 +0x338。不能假定 N 进入目标记录循环时为空。

1. 09 第 182–207 行，对非零 ID，0x1406009A0 从 O 和 N 查掩码，未命中输出零。N 中非零掩码并入 O 的查询结果，并移除 N 的该项。随后以目标掩码调用 0x140600D10，合并值写入 piVar10[7]。经 0x1406072F0 等辅助处理，若对象可解析且类型匹配，将当时的 [6]、[7] 复制到 buffer+0x40、+0x44，0x14060657E 调用 Revert。因此 old 可能混入 N 的位，不能直接等同于旧世界曾登记。
2. 第 240 行正常分支从 O 移除 ID（0x1406065E4）。脱壳指令确认 0x140600EC0 在锁内调用 0x140601660，命中时摘链或用后继覆盖并回收槽。此处也可能在对象为空时执行。类型不符且走跳转 LAB_1406065fd 的分支绕过移除，设置 SkipForm。不能据剩余条目反推目标档一定没有记录。
3. 第 253 行 0x140606673 调用 35566(manager,N,local_2c8)，目标记录数为零也执行。35566 安装 N 并遍历剩余 O，在 0x140602FCC 调用 RevertOnly 路径的 Revert。0x1401BE0E0 实为无符号 ID >= 0xFF000000，普通插件 ID 不触发该排除。0x1402DE5A0 读取 ref+0x18 的 bit 6。对可查到的普通引用，旧 bit 25 未置位即通过该组条件，不要求 Cell 已加载。仍需 O 中实际留有该 ID、旧 bit 0 及有效对象。
4. 第 309、333 行随后才对队列中合格目标调用 LoadGame（0x140606857），再调用 35567。无目标条目的旧引用不会仅因 35566 的遍历而自动进入目标队列。35566 另有两个调用者，kRevertOnly 不能单独证明本次是读档。

### 独立表与 Disabled 查询（脱壳文件）

- 0x1402EC332 的 Enable 调用前 R8D=0、EDX=1。与 Disable 对照可确认无父级路径维护的是可变 bit 1。18374 命中复制两个 DWORD 并返回真，未命中返回假且不填输出。18376 在查询前自行清零八字节。
- 0x140295610（18371）先查另一张表（槽数组指针 0x141FD86F0），命中后尝试解析关联引用并按记录字节决定是否反转其当前 Disabled，解析失败返回假。第一张表未命中才调用 18374，命中取 bit 1。再次未命中才查容量 0x141FD8704、槽数组指针 0x141FD8720 的表，取槽 +4 字节，缺失返回零。此函数不能直接当作初始值查询。
- 0x140292D10（18353）内 0x1402931BD 把 0x141FD8700 及键值相关地址传给 0x1401C0410。待查此处如何生成数据及覆盖范围，不能先认定该表为完整基线。18371 的调用点包括 0x1403CE703、0x1403CF299、0x1403D570B、0x1403D61EB。尚未证明直接改 formFlags 足以同步消费者。

## 第八批 10_Location_Ghidra.txt 与脱壳指令

18353 检查 FormType 0x68，结合 CommonLib FormTypes.h、BGSLocation.h 与 PNAM、NAM0 等分支，识别为 BGSLocation::Load(TESFile*)。第 122–139、214 行的 ACID、LCID 共用循环，按长度除以 4 读取 ID，经 0x1401E1640 处理。0x14029317F 将 [RBP+0xD0] 置 1，0x1402931BD 调用 0x1401C0410 时 RCX=0x141FD8700，RDX 指向 ID，R8 指向该常量。被调函数在新增及更新时都把 *R8 写入槽 +4。伪代码只显示两参，遗漏了值。第 466–488 行 ACEP、LCEP 另向 0x141FD86D0 写入关联引用句柄和反转字节。

因此 18371 最后一层读的是位置记录提供的正向列表。此路径没有逐个读取最终 ACHR 的 formFlags，也没有为启用引用写零。缺项不能证明初始启用，命中也未证明与最终覆盖一致。旧项目 p35-export-0hjFZ1/Esp_Source 的 Cells 中 YEL 原始标志为 3072，导出根目录没有 Locations 目录。不能据此断定实际加载顺序中一定无对应条目。0x1403CE703 的调用者在一条筛选分支上将 18371 结果取反，未见此调用直接写回 formFlags。

### 运行时表 0x141FD8730

- 35600 在两条 Revert 派发前的 0x1406062A6 调用 0x14060A450(0)。其 100–114 循环调用 0x14060A5B0，跳表项 105 到 0x14060A852，调用 18383（0x140295FB0）加锁清空占用槽并恢复空闲计数。该路径会清除旧表，不能把旧世界此表原样残留当作原因。
- 0x1406097A0 按数据块调用 0x1406098F0，跳表项 105 到 0x140609B6E，调用 18382（0x140295EC0）按计数读取键和八字节值，再调用 18402。35600 在两条撤销之前、之后及 35567 后都有分段读取。尚未核实具体存档中 105 的位置或内容。0x140609462 另调用 18381（0x140295D70）遍历该表。
- 19530 在 0x1402DAB25 附近取关联对象 +0x10 的 bit 11，按条件反转后调用 14646。19531 在 0x1402DAE11 附近测试当前对象 +0x10 的 0x820，受 manager+0x340 的 bit 1 分支控制。需结合完整分支判断适用场景。没有证据支持主动改写独立表。

## 第九批 [加载尾声与父子传播](11_LoadTail.md)

19530 在父引用解析成功时对自身调用 14646，再通过 20271 向子项传播。19531 的 0x820 检查只在 kLoading 清零时执行。详见第十一篇。另核对 09 中的 0x140624970 按剩余字节数调整流位置，0x1406249A0 在对象为空且置 kFormPending 时尝试按 ID 回填指针。两者均未见直接写入新旧掩码。其前的 0x1406072F0（35604）仍待核对。

## 第十批 [目标记录预处理](12_PrepareForm_Ghidra.txt)

35604（0x1406072F0）只处理 09 逐项循环中 ID 非零的目标记录。第三参是 BGSLoadFormData，+0x10 为对象，+0x18 为目标掩码，+0x1C 为处理前已合并的旧掩码，+0x20 为控制字段。第 35–43 行读取字段。返回值交给 0x140624970 调整流位置，返回零也可继续 Revert。以下结合脱壳文件指令和本机 CommonLib 头文件。

### 引用分类

0x1402DD500 判断无符号 type-0x3D <= 9，包含 ACHR 0x3E。0x14060DBB0（35709）对该范围按以下优先级返回，值为十进制。对每个掩码分别分类。

| 条件（按顺序匹配） | 返回值 |
|---|---|
| ID >= 0xFF000000 | 5（created） |
| mask & 0x02000008 | 6（kPromoted 或 kCellChanged） |
| mask & 0x06 | 4（kMoved 或 kHavokMoved） |
| 其他，包括只有 kFlags | 0 |

0x1402DE5A0（19596）读引用自身 +0x18 的 bit 6，CommonLib TESForm.h 命名 kRefOriginalPersistent。它既不同于引用 +0x10 的 kPersistent（0x400），也不同于数据子对象 +0x18 的目标掩码。不能从导出的 3072 推断此运行时位。06 的 TESForm::LoadGame 对 +0x18 仅合并低六位，不含 bit 6。

### 已解析且类型匹配的插件放置 ACHR

| 目标分类 | 旧分类 | 35604 对撤销输入的影响 |
|---|---|---|
| 0 或 4 | 0 或 4 | 第 66–71 行直接返回，保留对象及两个掩码。 |
| 0 或 4 | 6 | 第 91–121 行。原始持久位为 1 时直接返回。否则检查原位置和 Cell，检查未通过时调用 35590 并同时清空对象和旧掩码。 |
| 6 | 任意 | 第 123–228 行。已有可用引用且原始持久位为 1 时 bVar3 为真，有位置结果走第 177 行返回，无结果走第 191 行返回。其他引用可能进入延后处理或跳过路径。末尾第 224–226 行仅清对象指针，未清旧掩码。 |

本函数未见直接写目标掩码，也未见单独清 kFlags。0x0A（十进制 10）为 kFormPending 与 kConstructedForm 的组合，见第 86、183、187 行。0x01 是 kSkipForm。动态类型 5 可替换对象或清旧掩码，不纳入首轮。09 第 194–207 行还要重新解析对象并比对类型，指针已清且无法重新解析时，该次直接虚调不会发生。正常落到第 240 行仍可移除旧 ID，不能依赖 35566 兜底。

**无目标记录**时不经过 35604。35566 的对象和 ID 检查通过后，原始持久位为 1 或旧 kPromoted 为 0 均足以通过其引用分支。仅旧 kCellChanged 置位不会触发 35566 的额外 Cell 筛选。两条路径中旧记录存在、旧 bit 0 来源及实际执行结果仍需观察。

## BGSLoadFormBuffer 虚表交叉引用

用户提供的 36 行 DATA 引用按 LEA 和紧随的栈写入配成 18 组。下表列出脱壳文件 .pdata 对应的 16 个区间和 Address Library ID。配对 MOV 均在 +7。单凭虚表写入无法区分构造与清理。

| LEA 地址 | 区间起点 | 结束（不含） | AE ID |
|---|---|---|---:|
| 1401BE37B | 1401BE0F0 | 1401BE44F | 13784 |
| 1402B322A | 1402B3200 | 1402B3257 | 18881 |
| 1405B301C | 1405B2FE0 | 1405B3092 | 34177 |
| 1405C9423 | 1405C9090 | 1405C9527 | 34669 |
| 1405C9883 | 1405C9840 | 1405C995F | 34673 |
| 1405C99E0 | 1405C9970 | 1405C9ADC | 34674 |
| 1405D60F8 | 1405D60B0 | 1405D61ED | 35007 |
| 140602E3B | 140602D00 | 140603136 | 35566 |
| 1406031D7 | 140603140 | 1406036EE | 35567 |
| 140603735 | 140603700 | 140603796 | 35568 |
| 1406040E6 | 140603FD0 | 14060426B | 35574 |
| 14060635D | 140605F90 | 140606A0C | 35600 |
| 140625665 | 140625630 | 1406256DE | 36012 |
| 140625725 | 1406256F0 | 1406257EE | 36013 |
| 140625835 | 140625800 | 1406258AE | 36014 |
| 1406265B0、140626624、1406266E3 | 1406264E0 | 140626760 | 36031 |

## Address Library 索引

本机 versionlib-1-6-1170-0.bin 按相同 RVA 反查。VA 为十六进制，静态 ImageBase 0x140000000。第二列为十进制 AE ID，函数名来自 CommonLib 虚槽或按观察到的行为暂命名。地址映射不证明 ABI、用途或跨版本兼容性。

| VA | AE ID | 函数或数据 |
|---|---:|---|
| 1401E0190 | 14616 | TESForm::Revert |
| 1402DAEE0 | 19532 | TESObjectREFR::Revert，PE 结束 1402DB1A7（不含） |
| 140688AA0 | 37653 | Actor::Revert，结束 140689017 |
| 140727D80 | 40270 | Character::Revert，结束 140727DB1 |
| 14073DCA0 | 40543 | PlayerCharacter::Revert |
| 1402F7270 | 20117 | TESObjectREFR::ShouldPerformRevert |
| 1406A3A10 | 38057 | Actor::ShouldPerformRevert |
| 1401E0040 | 14612 | TESForm::SaveGame |
| 1401E00B0 | 14613 | TESForm::LoadGame |
| 1402D7DE0 | 19506 | TESObjectREFR::Load(TESFile*)，非读存档 |
| 1402DA4F0 | 19527 | TESObjectREFR::CheckSaveGame |
| 1402DA5C0 | 19528 | TESObjectREFR::SaveGame |
| 1402DA720 | 19529 | TESObjectREFR::LoadGame |
| 1402DAAD0 | 19530 | TESObjectREFR::InitLoadGame |
| 1402DAC30 | 19531 | TESObjectREFR::FinishLoadGame |
| 1402EC2B0 | 19800 | TESObjectREFR::Enable |
| 1402EC7E0 | 19801 | TESObjectREFR::Disable |
| 140662AC0 | 37267 | Actor::Disable，Character 同槽 |
| 1401E0DC0 | 14646 | 设置 Disabled 位 |
| 1402EA080 | 19777 | TESObjectREFR::SetAltered |
| 1401DFF90 | 14607 | TESForm::AddChange |
| 1401DFFC0 | 14608 | 强制登记包装 |
| 140604320 | 35576 | 登记条件和分发 |
| 140600BE0 | 35507 | 变更表操作 |
| 1402958E0 | 18374 | 独立表读取候选 |
| 140295A20 | 18376 | 独立表更新位 |
| 140296BD0 | 18402 | 独立表写入辅助 |
| 141FD8730 | 360397 | 独立表 |
| 1430FDAB8 | 400886 | 独立表锁 |
| 14317ABA8 | 403330 | BGSSaveLoadGame 单例地址 |
| 1431993A0 | 403759 | TaskQueueInterface 单例地址 |
| 1406569E0 | 36978 | Actor::Disable 转交的函数 |
| 14177CF38 | 187480 | BGSLoadFormBuffer 虚表 |
| 1417AE180 | 190259 | TESObjectREFR 主虚表 |
| 14189D870 | 207511 | Actor 主虚表 |
| 1418A5558 | 207886 | Character 主虚表 |
| 1418AB9C0 | 208040 | PlayerCharacter 主虚表 |

源码索引（相对于 CommonLibSSE-NG）：include/RE/T/TESForm.h、TESObjectREFR.h，include/RE/A/Actor.h、ActorState.h，include/RE/B/BGSLoadFormBuffer.h、BGSLoadFormData.h、BGSSaveLoadGame.h、BGSSaveFormBuffer.h，include/RE/Offsets_VTABLE.h，src/RE/T/TESObjectREFR.cpp、TaskQueueInterface.cpp，src/RE/A/Actor.cpp。原游戏 DLL 工程不包含引擎函数体。

## 补充核对：跨 Cell 与启禁时序

- 原项目 Follower_State_Transaction.cpp 的 StateTransition_Deploy 第 114–121 行依次移动 Actor、移动 HomeMarker、Enable、EvaluatePackage。StateTransition_Withdraw 第 212–216 行依次 Disable、移动 Actor、移动 HomeMarker。两边均无显式等待，实际完成顺序可能不同。HomeMarker 与 Actor 的变更记录按各自 ID 区分。
- ObjectReference.cpp 第 272 行调用 Enable(false)。本机 CommonLib 的 TESObjectREFR::Enable 直接定位 19800。脱壳文件 0x1402EC2E9 在原先禁用且走到此处时以 DL=0 调 14646，后者先改 +0x10 再尾跳 AddChange。若同一对象在此调用结束后仍读为禁用，应核对测量点、调用是否到达、对象身份和中途回写。此路径不能单独解释用户观察到的 Enable 延迟。
- Disable 经虚槽 0x89 进入 37267。36978 构造类型 0x50 的任务并调用 36993（0x1406595D0），有条件提交和回退路径。与延迟观察相容，不能确定固定帧数。35600 在 35566 返回后、目标 LoadGame 循环前调用 36890（0x140654740），后者循环取任务并调用队列回调。未确认该次队列是否含相关任务，回调执行还是释放也待证。不能据此断言旧任务会跨档改位。
- 部署后读早档时，跨 Cell 首先影响旧掩码。目标无记录时查 35566，旧 kCellChanged 单独不足以触发旧 kPromoted 筛选。目标有记录时旧分类 6 可能进入 35604 特殊路径。两种情况下都应单独确认旧 bit 0。T5 首张部署档由原生读取，同轮没有手动部署请求，单靠原部署函数里延迟一帧不足以解释 T5。
