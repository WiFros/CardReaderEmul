# OSDP Reader Emulator

Windows desktop software that acts as an OSDP Peripheral Device (PD) so an
access-control controller can be tested without a physical reader. A user-entered
RAW credential will be queued and returned as an OSDP card event on a later
controller `POLL`; the application never writes the raw bit string directly to
RS-485.

## Current status

Phase 4 basic-PD online support is complete:

- C++20/CMake project foundation and Qt Widgets desktop layout
- Windows COM-port enumeration and configurable serial framing through
  QtSerialPort
- pinned LibOSDP v3.2.6 PD adapter with bounded streaming RX and complete-packet
  TX
- Plain OSDP identity and capabilities for one PD / one reader
- dedicated protocol thread owning the serial object, LibOSDP context, and a
  precise 10 ms refresh timer
- asynchronous GUI Connect/Disconnect flow with separate serial-connected,
  controller-waiting, and CP-online states
- raw OSDP RX/TX channel-byte monitoring in the GUI
- matching-address ID/CAP discovery and repeated polling verification against a
  real LibOSDP software CP
- fragmented input, wrong-address silence, and COMSET-policy integration tests
- clean headless Qt GUI startup/shutdown smoke test
- verified Windows x64 MSVC/Qt 6.8.3 Release build and deployable ZIP

Runtime COMSET is intentionally conservative in V1. A request that repeats the
active address and baud rate is accepted. A request to change either value is
rejected with an explicit diagnostic; reconnect using the new settings instead.

Credential parsing, the application-owned Tag Card queue, and end-to-end RAW
card delivery are later phases. The Tag Card controls remain disabled until that
lifecycle is implemented.

See [Architecture and implementation plan](docs/architecture-and-plan.md).

## Dependencies

- CMake 3.21+
- C++20 compiler (Visual Studio 2022 is the primary Windows target)
- Qt 6.4+ modules: Core, Widgets, SerialPort
- LibOSDP 3.2.6, exact pinned release

The protocol-independent library and foundation tests can be built without Qt
or LibOSDP. The desktop executable is created only when both Qt and the exact
LibOSDP version are available.

## Configure and test

Foundation-only build:

```sh
cmake -S . -B build -DREADER_EMULATOR_BUILD_GUI=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

Full Phase 4 build after installing the pinned dependency using
[the LibOSDP 3.2.6 instructions](docs/libosdp-3.2.6-build.md):

```sh
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH=/path/to/libosdp-3.2.6 \
  -DREADER_EMULATOR_REQUIRE_QT=ON \
  -DREADER_EMULATOR_REQUIRE_LIBOSDP=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The test suite includes foundation tests, adapter tests, an in-memory LibOSDP
CP↔PD online integration test, and an offscreen Qt GUI smoke test.

## Windows Qt/MSVC build

The Windows x64 Release build is automated by PowerShell. It provisions the
pinned LibOSDP source, builds with MSVC/Ninja, runs all tests, invokes
`windeployqt`, validates the deployed executable, and creates a ZIP:

```powershell
pwsh -ExecutionPolicy Bypass -File .\scripts\build-windows.ps1
```

Current tool locations are Qt 6.8.3 at `C:\Qt\6.8.3\msvc2022_64`, CMake at
`C:\Qt\Tools\CMake_64`, and Ninja at `C:\Qt\Tools\Ninja`. The script discovers
the Visual Studio 2022 Build Tools and installed Windows SDK automatically.

Outputs:

```text
%LOCALAPPDATA%\CardReader\dist\windows-x64\osdp-reader-emulator.exe
%LOCALAPPDATA%\CardReader\dist\osdp-reader-emulator-windows-x64.zip
dist\osdp-reader-emulator-windows-x64.zip
```

Build products and ZIP files are ignored by Git. See
[Windows x64 Qt/MSVC build](docs/windows-msvc-build.md) for prerequisites,
switches, and execution instructions.

## Phase 4 connection verification

1. Start the application and press **Refresh** to enumerate COM ports.
2. Select the USB-RS485 adapter, controller serial settings, and PD address.
3. Press **Connect**. A successful serial/PD start shows **Connected — waiting
   for CP**.
4. Start or enable the controller's OSDP port. Correct discovery and polling
   changes the state to **Connected — CP online**.
5. Packet Monitor shows timestamped `RX OSDP CHANNEL BYTES` and
   `TX OSDP CHANNEL BYTES` entries.
6. Disconnecting or unplugging the adapter returns the controls to the
   disconnected state and logs the diagnostic.

No diagnostic “send raw bytes” button is provided because arbitrary serial
writes could be mistaken for valid OSDP traffic. LibOSDP exclusively owns the
protocol TX path.

## Intended OSDP/serial configuration

The standard plain-OSDP starting point is 9600 baud, 8 data bits, one stop bit,
no parity, and no flow control. Baud and framing remain editable because the
controller installation is authoritative. PD addresses are `0`–`126`; `127` is
reserved for broadcast.

Typical physical path:

```text
PC / Windows COM port
  -> USB-to-RS485 adapter
  -> RS485 A/B plus common reference as required by the equipment
  -> access-control controller configured as OSDP CP
```

Follow the controller and adapter manuals for polarity, reference/ground,
termination, biasing, and bus topology. Do not infer wire colors.

## V1 limitations

- Plain OSDP only; no Secure Channel
- One PD / one reader
- Credential controls are not active yet
- No physical Wiegand D0/D1 output
- No file transfer, firmware update, transparent mode, vendor commands, keypad,
  biometric simulation, fault-injection UI, or scripted scenarios

## Future work

The next implementation phases cover controller hardware bring-up, Binary/HEX
credential parsing, an owned card-event queue, POLL-driven RAW delivery, and
decoded logging. Deferred scope includes Secure Channel, Wiegand facility/card
encoding, multiple PDs, fault injection, file transfer, scripted tests,
keypad/biometric events, and hardware CI.
