# 下次会话交接文档（HANDOFF）

> 更新日期：2026-12-21 · 当前阶段：**独立 SKSE 插件 `v0.1.0` 已编译通过，待实机探针测试与开启修复验证。**

## 1. 当前状态速览

- **已完成**：
  - 静态逆向结论已闭环（见 [docs/research/02_Evidence.md](research/02_Evidence.md) 与 [docs/project/01_Session_Decisions.md](project/01_Session_Decisions.md)）。
  - 独立插件源码已全部完成并构建通过（`build/windows/x64/releasedbg/RevertFlags.dll`）。
  - `lib/commonlibsse-ng` 已独立迁入仓库并配置为 git submodule（`alandtse/CommonLibVR`, branch `ng`, `539d4ce5`）。
  - Git 仓库已初始化，含 MIT `LICENSE`、C++ `.gitignore`、整理后的 `docs/` 目录。
- **尚未执行**：
  - 尚未在真实 Skyrim SE/AE 运行环境中加载本 DLL 做只读探针测试或开启 `bEnableWrite = true` 测试。
  - 尚未用 ReSaver 检查原始存档（27 / 28 / 部署档 / Save X）。
  - 未修改原项目 `ASLPACK_EP2_InstituteTablet_Backend`。

## 2. 下一步行动清单（按顺序执行）

### Step 1：实机运行只读探针（`bEnableWrite = false`）
1. 部署 `build/windows/x64/releasedbg/RevertFlags.dll`（可选 `.pdb`）和 `config/RevertFlags.ini` 到 `Data/SKSE/Plugins/`（或独立 MO2 Mod）。
2. 执行 **T5**（冷启动读已部署档 → 直接读无部署档）以及 **T1/T2**（如果方便）。
3. 收集日志 `Documents/My Games/Skyrim Special Edition/SKSE/RevertFlags.log`，重点核对以下 5 项：
   - `Resolved TESObjectREFR::Revert ... RVA=0x2DAEE0` 且 `MinHook detour installed ...`；
   - `Baseline watched 0x...` 是否命中目标随从、初始 `formFlags` / `inGame`、`persist0x400` 与 `origPersist0x40` 是否一致；
   - `[S...] Revert ... old=... target=... ctrl=... pre=... post=... diff=...`：确认 `old & 1 == 1` 且 `target & 1 == 0`、`skip=none`；
   - `Summary ... revertOnlyNonZeroTarget=...`（判断 `35566` 缓冲 `+0x40` 是否出现脏值）；
   - `nonBaseOldKFlags[dyn=..., temp=..., persist=..., nonRef=...]`（判断动态/临时引用是否真的未清理并进入 `Revert`）。

### Step 2：按探针日志分流决策

| 探针结果 | 下一步动作 |
|---|---|
| **A.** 命中 `19532`，`old & 1 == 1`、`target & 1 == 0`、`post` 仍错 | 将 `.ini` 中 `bEnableWrite = true` 后重测 T1/T2/T5/T6/T7、初始启用反向场景、过图返城、存档再冷读、NPC 可见性/碰撞/AI。 |
| **B.** `Revert` 返回已正确，但 `PostLoad` 二次采样又变错 | 排查 `36890` 任务队列或 `19530`/`20271` 父子传播覆写点，考虑将写回点后移或定向拦截。 |
| **C.** T1/T5 根本未进 `19532`，或进入时 `old & 1 == 0` | 放弃仅靠 `19532`，切至备选方案（在 `35600` 旧表 `O` 合并/摘除前按 `O` 恢复基线，让后续 `LoadGame` 覆盖目标显式值）。 |
| **D.** `formFlags` 对了但 3D/碰撞/AI 仍异常 | 尝试 `bWriteBeforeOriginal = true`，或进一步定位表现层刷新原语。 |
| **E.** `nonBaseOldKFlags.temp > 0` | 说明存在未清理的插件临时引用穿透进 `Revert`，再评估是否补充 Cell/记录加载基线。 |

### Step 3：若探针顺便暴露其他 `kFlags` 位穿透
- 日志中的 `diff=0x.../0x...` 已记录完整 `0x912860` / `0x3F` 差异。
- 仅在逐位确认配套状态一致后，再通过 `uFormFlagsRevertMask` / `uInGameFlagsRevertMask` 逐步扩大范围。

## 3. 常用命令与注意事项

```powershell
# 若遇 xmake bundle 解压损坏（cannot import module: check/main）
Remove-Item -Recurse -Force "$env:TEMP\.xmake0"

# 配置与编译（本机为 VS 2026）
xmake f -m releasedbg --toolchain=msvc --vs=2026 -y
xmake
```

- `RevertFlags` 保持完全独立，不依赖 Institute Tablet 的状态、配置、前端或 SKSE 存档记录。
- **版本兼容性与维护注意**：当前已测试/适配的最高 Skyrim 版本为 **`1.6.1170`**。原因：`src\RevertHook\RevertHook.cpp` 中的 `kRevertVTableSlot`（`0x12`）依赖 `Revert` 函数在 `RE::VTABLE_TESObjectREFR` 主虚表中的槽位计数；升级适配更高版本时需重新核对该槽位索引。
- 尚未核实的副现象：`Enable()`（`19800 -> 14646` 静态同步写位）在原项目中曾被观察到下一帧才变化，若实测中复现可单独排查，勿用固定等待一帧掩盖。
- `lib/commonlibsse-ng` 为独立 git submodule，修改主仓库时注意不要误改 submodule 工作区。
