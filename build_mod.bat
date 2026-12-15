@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /LD /MT /std:c++20 /EHsc /O2 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX ^
  /I src /I third_party\minhook\include ^
  /Fe:ImpulseTriggersVI.dll ^
  src\mod.cpp src\native_invoker.cpp src\process_memory.cpp src\log.cpp ^
  src\config.cpp src\gameinput_output.cpp src\sdl_hook.cpp src\xinput_input.cpp src\haptics.cpp ^
  src\wheel_logic.cpp src\wheel_telemetry.cpp ^
  third_party\minhook\src\buffer.c third_party\minhook\src\hook.c third_party\minhook\src\trampoline.c third_party\minhook\src\hde\hde64.c ^
  /link user32.lib
if errorlevel 1 exit /b 1
echo Built ImpulseTriggersVI.dll
