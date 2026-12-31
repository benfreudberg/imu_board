@echo off
rem Builds the setup program with the compiler that is part of Windows, nothing has to be installed.
set NET=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319
cd /d "%~dp0"
"%NET%\csc.exe" /nologo /target:winexe /platform:anycpu /optimize /warn:4 /out:..\latest_binaries\tracker_setup.exe /resource:Window.xaml,Window.xaml /lib:"%NET%\WPF" /r:PresentationFramework.dll /r:PresentationCore.dll /r:WindowsBase.dll /r:System.Xaml.dll *.cs
