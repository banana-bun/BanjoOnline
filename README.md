# BanjoOnline

Online co-op for **Banjo-Kazooie** on Windows with **Steam Friends lobbies (`SteamLink`)**, **live character skin swapping**, **intro skip**, and a **standalone launcher-free `.exe`**.

> **This is a modified fork of [Lebbitheplow/BanjoCoop](https://github.com/Lebbitheplow/BanjoCoop)** built on top of **[BanjoRecomp](https://github.com/BanjoRecomp/BanjoRecomp)** and inspired by **[cranebeaker/ocarina-coop](https://github.com/cranebeaker/ocarina-coop)**. Full upstream credits and licensing details live in [NOTICE.md](NOTICE.md) and [LICENSE](LICENSE).
>
> **No copyrighted game data is included.** You must supply your own legally dumped **Banjo-Kazooie NTSC-U v1.0 (`.z64`)** ROM.

---

## Download & Quick Start

1. Download **`BanjoOnline-v0.1.0-Windows.zip`** from the [**Releases page**](https://github.com/banana-bun/BanjoOnline/releases) and extract it.
2. Drop your **Banjo-Kazooie (USA v1.0) `.z64`** ROM into the extracted folder *(or select it when prompted on first launch)*.
3. Make sure **Steam** is running and logged in on your PC.
4. Launch:
   * **Host:** Double-click **`Host over Steam.bat`** (boots straight into the game and creates a Friends-only Steam Lobby).
   * **Join:** Friends double-click **`Join over Steam.bat`** (boots straight in and automatically joins your Steam Friend's lobby—no IP addresses or port forwarding needed).
   * **Settings / FPS / Controls:** Press **`Esc`** (or **Select/Back**) in-game, or run **`Settings & Controls.bat`**.

*(Direct UDP and Cloudflare Tunnel modes are still available via the in-game Party menu.)*

---

## Controls

| Input | Action |
|---|---|
| **D-Pad Left** | Open **Character Select** (swap character skins live, synced online) |
| **D-Pad Right** | Cycle / minimize / hide the **Banjo Online** HUD card |
| **D-Pad Down** | Open **Party / Host / Join** menu |
| **D-Pad Up** | Open **Chat** |
| **Z** (next to teammate) | Pick up and throw another player |
| **Start** (during New Game intro) | Skip the 5-minute opening cutscene straight to Spiral Mountain |
| **Esc** / **Select** | Open **Settings, FPS/Graphics, & Controls** |

---

## What Syncs

* **Free-roam across worlds:** Players don't have to stay in the same level or map.
* **Shared progression:** Jiggies, Empty Honeycombs, Musical Notes, Jinjos, Mumbo Tokens, Jiggy podiums, and world/lair flags sync across the whole party (collected items disappear for everyone so nothing double-counts). The host's save is the session save.
* **Real-time players & skins:** Puppets in the same map show position, animations, and custom swapped character skins in real time.
* **Enemies & combat:** Shared enemy sync is built in (note from upstream [docs/next.md](docs/next.md): core co-op and free-roam are verified in-game, while late-game bosses and Grunty still need full playthrough testing).

---

## Building from Source (Windows)

Requires **Git**, **CMake**, **Visual Studio 2022 (C++ Build Tools)**, **LLVM 18.1.8** (with MIPS target support for `.nrm` mods), and your own **NTSC-U v1.0 `.z64`** ROM:

```powershell
git clone --recursive https://github.com/banana-bun/BanjoOnline.git
cd BanjoOnline

# 1. Fetch steam_api64.dll (Steamworks.NET 2025.164.1, SHA-256 verified)
powershell -ExecutionPolicy Bypass -File scripts\fetch_steam_api.ps1

# 2. Build native transport DLL (banjocoop_net.dll) & run unit tests
cmake -S src\native -B build-native -DCMAKE_BUILD_TYPE=Release
cmake --build build-native --config Release
.\build-native\Release\bcnet_test.exe

# 3. Build N64Recomp tools & BanjoCoop mod (.nrm)
cmake -S vendor\N64Recomp -B build-tools -DCMAKE_BUILD_TYPE=Release
cmake --build build-tools --config Release --target RecompModTool N64RecompCLI RSPRecomp
powershell -ExecutionPolicy Bypass -File scripts\build_mod.ps1

# 4. Build standalone BanjoOnline.exe (apply patches/banjorecomp-standalone.patch to vendor/BanjoRecomp,
#    decompress your ROM with scripts/decompress_bk.ps1, run N64Recomp/RSPRecomp, then build with Ninja + clang-cl)
```

---

## Credits & License

* **[Lebbitheplow/BanjoCoop](https://github.com/Lebbitheplow/BanjoCoop)** — original Banjo-Kazooie co-op mod, protocol, progression mirror, puppet/enemy sync, and transport architecture (GPL-3.0).
* **[BanjoRecomp](https://github.com/BanjoRecomp/BanjoRecomp)** — static recompilation PC port of *Banjo-Kazooie* (GPL-3.0).
* **[cranebeaker/ocarina-coop](https://github.com/cranebeaker/ocarina-coop)** — inspiration for the standalone launcher-free UX and dynamic flat-C-API `steam_api64.dll` (`AppID 480`) Steam relay pattern.
* **[N64Recomp](https://github.com/N64Recomp/N64Recomp)** & **[N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime)** — static recompiler, `RecompModTool`, and runtime/UI framework (MIT / GPL-3.0).
* **[Banjo-Kazooie Decompilation](https://gitlab.com/banjo.decomp/banjo-kazooie)** & **[BanjoRecompSyms](https://github.com/BanjoRecomp/BanjoRecompSyms)** — symbol tables and decompiled game logic.
* **[Steamworks.NET](https://github.com/rlabrecque/Steamworks.NET)** (redistributable `steam_api64.dll`), **[ENet](https://github.com/lsalzman/enet)**, **[IXWebSocket](https://github.com/machinezone/IXWebSocket)**, **[Mbed TLS](https://github.com/Mbed-TLS/mbedtls)**, and **[SM64CoopDX](https://github.com/coop-deluxe/sm64coopdx)**.

Licensed under **GPL-3.0-or-later** — see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).
