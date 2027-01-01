# ImpulseTriggersVI

**Xbox impulse-trigger haptics for GTA VI on larp / DelusionFix, Darner, Tequila, Vodka and CNF**  
**给 GTA VI（larp / DelusionFix、Darner、Tequila、Vodka、CNF）补上 Xbox 脉冲扳机震动**

---

## 为什么做这个 / Why this exists

**中文**

R\* 在 Xbox Series X|S 上发售 GTA VI，却没有适配手柄的脉冲扳机。Xbox 手柄从 2013 年的 Xbox One 开始就有左右独立的扳机马达；一个几十亿美元的项目，连 Xbox 手柄早就支持的硬件能力都不愿意适配，Xbox 玩家得到的不是“次世代体验”，而是被区别对待。

这个 mod 不替换原版震动。它保留游戏本身的握把震动，在此基础上把刹车/ABS、牵引力、漂移、换挡、撞击这些本该有的扳机反馈补回来。

**English**

Rockstar shipped GTA VI on Xbox Series X|S without impulse-trigger support. Xbox controllers have had independent left/right trigger motors since the 2013 Xbox One. A multi-billion-dollar release that ignores hardware Xbox controllers have supported for a decade is not giving Xbox players parity — it is leaving a core part of the controller unused.

This mod does not replace the game's vibration. It keeps the original grip rumble and adds the missing brake/ABS, traction, drift, shift and impact feedback on the triggers.

---

## 支持情况 / Compatibility

测试游戏版本 / Tested game build: **1.0.2.1**  
CNF 测试构建 / Tested CNF build: **cnf-ee424ca0e9**

