@echo off
setlocal
set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\Wbem;%SystemRoot%\System32\WindowsPowerShell\v1.0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist out mkdir out
if not defined SDK set "SDK=%~dp0..\..\Infernal-PhysX-Fix\sdk284"
set CF=/nologo /c /O2 /MT /EHsc /W3 /std:c++17 /DWIN32 /DWIN64 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /wd4996 /wd5033 /Foout\ /I"%SDK%\Physics\include" /I"%SDK%\Foundation\include" /I"%SDK%\Cooking\include" /I"%SDK%\PhysXLoader\include"
if not defined SKIP_fx fxc /nologo /T vs_5_1 /E vs_drop /O3 /Fh out\vs_drop.h /Vn g_vs_drop water.hlsl >nul || exit /b 1
if not defined SKIP_fx fxc /nologo /T ps_5_1 /E ps_drop /O3 /Fh out\ps_drop.h /Vn g_ps_drop water.hlsl >nul || exit /b 1
if not defined SKIP_fx fxc /nologo /T ps_5_1 /E ps_smooth /O3 /Fh out\ps_smooth.h /Vn g_ps_smooth water.hlsl >nul || exit /b 1
if not defined SKIP_fx fxc /nologo /T ps_5_1 /E ps_smooth /DMSAA /O3 /Fh out\ps_smooth_ms.h /Vn g_ps_smooth_ms water.hlsl >nul || exit /b 1
if not defined SKIP_fx fxc /nologo /T vs_5_1 /E vs_full /O3 /Fh out\vs_full.h /Vn g_vs_full water.hlsl >nul || exit /b 1
if not defined SKIP_fx fxc /nologo /T ps_5_1 /E ps_full /O3 /Fh out\ps_full.h /Vn g_ps_full water.hlsl >nul || exit /b 1
if not defined SKIP_fx for %%s in (vs_globe ps_globe vs_drop07 ps_drop07 ps_full07) do (
  for /f "tokens=1 delims=_" %%t in ("%%s") do fxc /nologo /T %%t_5_1 /E %%s /O3 /Fh out\%%s.h /Vn g_%%s water.hlsl >nul || exit /b 1
)
cl %CF% /MP water.cpp hooks.cpp render.cpp sound.cpp music.cpp bonus.cpp clothlook.cpp rope.cpp menu.cpp shadow.cpp bulb.cpp || exit /b 1
link /nologo /DLL /OUT:out\PhysXLoader64.dll /IMPLIB:out\PhysXLoader64.lib out\water.obj out\hooks.obj out\render.obj out\sound.obj out\music.obj out\bonus.obj out\clothlook.obj out\rope.obj out\menu.obj out\shadow.obj out\bulb.obj user32.lib || exit /b 1
if not defined SKIP_harness if exist harness.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS /wd4996 /DWIN32 /DWIN64 /I"%SDK%\Physics\include" /I"%SDK%\Foundation\include" /I"%SDK%\Cooking\include" /I"%SDK%\PhysXLoader\include" harness.cpp /Foout\harness.obj /Fe:out\harness.exe || exit /b 1
if not defined SKIP_balltest if exist balltest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS /wd4996 /DWIN32 /DWIN64 /I"%SDK%\Physics\include" /I"%SDK%\Foundation\include" /I"%SDK%\Cooking\include" /I"%SDK%\PhysXLoader\include" balltest.cpp /Foout\balltest.obj /Fe:out\balltest.exe || exit /b 1
if not defined SKIP_rtest if exist rtest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS rtest.cpp /Foout\rtest.obj /Fe:out\rtest.exe /link d3d12.lib dxgi.lib d3dcompiler.lib || exit /b 1
if not defined SKIP_musictest if exist musictest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS musictest.cpp /Foout\musictest.obj /Fe:out\musictest.exe || exit /b 1
if not defined SKIP_bonustest if exist bonustest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS bonustest.cpp /Foout\bonustest.obj /Fe:out\bonustest.exe || exit /b 1
if not defined SKIP_clothtest if exist clothtest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS /wd4996 /DWIN32 /DWIN64 /I"%SDK%\Physics\include" /I"%SDK%\Foundation\include" /I"%SDK%\Cooking\include" /I"%SDK%\PhysXLoader\include" clothtest.cpp /Foout\clothtest.obj /Fe:out\clothtest.exe || exit /b 1
if not defined SKIP_ropetest if exist ropetest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS /wd4996 /DWIN32 /DWIN64 /I"%SDK%\Physics\include" /I"%SDK%\Foundation\include" /I"%SDK%\Cooking\include" /I"%SDK%\PhysXLoader\include" ropetest.cpp /Foout\ropetest.obj /Fe:out\ropetest.exe || exit /b 1
if not defined SKIP_mp4 if exist mp4.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS mp4.cpp /Foout\mp4.obj /Fe:out\mp4.exe /link mfplat.lib mfreadwrite.lib mfuuid.lib ole32.lib || exit /b 1
if not defined SKIP_shadowtest if exist shadowtest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS shadowtest.cpp /Foout\shadowtest.obj /Fe:out\shadowtest.exe || exit /b 1
if not defined SKIP_globetest if exist globetest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS globetest.cpp /Foout\globetest.obj /Fe:out\globetest.exe /link d3d11.lib d3dcompiler.lib dxguid.lib || exit /b 1
if not defined SKIP_cannontest if exist cannontest.cpp cl /nologo /O2 /MD /EHsc /W3 /std:c++17 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS cannontest.cpp /Foout\cannontest.obj /Fe:out\cannontest.exe || exit /b 1
