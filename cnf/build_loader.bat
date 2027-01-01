@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /LD /MT /std:c++20 /EHsc /O2 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX ^
  xinput_proxy.cpp /Fe:xinput1_4.dll /link /DEF:xinput_proxy.def
if errorlevel 1 exit /b 1
echo Built xinput1_4.dll
echo Copy it to ^<CNF^>\bin\ and ImpulseTriggersVI.dll + .ini to ^<CNF^>\mods\
