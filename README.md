# ASLPACK Skyrim Save Fix

Independent SKSE64 plugin (CommonLibSSE-NG + Address Library + MinHook) designed to diagnose and fix stale `TESForm::formFlags` / `inGameFormFlags` bits (starting with `Disabled = 0x800`) left behind when hot-loading saves whose `ChangeForm` omits `kFlags` (`bit 0`).

- **License**: [MIT](LICENSE)
- **Dependency**: `lib/commonlibsse-ng` (git submodule of [alandtse/CommonLibVR](https://github.com/alandtse/CommonLibVR), branch `ng`), `minhook` (via xmake)
- **Build System**: [xmake](xmake.lua) (C++23, MSVC x64)
- **Default Mode**: Read-only probe (`bEnableWrite = false` in [ASLPACK_SkyrimSaveFix.ini](config/ASLPACK_SkyrimSaveFix.ini))

## Quick Build

```powershell
git clone --recursive <repo-url>
xmake f -m releasedbg --toolchain=msvc --vs=2026 -y
xmake
```

Install `build/windows/x64/releasedbg/ASLPACK_SkyrimSaveFix.dll` (and optionally `.pdb`) plus `config/ASLPACK_SkyrimSaveFix.ini` into `Data/SKSE/Plugins/` (or a standalone MO2 mod under `SKSE/Plugins/`).

## Documentation

- **Next Session Handoff**: [docs/HANDOFF.md](docs/HANDOFF.md)
- **Project Docs (Design Decisions & Implementation)**:
  - [docs/project/01_Session_Decisions.md](docs/project/01_Session_Decisions.md)
  - [docs/project/02_Plugin_Implementation.md](docs/project/02_Plugin_Implementation.md)
- **Reverse-Engineering & Original Experiments Archive**:
  - [docs/research/README.md](docs/research/README.md)
  - [docs/research/01_Design.md](docs/research/01_Design.md)
  - [docs/research/02_Evidence.md](docs/research/02_Evidence.md)
  - [docs/research/03_Verification.md](docs/research/03_Verification.md)
  - [docs/research/04_Experiments.md](docs/research/04_Experiments.md)
  - [docs/research/11_LoadTail.md](docs/research/11_LoadTail.md)
  - Ghidra dumps: `docs/research/05_*.txt` – `12_*.txt`