| 启动器 / Launcher | 加载方式 / How it loads |
|---|---|
| larp / DelusionFix、Darner、Tequila、Vodka、Vodka Continued | 直接放进 `mods\` / plain DLL in `mods\` |
| CNF `cnf-ee424ca0e9` | `mods\*.dll`（ImpulseTriggersVI、WorldSmith 等）+ `bin\xinput1_4.dll` 代理 / loader proxy |

CNF 与 Protagonist Swap Mod（PSM，占用 `winmm.dll`）可以同时使用；CNF 代理会加载 `mods\` 下的所有 DLL，WorldSmith 也可以放在同一目录。  
The CNF loader coexists with Protagonist Swap Mod (PSM, which uses `winmm.dll`); it loads every DLL in `mods\`, so WorldSmith can sit beside the trigger mod.

---

## 功能 / Features

| 中文 | English |
|---|---|
| **整体手感：类似 Forza 的脉冲扳机震动——刹车、牵引力、漂移、换挡、撞击分别驱动左右扳机** | **Overall feel: Forza-style impulse-trigger haptics — independent brake, traction, drift, shift and impact feedback on the triggers** |
| **真实车轮滑移：只读读取每个车轮的 omega/半径/纵向滑移；驱动轮 wheelspin 驱动右扳机，braking slip/lock-up 驱动左扳机** | **Real wheel slip: read-only per-wheel omega/radius/longitudinal slip; driven-wheel wheelspin drives RT, braking slip/lock-up drives LT** |
| 左扳机：轻刹底震 + 15Hz 帧率无关 ABS 点刹 | Left trigger: light brake rumble + 15 Hz frame-rate-independent ABS pulsing |
| 右扳机：起步牵引力、漂移滑移角、升挡脉冲、引擎损伤抖动 | Right trigger: launch traction loss, drift slip angle, upshift pulses, engine damage |
| 撞击/落地：双扳机短脉冲 | Impacts/landings: short pulses on both triggers |
| 原版握把震动：捕获 larp 的 `SDL_RumbleGamepad`，与扳机一起通过 GameInput 输出 | Original grip rumble: hook larp's `SDL_RumbleGamepad`, merge it with triggers through GameInput |
| 安全回退：native / GameInput / SDL 任一未就绪时保持被动，不吞原版震动 | Safe fallback: stays passive unless native, GameInput and SDL are all ready |
| 退出/卸载时写入全零，避免手柄常震 | Writes all-zero rumble on exit/unload |
| 不包含任何游戏文件，纯 mod | No game files; mod only |

---

## 支持的手柄 / Supported controllers

| 手柄 / Controller | USB | 官方无线适配器 / Official Wireless Adapter | 蓝牙 / Bluetooth |
|---|---|---|---|
| Xbox One（带扳机马达 / with impulse triggers） | ✅ | ✅ 已测试 / tested | ⚠️ 可能不暴露扳机马达 / may not expose triggers |
| Xbox Series X\|S | ✅ 已测试 / tested | ✅ 同一 GIP 路径 / same GIP path | ⚠️ 可能不暴露扳机马达 / may not expose triggers |
| Xbox 360 | ❌ 没有扳机马达 / no trigger motors | ❌ | ❌ |

测试环境 / Tested with:

- Xbox One 手柄 + 官方 Xbox 无线适配器（无线）/ Xbox One controller + official Xbox Wireless Adapter (wireless)
- Xbox Series X 手柄 + USB-C（有线）/ Xbox Series X controller + USB-C (wired)
- larp / DelusionFix v1.7.2-r3，游戏构建 **1.0.2.1**
- CNF `cnf-ee424ca0e9`：ImpulseTriggersVI + WorldSmith v2026.12.30 + Protagonist Swap Mod alpha 2.3（`winmm.dll`）同时加载
- 与 Protagonist Swap Mod、WorldSmith 同时加载，未出现崩溃或异常，所有功能可正常使用 / loaded together with Protagonist Swap Mod and WorldSmith with no crashes or abnormalities; all features work normally

> 蓝牙模式通常不会把脉冲扳机暴露给 Windows；想要扳机震动，请用 USB 或官方无线适配器。  
> Bluetooth usually does not expose impulse triggers to Windows. Use USB or the official wireless adapter.

---

## 安装 / Installation

### larp / DelusionFix、Darner、Tequila、Vodka / Vodka Continued

1. 把 `ImpulseTriggersVI.dll` 放进启动器的 `mods\` 目录。  
   Copy `ImpulseTriggersVI.dll` into the launcher's `mods\` folder.
2. 启动游戏。首次启动会自动生成 `ImpulseTriggersVI.ini`。  
   Launch the game. `ImpulseTriggersVI.ini` is created on first run.
3. 确保 `GameInputSvc` 服务正在运行。  
   Make sure the `GameInputSvc` Windows service is running.
4. 建议使用 USB 直连或官方 Xbox 无线适配器。  
   Prefer USB or the official Xbox Wireless Adapter.

日志 / Log: `mods\ImpulseTriggersVI.log`

### CNF（`cnf-ee424ca0e9`）

CNF 没有 `mods` 加载器，所以发布包附带一个 `xinput1_4.dll` 代理加载器；它会加载 `mods\` 下的所有 `.dll`。  
CNF has no mod loader, so the release includes a small `xinput1_4.dll` proxy; it loads every `.dll` in `mods\`.

1. 在 CNF 目录下新建 `mods\`，把 `ImpulseTriggersVI.dll` 和 `ImpulseTriggersVI.ini` 放进去。  
   Create `mods\` in the CNF folder and copy `ImpulseTriggersVI.dll` and `ImpulseTriggersVI.ini` into it.
2. （可选 / Optional）把 WorldSmith 的 `worldsmith.dll` 也放进 `mods\`（已测试 v2026.12.30）；进游戏后按 **F8** 打开，手柄 **RB + 左方向键**。不要放 WorldSmith 自带的 `winmm.dll`，PSM 已占用该槽。  
   Put WorldSmith's `worldsmith.dll` in `mods\` too (tested with v2026.12.30); press **F8** in game (controller: **RB + D-pad left**). Do not use WorldSmith's own `winmm.dll`: PSM already owns that slot.
3. 把发布包 `cnf\xinput1_4.dll` 复制到 `<CNF>\bin\`（与 `cnf.exe` 同目录）。  
   Copy the release's `cnf\xinput1_4.dll` into `<CNF>\bin\` next to `cnf.exe`.
4. 照常运行 `launch.cmd` 启动 CNF；代理会把 XInput 转发给系统 DLL，同时加载 `mods\` 里的全部 DLL。  
   Start CNF with `launch.cmd` as usual; the proxy forwards XInput to Windows and loads every DLL in `mods\`.
5. 不要覆盖 `bin\winmm.dll`：PSM（如已安装）使用它；两个代理互不冲突。  
   Do not overwrite `bin\winmm.dll`: PSM (if installed) uses it; the two proxies do not conflict.

日志 / Logs: `mods\ImpulseTriggersVI.log`、`logs\xinput_proxy.log`、`%LOCALAPPDATA%\worldsmith\worldsmith.log`

回退 / Rollback: 删除 `<CNF>\bin\xinput1_4.dll` 和 `mods\` 里对应的 DLL 即可（只删 `ImpulseTriggersVI.dll` 可单独关闭扳机震动）；PSM 不受影响。  
Delete `<CNF>\bin\xinput1_4.dll` and the corresponding DLLs in `mods\` (removing just `ImpulseTriggersVI.dll` disables trigger haptics only); PSM is unaffected.

只有以下三项都就绪，mod 才会接管震动；否则保持被动，不吞原版震动：  
The mod only takes over when all three are ready; otherwise it stays passive and leaves native rumble untouched:

- native handler 解析 + `UpdateAll` Hook 成功  
  native handlers resolved and `UpdateAll` hooked
- `GameInput: gamepad acquired`  
  GameInput acquired a gamepad
- `SDL: hooked SDL3 SDL_RumbleGamepad`  
  larp's `SDL_RumbleGamepad` hooked

---

## 配置 / Configuration

`ImpulseTriggersVI.ini`：保存后约 1 秒内自动热重载（包括 `output_hz`）。  
`ImpulseTriggersVI.ini`: changes hot-reload within about a second, including `output_hz`.

默认 `slip_source=wheel`：使用真实车轮滑移；若车轮内存读取失败/构建不匹配，自动回退到 `body` 车身速度算法。  
Default `slip_source=wheel`: use real wheel slip; if the wheel memory read fails or the build does not match, it falls back to the `body` vehicle-speed algorithm automatically.

```ini
[general]
enabled=1
test_mode=0
master_gain=1.0

