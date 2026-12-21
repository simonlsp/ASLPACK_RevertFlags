# 原项目实验记录摘录

> 本页保留当时的观察和解释。结论以 02_Evidence.md 为准。相对链接已按新目录调整，根目录为 D:\Develop\ASLPACK_EP2_InstituteTablet_Backend。以下为原文第 5–44 行。

## 问题背景

本步骤承接原 [步骤 12 第 8 项](../ASLPACK_EP2_InstituteTablet_Backend/docs/Procedures/3_5_Procedure/12_Wrap_Up_Fixes.md)（游戏内直接读档报错）以及 `FOB Report & Cross-Cell Move` 实机测试暴露的 `TESObjectREFR::Disable()` 同帧时序问题。

在真实游戏常见场景（如**部署随从 → 被击倒自动读快速存档 / 游戏内直接读档 / 退回主菜单再读档**）下，若目标存档中对应随从没有记录 `ChangeForm`（例如装 MOD 前的旧档，或装 MOD 后但从未部署过该随从的存档），读档后 `SessionManager` 的 `SanityCheck()` 会报**「角色处于非部署态（`AVAILABLE`），但对应的 `BindingActor` 仍为 `Enabled`」**，进而触发致命停机。

---

## 已证实的实机实验结果（2026-12-20，下一会话无需重复测）

全部测试均在最新 `backend` DLL（含 `10_1`–`10_2` 重构与 `DebugTests` 修复）+ `frontend/dist/` `REAL` 产物上实测通过：

### A. ChangeForm 同进程读档对照矩阵

| 编号 | 操作序列 | 结果 | 说明 |
|---|---|---|---|
| T1 | `存档 27`（装 MOD 前）→ 装 MOD → 部署随从 → **游戏内加载 27** | **报错**（`AVAILABLE`，Actor `Enabled`） | 读档后 Actor 保持上一会话的 `Enabled` |
| T2 | `存档 27` → 装 MOD → `存档 28`（已装 MOD、未部署）→ 部署随从 → **游戏内加载 28** | **报错**（`AVAILABLE`，Actor `Enabled`） | 排除「装 MOD 前的旧档没有覆盖来源」假设 |
| T3 | `存档 27` → 装 MOD → `存档 28` → 部署（看到出现）→ 撤回（看到消失）→ **游戏内加载 27** | **通过** | 排除「`Disable()` 实现失效」假设 |
| T4 | **冷启动** → 读「有随从部署」存档 | **通过** | 随从正确 `Enabled` 且位于对应位置 |
| T5 | 在 T4 之后 → 读「无随从部署」存档（游戏内直读 **或** 退回主菜单再读） | **报错**（`AVAILABLE`，Actor `Enabled`） | 退回主菜单同样无效，只有进程内第一次读档特殊 |
| T6 | **冷启动** → 读「无随从部署」存档 → 再读「有随从部署」存档 | **通过** | 目标存档含 `Enabled` 的 ChangeForm，可覆盖 `Disabled` |
| T7 | **关键验证**：部署随从 → 撤回 → 存档 `Save X`（使该随从写入含 `Disabled` 的 ChangeForm）→ 再部署 → **读 `Save X`** | **通过** | **决定性证实问题由 Skyrim `ChangeForm` 缺失覆盖导致** |

### B. `TESObjectREFR::Disable()` 同帧时序实测

在 **`FOB Report & Cross-Cell Move`**（`B_ModGameobject.FOB.CrossCellMoveAndReport`）中：
- `CrossCell.AfterRetract` 在 `RetractFollowerFromFOB` 返回后的**同一帧**立即检查：
  - `retractErr=no, status=AVAILABLE, actorDisabled=false`；
- 紧接着在后续帧切到 `MENU_PAUSED` 运行 **`SaveState & SanityCheck`**（`A_BackendInfrastructure.Session.SaveStateAndSanityCheck`）：
  - **通过**（`actorDisabled` 已变为 `true`）。

### C. 其他相关已核对事实（源码级）

- CommonLibSSE-NG 的 `RE::TESObjectREFR::IsDisabled()`（[TESObjectREFR.cpp:722-725](../ASLPACK_EP2_InstituteTablet_Backend/backend/lib/commonlibsse-ng/src/RE/T/TESObjectREFR.cpp#L722-L725)）实现为 `(GetFormFlags() & RecordFlags::kInitiallyDisabled) != 0`（`1 << 11`）。
- CommonLibSSE-NG 的 `RE::TESObjectREFR::Disable()`（[TESObjectREFR.cpp:1046-1049](../ASLPACK_EP2_InstituteTablet_Backend/backend/lib/commonlibsse-ng/src/RE/T/TESObjectREFR.cpp#L1046-L1049)）调用虚函数 `0x89`，无 `abFadeOut` 同步参数。
- [ObjectReference.cpp:254-264](../ASLPACK_EP2_InstituteTablet_Backend/backend/src/SL_Lib/TESV/Form/Implementation/VolatileForm/ObjectReference/ObjectReference.cpp#L254-L264) 直接调用 `ThisREFRPtr->Disable()`；[Follower_State_Transaction.cpp:210-217](../ASLPACK_EP2_InstituteTablet_Backend/backend/src/IT_MOD/ModObjects/EntitySystem/Follower/Follower_State_Transaction.cpp#L210-L217) 顺序为 `Disable()` → `MoveToObject(StorageXMarkerRef)` → `HomeMarker->MoveToObject(StorageXMarkerRef)`。
- 除本次新增的 `CrossCellMoveAndReportTest.cpp` 和 `SaveStateRoundtripTest.cpp`（通过 `SanityCheck()`）外，其余随从 `DebugTests` 均未检查 `IsDisabled()` / `Disable()` / `Enable()`。
- [SessionManager.cpp:20-64](../ASLPACK_EP2_InstituteTablet_Backend/backend/src/IT_MOD/BackendManager/SessionManager/SessionManager.cpp#L20-L64) 中 `NewGameCallback`（`SetRevertCallback`）只做 `Clear()` → `PushClearEvent()` → `Config()`；[SessionManager.cpp:186-205](../ASLPACK_EP2_InstituteTablet_Backend/backend/src/IT_MOD/BackendManager/SessionManager/SessionManager.cpp#L186-L205) 中 `NewGame` / `PostLoadGame` 直接执行 `SanityCheck()`。

## 后续补充（独立于上方原文）

用户确认所有测试随从都是持久引用。部署和撤回各在一次 C++ 函数调用中发起跨 Cell 移动及启禁操作。用户观察到 Enable 和 Disable 均有本次调用内读数未变、下一帧才变化的情况。原实验留有撤回同帧及后续帧对照，未给出部署侧同等粒度的逐帧日志。两方向分别验证，见第二篇末尾。
