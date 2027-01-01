ImpulseTriggersVI - CNF loader
================================

CNF (cnf-ee424ca0e9) loads no mods by itself, so the release ships a
small xinput1_4.dll proxy:

  <CNF>\bin\xinput1_4.dll          forwards XInput to Windows and loads the mods
  <CNF>\mods\*.dll                 every DLL here is loaded (ImpulseTriggersVI, WorldSmith, ...)
  <CNF>\mods\ImpulseTriggersVI.ini  trigger mod configuration

Install:
  1. Create <CNF>\mods\ if it does not exist.
  2. Copy ImpulseTriggersVI.dll and ImpulseTriggersVI.ini into <CNF>\mods\.
  3. Optional: copy WorldSmith's worldsmith.dll into <CNF>\mods\
     (tested with v2026.12.30; F8 / RB + D-pad left opens it).
  4. Copy xinput1_4.dll into <CNF>\bin\ next to cnf.exe.
  5. Start CNF with launch.cmd as usual.

Notes:
  - The proxy forwards every XInput export CNF uses to the real
    C:\Windows\System32\XInput1_4.dll. It also captures CNF's
    XInputSetState grip rumble and hands it to the trigger mod, which merges
    it with the scripted trigger feedback through GameInput.
  - Protagonist Swap Mod (PSM) uses winmm.dll; the two proxies use
    different DLL names and can be installed together. Do NOT copy
    WorldSmith's own winmm.dll into bin\: PSM uses that slot.
  - Every *.dll in <CNF>\mods\ is loaded in name order. WorldSmith
    and ImpulseTriggersVI find the game image independently.
  - CNF maps the game image as private memory rather than as a normal
    loaded module. Both mods find it at its mapped base either way.
  - Logs: <CNF>\mods\ImpulseTriggersVI.log, <CNF>\logs\xinput_proxy.log,
    %LOCALAPPDATA%\worldsmith\worldsmith.log

Rollback:
  Delete <CNF>\bin\xinput1_4.dll and the DLLs you added in
  <CNF>\mods\. Removing only ImpulseTriggersVI.dll disables trigger
  haptics; removing only worldsmith.dll disables the trainer. PSM is not
  affected.

The proxy is open source: see xinput_proxy.cpp and xinput_proxy.def in
this folder. It is built with build_loader.bat (MSVC x64).

WorldSmith is by worldsmithh and the WorldSmith contributors:
https://git.gtahub.st/WorldSmith/WorldSmithTrainerVI (GPL-3.0-or-later).
It is not bundled with this release; install it from its own release.
