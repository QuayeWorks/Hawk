#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Itests/mock -ICore/Inc \
  tests/protocol_test.c Core/Src/protocol.c Core/Src/link.c -lm -o build/protocol-test
./build/protocol-test >build/status.json
python3 - <<'PY'
import json
with open("build/status.json", encoding="ascii") as f:
    d = json.load(f)
assert d["armed"] is False and d["schema"] == 1 and d["board"] == "QWH1"
assert len(d["imu"]) == len(d["baro"]) == len(d["gps"]) == 2
assert all(r[0:2] == [106, 1] for r in d["imu"])
assert all(r[0:2] == [80, 1] for r in d["baro"])
assert d["mag"][0] == 128 and d["power"][4] == 12.5
assert all(len(g) == 12 and g[3] == 1 for g in d["gps"])
assert d["gps"][0][7] == -340000000 and d["gps"][0][11] == 1
assert d["att"] == [-1.2, 5.3, 90] and d["motor_us"] == [0]*8
print("MSP v1, UART routing, JSON, legacy and bench command checks passed")
PY