[left_trigger]
brake_gain=0.14
abs_freq_hz=15
abs_min_brake=0.55
abs_gain=0.25
abs_min_decel=3.0
abs_min_slip_deg=6.0

[right_trigger]
launch_min_throttle=0.75
launch_gain=0.45
launch_min_speed=1.0
launch_max_speed=22.0
drift_min_angle=8.0
drift_gain=0.55
drift_min_speed=4.0
shift_gain=0.28

[shared]
damage_gain=0.22
impact_gain=0.60
landing_gain=0.55
motor_floor=0.08
max_trigger=1.0
trigger_to_grip_gain=0.0
grip_to_trigger_gain=0.0

[wheel]
slip_source=wheel
drive_gain=0.55
lateral_gain=0.35
abs_gain=0.35
drive_onset=0.10
drive_full=0.85
brake_onset=0.08
brake_full=0.55
lateral_onset=0.25
lateral_full=0.75
rt_attack_s=0.16
rt_release_s=0.26
lt_attack_s=0.06
lt_release_s=0.12

[output]
mix_mode=overlay
output_hz=80
log_hz=1
```

### 握把/扳机耦合 / Trigger-grip coupling

`[shared]` 下的两个增益默认 `0.0`，只影响 `mix_mode=overlay`，支持热重载：  
Both gains under `[shared]` default to `0.0`, apply only in `mix_mode=overlay`, and hot-reload:

- `trigger_to_grip_gain`：`max(lt, rt) * gain` 取 max 加到左右握把，不叠加 / adds `max(lt, rt) * gain` to both grips via max
- `grip_to_trigger_gain`：握把当前档位 `max(low, high) * gain` 加到对应扳机，但仅在该扳机输入 > 0.05 时生效 / adds grip level to a trigger only when that trigger input is above 0.05

### 输出混合模式 / Output mix mode

`[output]` 下的 `mix_mode` 支持热重载（`test_mode=1` 时诊断模式优先）：  
`mix_mode` under `[output]` hot-reloads (`test_mode=1` takes precedence):

| 值 / Value | 行为 / Behavior |
|---|---|
| `overlay`（默认 / default） | 原版握把 + 脚本扳机取 max，保留原版震动并叠加扳机反馈 / original grip plus scripted triggers, max-merged |
| `native` | 只输出游戏原来的握把/扳机震动，脚本扳机不接管 / original game rumble only |
| `replace` | 握把清零，只输出脚本计算的扳机震动 / scripted triggers only, grip cleared |
| `off` | 放行 `SDL_RumbleGamepad` 到原函数并停止 GameInput 输出，等同于不接管震动 / bypass the mod and let SDL drive native rumble |

切回其他模式时会重新接管并丢弃旧缓存值；退出/卸载时也会恢复 passthrough，避免 Hook 残留。  
Switching back re-engages the hook and drops stale captured values; exit/unload also enables passthrough so the hook cannot remain in control.

### 诊断模式 / Diagnostic mode

设 `test_mode=1`，每 12 秒循环：  
Set `test_mode=1` for a 12-second cycle:

| 时间 / Time | 输出 / Output |
|---|---|
| 0–2s | 左扳机 100% / left trigger 100% |
| 2–4s | 右扳机 100% / right trigger 100% |
| 4–6s | 双扳机 100% / both triggers 100% |
| 6–8s | 左右握把 50% / both grips 50% |
| 8–10s | 四个马达全 100% / all four motors 100% |
| 10–12s | 静默 / silence |

---

## 工作原理 / How it works

```
UpdateAll hook (native invoker, script thread)
  -> PLAYER_PED_ID / GET_VEHICLE_PED_IS_IN
  -> GET_ENTITY_SPEED / GET_ENTITY_SPEED_VECTOR
  -> IS_ENTITY_IN_AIR / GET_VEHICLE_ENGINE_HEALTH
  -> XInput LT/RT raw trigger values
  -> haptics engine -> LT/RT motor values

