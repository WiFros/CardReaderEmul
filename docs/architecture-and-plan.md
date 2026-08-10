# OSDP Reader Emulator — V1 architecture and implementation plan

## 1. Repository and toolchain assessment

The repository was initialized as a local Git project for later GitHub upload.
The current WSL verification toolchain is CMake 3.28.3, GCC 13.3, Qt 6.4.2, and
C++20. The build keeps the protocol-independent foundation available without Qt.
The desktop target requires Qt 6.4 or newer with Core, Widgets, and SerialPort,
plus the exact pinned LibOSDP dependency.

## 2. Protocol findings that shape the design

- OSDP is CP-driven. A PD submits an application event and returns it in a later
  `POLL` response; it must not send the card packet immediately when the user
  presses **Tag Card**.
- The fixed packet header is SOM (`0x53`), address, 16-bit little-endian packet
  length, and control. Control carries the two-bit sequence, CRC/checksum choice,
  and optional security-block flag.
- `osdp_RAW` / LibOSDP `REPLY_RAW` is reply code `0x50`. Its data block is reader
  number, format, 16-bit little-endian valid bit count, then exactly
  `ceil(bitCount / 8)` credential bytes.
- `osdp_FMT` is deprecated and deliberately excluded from V1.
- LibOSDP requires non-blocking channel callbacks and a `refresh()` call at least
  every 50 ms. All calls using one LibOSDP context must be serialized.
- Plain OSDP still has to accept checksum mode. CRC capability and negotiation
  remain LibOSDP responsibilities.

Primary references:

