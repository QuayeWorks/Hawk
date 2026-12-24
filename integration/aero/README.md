# AERO · QW Hawk v1.0 adapter

[QuayeWorks/Aero](https://github.com/QuayeWorks/Aero) · [Board overview](../../README.md) · [H7 application](../../firmware/h7/README.md) · [Wire protocol](../../firmware/h7/PROTOCOL.md)

This directory contains a read-only TypeScript decoder, tests and sample data for an AERO source integration. The Windows application is maintained separately. Compatibility with an installed AERO build remains unverified.

## Choose one serial mode

| Mode | Connection | Data available |
| --- | --- | --- |
| QWH1 bench status | Hybridlink serial through P1 3–4 and 5–6 at 115200 8N1 | Paired sensors, disagreements, source indices, card state, power, pulse widths, port diagnostics, GNSS and advisory fence |
| MSP v1 reads | USART1, USART2 or UART8 at 115200 8N1 | Identity and a subset of common telemetry. UART8 requires 5V_NAV. See the command table in the wire protocol. |

Keep one serial owner per port. Do not interleave text polling and binary MSP. For MSP use the variant `QWHK`, board `QWH1`, revision 4 and target `QUAYEWORKS_HAWK_H7`. Preserve existing handlers for other boards. A board name alone cannot establish firmware capabilities.

## Integrate the status reader

1. Add [hawk.ts](hawk.ts) to the app’s existing serial or device module. Keep port ownership in the native transport. Use a separate `HawkReader` per connection.
2. For an explicitly selected Hawk bench connection, send `statusRequest` after opening. Wait for a complete valid schema 1 reply. Use one outstanding request and poll at about 2 Hz. Cancel pending work and close cleanly on timeout. Never auto-send console actions.
3. Feed raw response bytes and a monotonic timestamp into `push`. Read `current` from a timer even when no data arrives. It returns `null` after 1.2 seconds without a new sample. Call `reset` on disconnect, reboot or device change. Do not retain the last valid values as live readings.
4. Show both sensor channels alongside the selected source. Mark stale, conflicting or unavailable readings explicitly. Distinguish relative yaw from magnetic heading, card insertion from mounting, and rail requests from measured power. A disabled fence or missing position has no pass/fail result.
5. Keep this profile read-only in the UI and the native command dispatcher. Disable arming, configuration writes, passthrough, rail actions, firmware flashing and actuator controls for QWH1. An unknown schema or missing answer must never fall back to a write-capable profile.

```ts
import { HawkReader, statusRequest } from "./hawk";

const reader = new HawkReader();
// Send statusRequest through the existing serial transport.
function onBytes(chunk: Uint8Array) {
  reader.push(chunk, performance.now());
}
function displaySample() {
  return reader.current(performance.now());
}
function onDisconnect() {
  reader.reset();
}
```

## Test the boundary

Run from the board repository root with a C compiler, Make, Python 3 and Node.js 24. The C test serializes synthetic readings with the production H7 serializer. The TypeScript test compares that output to the [test fixture](sample.json) and tries every split point, malformed frames, unavailable sensors, stale messages, reconnects and counter rollover.

```sh
make -C firmware/h7 test
node integration/aero/test.mjs firmware/h7/build/status.json
```

For the standalone test, run `node integration/aero/test.mjs`. For a strict type check with TypeScript 5.8 or newer available, run `tsc --strict --target ES2022 --module ESNext --noEmit integration/aero/hawk.ts`. Sample readings are fictional. They belong only in tests and explicitly labeled demonstrations.
