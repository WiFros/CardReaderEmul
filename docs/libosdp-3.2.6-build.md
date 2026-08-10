# Building the pinned LibOSDP dependency

The project targets the released LibOSDP `v3.2.6` tag. The previously planned
`v4.0.0` tag does not exist in the official repository and must not be used as
a dependency reference.

The adapter relies on the v3.2.6 default event-copy mode. Keep
`OPT_OSDP_APP_OWNED_QUEUE_DATA=OFF`; app-owned event mode has a different
lifetime contract and is not supported by this adapter version.

## Windows / Visual Studio 2022

```powershell
git clone --depth 1 --branch v3.2.6 --recurse-submodules `
  https://github.com/osdp-dev/libosdp.git C:/deps/libosdp-src

cmake -S C:/deps/libosdp-src -B C:/deps/libosdp-build `
  -DCMAKE_INSTALL_PREFIX=C:/deps/libosdp-3.2.6 `
  -DOPT_BUILD_SHARED=OFF `
  -DOPT_BUILD_STATIC=ON `
  -DOPT_OSDP_LIB_ONLY=ON `
  -DOPT_OSDP_APP_OWNED_QUEUE_DATA=OFF

cmake --build C:/deps/libosdp-build --config Release --target install
```

Configure the emulator with both Qt and LibOSDP prefixes:

```powershell
cmake -S . -B build `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64;C:/deps/libosdp-3.2.6" `
  -DREADER_EMULATOR_REQUIRE_QT=ON `
  -DREADER_EMULATOR_REQUIRE_LIBOSDP=ON

cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Linux or WSL software-only verification

Use the same LibOSDP options and install it to a user-writable prefix, then
configure the emulator with that prefix:

```sh
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH=/path/to/libosdp-3.2.6 \
  -DREADER_EMULATOR_BUILD_GUI=OFF \
  -DREADER_EMULATOR_REQUIRE_LIBOSDP=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

When LibOSDP is absent and `READER_EMULATOR_REQUIRE_LIBOSDP` is left `OFF`,
CMake still builds the protocol-independent foundation tests but skips the PD
adapter and its tests.
