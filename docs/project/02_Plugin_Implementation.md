# 02  独立插件实现与构建记录

> 日期：2026-12-21 · 当前版本：`v0.1.0` · 许可证：MIT

## 1. 工程结构

```text
RevertFlags/
├── xmake.lua                          # 构建脚本（C++23, MSVC x64, commonlibsse-ng.plugin, minhook）
├── LICENSE                            # GitHub 官方 MIT 协议
├── .gitignore                         # GitHub 官方 C++ .gitignore + 构建/IDE 忽略项
├── .gitmodules                        # lib/commonlibsse-ng submodule 定义
├── config/
│   └── RevertFlags.ini                # 默认配置（bEnableWrite = false 只读探针）
├── lib/
│   └── commonlibsse-ng/               # Git submodule -> alandtse/CommonLibVR (branch: ng, 539d4ce5)
├── src/
│   ├── pch.h                          # 预编译头
│   ├── Config.h / Config.cpp          # 轻量 Win32 INI 解析与掩码安全裁剪
│   ├── Baseline.h / Baseline.cpp      # kDataLoaded 一次性只读基线采集（无锁二分查找）
│   ├── Telemetry.h / Telemetry.cpp    # 4096 槽无锁环形缓冲 + kPostLoadGame 刷盘与二次采样
│   ├── RevertHook.h / RevertHook.cpp  # VTABLE 槽 0x12 跨版本解析 + MinHook 函数体 detour
│   └── main.cpp                       # SKSEPlugin_Load 与消息监听
└── docs/
    ├── HANDOFF.md                     # 下次会话交接文档
    ├── project/                       # 本项目设计与实现文档
    └── research/                      # 原逆向记录与 Ghidra 原始输出归档
```

## 2. 关键实现细节

- **依赖独立化**：最初参考了 `D:\Develop\ASLPACK_EP2_InstituteTablet_Backend\backend\xmake.lua`，现已将 `commonlibsse-ng` 完整迁移为本仓库 `lib/commonlibsse-ng` git submodule（来源 `https://github.com/alandtse/CommonLibVR.git`，分支 `ng`，提交 `539d4ce50969e8d23f4d507a7bc3dd955a4de93f`，含嵌套 submodule `extern/openvr` 提交 `ebdea152f8aac77e9a6db29682b81d762159df7e`）。
- **跨版本 Hook 解析**：`RevertHook::Install()` 读取 `RE::VTABLE_TESObjectREFR[0]` 的 `0x12` 槽（`+0x90`），校验地址落在 Skyrim `.text` 段内后记录 VA / RVA / 前 16 字节序言，再由 MinHook 安装 detour。若其他 mod 已将虚表槽改写到外部模块，则安全拒绝 detour 并记录警告。
- **最高适配版本说明**：当前程序已测试/适配的最高 Skyrim 版本为 **`1.6.1170`**。原因：`src\RevertHook\RevertHook.cpp` 中的 `kRevertVTableSlot` 常量（`0x12`）依赖 `Revert` 函数在 `RE::VTABLE_TESObjectREFR` 中的虚表槽位计数，后期适配更高版本时需复核该槽位是否发生偏移（并同步检查 `lib/commonlibsse-ng` submodule）。
- **基线安全性**：`Baseline::BuildOnce()` 仅在首次 `kDataLoaded` 运行，使用 `RE::BSReadLockGuard` 读取 `TESForm::GetAllForms()`；存储 `initialFormFlags`、`initialInGameFlags`、`baseFormID`、`formType` 与元数据标记并按 `FormID` 排序发布，之后永久只读。
- **热路径无锁**：`RevertDetour` 内零堆分配、零文件 IO、零全局表锁；记录写入固定大小环形缓冲，在 `kPostLoadGame` 时统一刷盘并二次采样 `watched` / `touched` 引用的最终状态与 `Cell`。
- **只读保护**：默认 `bEnableWrite = false`；启用写入时也仅按 `uFormFlagsRevertMask & 0x912860` 与 `uInGameFlagsRevertMask & 0x3F` 做纯位运算写回，不调用 `Enable` / `Disable` / `SetDisabled` / `AddChange` / `SetAltered`。

## 3. 配置项说明（`RevertFlags.ini`）

| 键 | 默认值 | 说明 |
|---|---|---|
| `bEnableWrite` | `false` | `false` 为只读探针；确认日志命中后再改 `true`。 |
| `bWriteBeforeOriginal` | `false` | `false` = Post-hook 写；`true` = Pre-hook 写。 |
| `bIncludeREFR` | `false` | 首轮仅采 `ACHR`，设为 `true` 时同时采普通 `REFR`。 |
| `bSkipWithEnableParentOrChildren` | `true` | 跳过含 `0x36`/`0x37` 父子关系的引用。 |
| `bRequirePersistentMatch` | `true` | 跳过 `0x400` 与 `inGameFormFlags 0x40` 不一致的引用。 |
| `uFormFlagsRevertMask` | `0x800` | 待恢复 `formFlags` 掩码（硬裁剪 `& 0x912860`）。 |
| `uInGameFlagsRevertMask` | `0x0` | 待恢复 `inGameFormFlags` 掩码（硬裁剪 `& 0x3F`）。 |
| `bLogOnlyCandidatesOrWatched` | `true` | 仅记录关注引用、候选或有 diff 的命中。 |
| `sWatchedForms` | `ASLPACK_EP2_InstituteForce.esp:0x000A01` | 逗号分隔的 `Plugin.esp:0xLOCALID` 或 `0xRUNTIMEID`。 |

## 4. 构建问题与修复记录

1. **xmake bundle 解压缓存损坏**：首次 `xmake f` 报 `cannot import module: check, not found!`，栈指向 `%TEMP%\.xmake0\3.0.7+HEAD.77d94ad9d`。删除 `$env:TEMP\.xmake0` 让 `xmake` 重新解压后恢复正常。
2. **Windows `min` 宏冲突**：`src/Telemetry.cpp` 两处 `std::min` 报 C2589/C2059，已改为 `(std::min)` 修复。
3. **验证环境**：Visual Studio 2026 (x64) + xmake v3.0.7，`minhook v1.3.4`、`spdlog v1.17.0`、`directxtk 24.2.0`、`commonlibsse-ng` 均成功编译链接，产物位于 `build/windows/x64/releasedbg/RevertFlags.dll`。

## 5. 文档目录说明

原项目根目录下的所有逆向与实验文档（`01`–`12` 及原 `README.md`）已归档至 `docs/research/`（注：统一使用标准拼写 `research`）。