wheel worker thread @30Hz (read-only)
  -> resolve player vehicle (cached for 1s)
  -> per-wheel omega / radius / longitudinal & lateral slip
  -> consistency checks + SlipDetector confirmation
  -> publish wheelspin / braking-slip / lock-up feedback

SDL_RumbleGamepad hook
  -> capture larp's original grip rumble (low/high)
  -> suppress the original XInput write

output thread @80Hz
  -> Windows.GameInput SetRumbleState(low, high, LT, RT)
```

- Native 调用在游戏脚本线程（`UpdateAll` Hook）上执行。  
  Native calls run on the game's script thread (`UpdateAll` hook).
- 车轮内存读取在独立 worker 线程，只读 `ReadProcessMemory`，不阻塞脚本/渲染线程；实测单次采样约 7–14 微秒。  
  Wheel memory reads run on a dedicated worker thread using read-only `ReadProcessMemory`; the script/render threads are not blocked. A sample typically takes about 7–14 microseconds.
- `slip_source=wheel` 读取失败时自动回退到 `body`；`body` 不使用车轮内存。  
  If `slip_source=wheel` reads fail, it falls back to `body`; `body` does not read wheel memory.
- GameInput 不可用时，`SDL_RumbleGamepad` Hook 会把调用放回原函数，原版震动不受影响。  
  If GameInput is unavailable, the `SDL_RumbleGamepad` hook calls the original function; native rumble is unaffected.
- 车辆油门/刹车读取的是**手柄物理 LT/RT**；纯键盘驾驶暂时不会触发扳机震动。  
  Vehicle throttle/brake reads the physical controller LT/RT; keyboard-only driving does not trigger haptics yet.
- CNF 把游戏镜像以私有内存（`MEM_PRIVATE`）映射，而不是 `MEM_IMAGE`；扫描器同时接受两种映射，仍以唯一的 PE 时间戳 `0x6AF783D4` 识别 1.0.2.1。  
  CNF maps the game image as private memory (`MEM_PRIVATE`) rather than `MEM_IMAGE`; the scanner accepts both and still requires a unique match on the 1.0.2.1 PE timestamp.
- CNF 通过 `XInputSetState` 驱动 Xbox 握把震动（同时也会调用 SDL3）；`xinput1_4.dll` 代理把 `XInputSetState` 交给同一个握把缓存，再由 GameInput 与扳机一起输出。  
  CNF drives Xbox grip rumble through `XInputSetState` (and also uses SDL3); the `xinput1_4.dll` proxy feeds `XInputSetState` into the same grip buffer, and GameInput outputs it together with the triggers.
- CNF 的 `xinput1_4.dll` 代理会依次加载 `mods\` 下的全部 `.dll`；WorldSmith 与本 mod 各自定位游戏镜像，不需要第二个代理，也不占用 `winmm.dll`。  
  The CNF `xinput1_4.dll` proxy loads every `.dll` in `mods\`; WorldSmith and this mod locate the game image independently, so no second proxy is needed and the `winmm.dll` slot stays free for PSM.

---

## 构建 / Build

需要 Visual Studio 2022（MSVC x64）和 Windows 10/11 SDK（含 `GameInput.h` / `gameinput.lib`）。  
Requires Visual Studio 2022 (MSVC x64) and the Windows 10/11 SDK with `GameInput.h` / `gameinput.lib`.

```bat
build_mod.bat
```

产物 / Output: `ImpulseTriggersVI.dll`

CNF 代理加载器 / CNF loader proxy:

```bat
cd cnf
build_loader.bat
```

产物 / Output: `cnf\xinput1_4.dll`

第三方依赖 / Third-party:

- MinHook（BSD-2-Clause），已放在 `third_party/minhook/`  
  MinHook (BSD-2-Clause), bundled in `third_party/minhook/`
- native invoker 改编自 gta6master（MIT），见 `THIRD_PARTY_NOTICES.md`  
  native invoker adapted from gta6master (MIT), see `THIRD_PARTY_NOTICES.md`
- 车轮内存布局/滑移分类逻辑改编自 DriveLab（MIT），见 `THIRD_PARTY_NOTICES.md`  
  wheel memory layout / slip classification adapted from DriveLab (MIT), see `THIRD_PARTY_NOTICES.md`

---

## 排查 / Troubleshooting

- 日志里没有 `GameInput: gamepad acquired`：  
  No `GameInput: gamepad acquired` in the log:
  - 确认手柄在 XInput 里可见，优先 USB 或官方无线适配器  
    Make sure the pad is visible to XInput; prefer USB or the official adapter
  - 管理员启动 `GameInputSvc`  
    Start `GameInputSvc` as administrator
  - 关闭 Steam Input、DS4Windows、reWASD 等会抢占/虚拟化手柄的软件  
    Close Steam Input, DS4Windows, reWASD, or other tools that virtualize/claim the pad
- 日志里没有 `SDL: hooked SDL3 SDL_RumbleGamepad`：larp 的 `SDL3.dll` 尚未加载，mod 保持被动。  
  No `SDL: hooked SDL3 SDL_RumbleGamepad`: larp's `SDL3.dll` is not loaded yet; the mod stays passive.
- 没有任何扳机震动，但握把正常：检查 `enabled=1`、`test_mode=0`。  
  No trigger rumble but grips work: check `enabled=1` and `test_mode=0`.
- 想确认四个马达：临时设 `test_mode=1`。  
  To verify all four motors: set `test_mode=1` temporarily.
- 想确认车轮滑移：看日志 `WHEEL init: vehicle and wheel signatures matched` 和 `WHEEL ... sample_us=... fb=(spin/lock/d/b)`；若 wheel 不可用会自动回退 `body`。  
  To verify wheel slip: look for `WHEEL init: vehicle and wheel signatures matched` and `WHEEL ... sample_us=... fb=(spin/lock/d/b)`; if wheel telemetry is unavailable, it falls back to `body`.

---

## 已知限制 / Known limitations

- 仅支持 **1.0.2.1**。mod 通过 PE 时间戳和 native handler 表签名识别这个构建；换版本后地址/签名会变，扫描找不到匹配镜像，mod 会自动保持被动（不 Hook、不写震动，原版震动正常），不会导致崩溃。支持新版本需要更新 native invoker 并重新测试。  
  Supports **1.0.2.1** only. The mod identifies this build by its PE timestamp and native-handler table signatures. On another build those addresses/signatures change, the scanner cannot find the supported image, and the mod stays passive (no hooks, no rumble writes; native rumble remains untouched). It does not crash. Supporting a new build requires updating the native invoker and re-testing.
- CNF 支持按 **`cnf-ee424ca0e9`** 的加载方式与 XInput 导入序数适配；CNF 更新后若 `cnf.exe` 的导入或 SDL3 行为改变，需要重新验证代理。  
  CNF support targets **`cnf-ee424ca0e9`** and its XInput import ordinals; a newer CNF build that changes those imports or SDL3 behavior needs re-verification.
- 车轮内存读取强绑定 1.0.2.1 的 RVA/签名和 component 布局；校验失败时自动回退 `body` 车身速度算法，不会崩溃。  
  Wheel memory reads are tied to the 1.0.2.1 RVAs/signatures and component layout; on validation failure the mod falls back to the `body` vehicle-speed algorithm instead of crashing.
- 配置支持热重载（含 `output_hz`）。  
  Configuration values hot-reload, including `output_hz`.
- 目前没有游戏内 HUD；调试看 `ImpulseTriggersVI.log`。  
  No in-game HUD yet; use `ImpulseTriggersVI.log`.

---

## License / 许可

GPL-3.0-or-later. See `LICENSE`.

本项目不包含任何游戏文件或资源。  
This project contains no game files or assets.
