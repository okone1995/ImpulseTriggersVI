@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /EHsc /O2 /MT /I src ^
  /Fe:test_haptics.exe ^
  tests\test_haptics.cpp src\haptics.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /EHsc /O2 /MT /I src ^
  /Fe:test_wheel_logic.exe ^
  tests\test_wheel_logic.cpp src\wheel_logic.cpp
if errorlevel 1 exit /b 1
echo Built test_haptics.exe and test_wheel_logic.exe
