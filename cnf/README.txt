ImpulseTriggersVI - CNF loader
================================

CNF (cnf-ee424ca0e9) loads no mods by itself, so the release ships a
small xinput1_4.dll proxy:

  <CNF>\bin\xinput1_4.dll          forwards XInput to Windows and loads the mod
  <CNF>\mods\ImpulseTriggersVI.dll  the trigger haptics mod
  <CNF>\mods\ImpulseTriggersVI.ini  mod configuration

Install:
  1. Create <CNF>\mods\ if it does not exist.
  2. Copy ImpulseTriggersVI.dll and ImpulseTriggersVI.ini into <CNF>\mods\.
  3. Copy xinput1_4.dll into <CNF>\bin\ next to cnf.exe.
  4. Start CNF with launch.cmd as usual.

Notes:
  - The proxy forwards every XInput export CNF uses to the real
    C:\Windows\System32\XInput1_4.dll. It also captures CNF's
    XInputSetState grip rumble and hands it to the mod, which merges it
    with the scripted trigger feedback through GameInput.
  - Protagonist Swap Mod (PSM) uses winmm.dll; the two proxies use
    different DLL names and can be installed together.
  - CNF maps the game image as private memory rather than as a normal
    loaded module. ImpulseTriggersVI scans memory for the 1.0.2.1 PE
    timestamp, so it finds the image at its mapped base either way.
  - Logs: <CNF>\mods\ImpulseTriggersVI.log and <CNF>\logs\xinput_proxy.log

Rollback:
  Delete <CNF>\bin\xinput1_4.dll and <CNF>\mods\ImpulseTriggersVI.dll
  (and optionally the mods folder). PSM is not affected.

The proxy is open source: see xinput_proxy.cpp and xinput_proxy.def in
this folder. It is built with build_loader.bat (MSVC x64).