- [SIA OSDP overview](https://www.securityindustry.org/industry-standards/open-supervised-device-protocol/)
- [LibOSDP repository](https://github.com/osdp-dev/libosdp)
- [LibOSDP packet structure](https://doc.osdp.dev/protocol/packet-structure)
- [LibOSDP command/reply support](https://doc.osdp.dev/protocol/commands-and-replies)
- [LibOSDP PD API](https://doc.osdp.dev/api/peripheral-device)
- [LibOSDP card event API](https://doc.osdp.dev/api/event-structure)

## 3. Library decision

V1 uses **LibOSDP v3.2.6 in PD mode**. Verification against the official tag
list found no released `v4.0.0` tag, so the build requires the exact v3.2.6
package. Upgrades remain explicit rather than tracking `master`.

| Criterion | LibOSDP PD | Minimal custom codec |
|---|---|---|
| Sequence, CRC/checksum, re-sync | Implemented and upstream-tested | Must be designed and verified locally |
| POLL/ACK/ID/CAP/COMSET behavior | Implemented | Significant compatibility work |
| RAW card event | Native `OSDP_EVENT_CARDREAD` | Straightforward only after the rest of the protocol is correct |
| Windows/Qt integration | Small non-blocking channel adapter | Full protocol and transport integration |
| Packet observability | Channel tap plus LibOSDP trace | Complete control, but much larger correctness risk |
| V1 risk | Lower | Higher |

The application does not expose LibOSDP structures to UI or credential parsing.
This keeps a future codec replacement possible without maintaining a second,
partially conforming OSDP implementation.

## 4. Runtime architecture

```mermaid
flowchart TD
    UI[Qt UI thread] -->|queued connect/disconnect| Worker[ProtocolWorker thread]
    Worker --> PD[LibOsdpPeripheral]
    PD -->|non-blocking channel| Serial[QtSerialPortTransport]
    Serial -->|USB RS-485| CP[Access controller / CP]
    PD -->|RX/TX traffic signals| Monitor[GUI Packet Monitor]
    Future[Future ReaderEmulator card queue] -.-> Worker
```

The protocol worker creates and destroys its `QSerialPort`, LibOSDP context, and
10 ms precise refresh timer on the worker thread. Only that thread calls the
context. The UI sends queued commands and receives queued status/traffic signals.
The 10 ms target leaves margin below LibOSDP's 50 ms refresh requirement.

Connection state is deliberately split into serial/PD started and controller
online. The GUI reports **waiting for CP** after the COM port opens, and reports
**CP online** only after the PD has actually transmitted a valid response and
LibOSDP marks the session online. Traffic addressed to a different PD cannot
produce a false online indication.

## 5. Main interfaces and ownership

- `Credential`: raw bytes, exact valid bit count, and explicit canonical bit
  order. It never assumes byte alignment.
- `ISerialTransport`: open, close, all-or-nothing application write, receive
  callback, and error callback. It contains no OSDP parsing.
- `QtSerialPortTransport`: Phase 2 COM implementation with configurable framing,
  non-blocking RX, and a complete-packet TX queue.
- `IOsdpPeripheral`: protocol-facing lifecycle, controller-online state, and
  credential-event submission.
- `LibOsdpPeripheral`: adapter owning `osdp_t`, stable channel callbacks, bounded
  RX FIFO, identity/capabilities, command policy, and raw traffic taps.
- `ProtocolWorker`: Phase 4 thread boundary owning transport, adapter, and refresh
  timer and exposing Qt signals to the UI.
- `ReaderEmulator`: planned orchestration and application-owned pending-event
  queue for Phases 7–8.
- `PacketLogger`: structured formatter used by the GUI monitor; console, file,
  and PCAP presentation sinks remain planned.

LibOSDP v3.2.6 copies submitted events in its default build mode. The adapter
requires `OPT_OSDP_APP_OWNED_QUEUE_DATA=OFF` and may therefore submit a temporary
event safely. App-owned queue-data mode has a different lifetime contract and is
unsupported; any future LibOSDP upgrade must revisit this code.

## 6. COMSET policy

Changing the active address or baud rate also requires reconfiguring the serial
transport and controller. Phase 4 therefore accepts only a no-op COMSET whose
address and baud already match the connection. A changed COMSET is rejected,
reported to the GUI, and requires an explicit disconnect/reconnect. The in-memory
CP↔PD suite locks both outcomes.

## 7. Credential bit convention

The application canonical form is binary text in user reading order, packed
most-significant bit first into each byte. For a non-byte-aligned value, unused
low-order bits of the final byte are zero. The valid bit count is always carried
separately. LibOSDP copies those bytes to `REPLY_RAW` unchanged.

This convention will be locked with software vectors and compared with a known
reader capture before declaring hardware compatibility. The controller's
interpretation of Wiegand format value `1` versus unspecified raw value `0` will
also be configurable because real CP products can differ in strictness.

## 8. Directory plan

```text
src/
  app/                 application entry point
  ui/                  Qt widgets only
  serial/              transport interface and QtSerialPort implementation
  osdp/                LibOSDP PD adapter and future monitor decoder
  credential/          value type and future Binary/HEX parser
  emulator/            protocol worker and future event orchestration
  logging/             packet log model and future sinks
tests/                  foundation, adapter, CP↔PD integration, GUI smoke
docs/                   architecture, dependency build, future wiring/usage
```

## 9. Phased implementation plan

1. **Foundation (implemented):** CMake/C++20 project, Qt Widgets shell,
   protocol-independent boundaries, structured packet logger, CTest smoke test,
   and this design record.
2. **Serial transport (implemented):** enumerate COM ports, implement
   configurable QtSerialPort open/close/RX/TX/error paths, provide a complete-
   packet application TX queue, and display raw received bytes in the GUI.
3. **LibOSDP adapter (implemented):** integrate pinned LibOSDP v3.2.6, adapt
   non-blocking callbacks through a bounded RX FIFO, apply address/baud/identity/
   capabilities, disable Secure Channel advertisement, expose traffic taps, and
   submit copied card events for later POLL delivery.
4. **Basic PD online (implemented):** move serial and the 10 ms refresh timer to
   the protocol worker; distinguish serial-connected from CP-online; verify
   ID/CAP, repeated polling, fragmented CP writes, wrong-address silence, and the
   explicit COMSET policy with a software CP.
5. **Controller bring-up:** use a real controller with no queued card, confirm it
   reports the PD online, and capture the entire discovery exchange.
6. **Credential parser:** add Binary and HEX input, inferred or overridden bit
   length, MSB-first packing, padding validation, size limits, and unit tests.
7. **Card event queue:** make Tag Card queue an owned event; display pending and
   completion state; never transmit on the button action itself.
8. **RAW delivery:** convert one queued credential to a LibOSDP card-read event,
   verify the next POLL returns RAW and later POLLs return ACK, then validate on
   the controller.
9. **Monitor and logging:** decoded RX/TX rows, raw hex, address, sequence,
   command/reply, length, integrity result, session log files, and optional
   LibOSDP PCAP capture.
10. **Test hardening:** GoogleTest unit suite, noisy transport and reconnect
    cases, Windows deployment test, and a documented hardware acceptance process.

## 10. Phase 4 software verification

The automated in-memory link uses a real LibOSDP CP context against the emulator
PD adapter. CP writes are deliberately split into three-byte fragments. Tests
assert:

1. Matching addresses reach online state on both CP and PD.
2. CP discovery obtains the configured identity, RAW-card/one-reader capability,
   and no Secure Channel capability.
3. Continued polling produces repeated PD responses and every response reaches
   the traffic observer.
4. A mismatched address leaves both sides offline and the PD completely silent.
5. Same-address/same-baud COMSET completes successfully and remains online.
6. A changed COMSET produces an explicit rejection diagnostic and terminal CP
   notification.
7. The Qt application creates and cleanly shuts down its worker thread in an
   offscreen GUI smoke test.

Remaining software work includes card packing/event delivery, multiple queued
cards, leading noise, decoded traces, and reconnect stress. Hardware acceptance
is a separate gate: common reference, A/B polarity, termination/biasing, PD
address, baud, controller plain-OSDP setting, online state, then a known 26-bit
card value verified in the controller application.
