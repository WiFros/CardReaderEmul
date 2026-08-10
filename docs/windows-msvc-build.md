# Windows x64 Qt/MSVC build

The native Windows build uses MSVC 2022, Qt 6.8.3 for MSVC 2022 x64, CMake,
Ninja, and the exact LibOSDP v3.2.6 dependency. The PowerShell build script
downloads LibOSDP and its pinned `c-utils` submodule source, builds both the
dependency and emulator, runs CTest, and creates a deployable ZIP.

## Required tools

- Visual Studio 2022 Build Tools with **Desktop development with C++**
- Qt 6.8.3 MSVC 2022 64-bit: Core, Widgets, and SerialPort
- CMake and Ninja
- PowerShell 7

The current development machine uses these locations:

```text
C:\Qt\6.8.3\msvc2022_64
C:\Qt\Tools\CMake_64\bin\cmake.exe
C:\Qt\Tools\Ninja\ninja.exe
```

MSVC is discovered with Visual Studio's `vswhere.exe`; its installation path is
not hard-coded.

## Build, test, and package

Open PowerShell 7 and run the script from the repository:

```powershell
pwsh -ExecutionPolicy Bypass -File .\scripts\build-windows.ps1
```

From WSL, invoke the same Windows PowerShell script with:

```sh
"/mnt/c/Program Files/PowerShell/7/pwsh.exe" \
  -NoProfile -ExecutionPolicy Bypass \
  -File "$(wslpath -w scripts/build-windows.ps1)"
```

Optional switches:

```powershell
# Build against debug Qt libraries
.\scripts\build-windows.ps1 -Configuration Debug

# Compile without running tests or creating a deployment package
.\scripts\build-windows.ps1 -SkipTests -SkipDeploy
```

Build caches and outputs are kept outside the Git worktree:

```text
%LOCALAPPDATA%\CardReader\build
%LOCALAPPDATA%\CardReader\install
%LOCALAPPDATA%\CardReader\dist\windows-x64
%LOCALAPPDATA%\CardReader\dist\osdp-reader-emulator-windows-x64.zip
dist\osdp-reader-emulator-windows-x64.zip (Git-ignored project copy)
```

The deployment directory contains the emulator executable, required Qt DLLs,
the Windows platform plugin, and the MSVC runtime selected by `windeployqt`.
LibOSDP is linked statically.

Qt recommends `windeployqt` for collecting Windows runtime dependencies:
[Qt for Windows deployment](https://doc.qt.io/qt-6/windows-deployment.html).
MSVC 2022 is a supported Qt Windows compiler:
[Qt for Windows](https://doc.qt.io/qt-6/windows.html).

## Run

```powershell
& "$env:LOCALAPPDATA\CardReader\dist\windows-x64\osdp-reader-emulator.exe"
```

Press **Refresh** to enumerate native Windows `COM` ports. Select the controller's
serial settings and PD address, then press **Connect**. The state changes from
**waiting for CP** to **CP online** after valid controller polling begins.

Phase 4 does not enable **Tag Card** yet. It verifies native serial connection,
PD discovery, controller-online state, and OSDP RX/TX monitoring.
