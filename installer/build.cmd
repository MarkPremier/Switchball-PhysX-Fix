@echo off
rem Builds installer\out\SwitchballPhysXSetup.exe around dll\out\PhysXLoader64.dll, with the C# compiler that Windows has.
setlocal
cd /d "%~dp0"
if not exist out mkdir out
"%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ /platform:anycpu /win32manifest:app.manifest /resource:..\dll\out\PhysXLoader64.dll,PhysXLoader64.dll /r:System.dll,System.Core.dll,System.Numerics.dll,System.Drawing.dll,System.Windows.Forms.dll,System.Xml.dll,System.Xml.Linq.dll /out:out\SwitchballPhysXSetup.exe Setup.cs
