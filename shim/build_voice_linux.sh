#!/usr/bin/env bash
# Forward login and RTC to the original EOS SDK; keep local anti-cheat behavior.
set -euo pipefail
cd "$(dirname "$0")"

CXX=${CXX:-x86_64-w64-mingw32-g++}
command -v "$CXX" >/dev/null || { echo "[!] $CXX not found" >&2; exit 1; }
mkdir -p bin/voice

python3 - <<'PY'
from tools.gen_stubs import read_def

names = read_def("data/eos-proxy.def")
implemented = {
    "EOS_AntiCheatClient_AddNotifyMessageToServer",
    "EOS_AntiCheatClient_BeginSession",
    "EOS_AntiCheatClient_EndSession",
    "EOS_AntiCheatClient_ReceiveMessageFromServer",
    "EOS_AntiCheatClient_RemoveNotifyMessageToServer",
    "EOS_Platform_GetAntiCheatClientInterface",
}
local = {name for name in names if name.startswith("EOS_AntiCheat")}
local.update(("EOS_Platform_GetAntiCheatClientInterface", "EOS_Platform_GetAntiCheatServerInterface"))
assert implemented <= set(names)
with open("bin/voice/voice_proxy.def", "w") as out:
    out.write("EXPORTS\n")
    for name in names:
        out.write(f"    {name}\n" if name in local else
                  f"    {name}=EOSSDK-Original.{name}\n")
with open("bin/voice/voice_proxy_stubs.inc", "w") as out:
    for name in names:
        if name in local and name not in implemented:
            out.write(f"EOS_STUB({name})\n")
PY

"$CXX" -shared -O2 -Wall -Wextra -Wshadow \
    -Isrc -I../shared/include -Ibin/voice -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 \
    -o bin/voice/EOSSDK-Win64-Shipping.dll \
    src/core/boot.cpp src/core/diag.cpp src/abi/voice_proxy.cpp \
    src/abi/anticheat.cpp src/abi/anticheat_policy.cpp src/abi/eos_result.cpp \
    src/core/tick_rate.cpp src/core/fault_site.cpp bin/voice/voice_proxy.def \
    -static -static-libgcc -static-libstdc++ -s \
    -Wl,--no-insert-timestamp

echo "[ok] bin/voice/EOSSDK-Win64-Shipping.dll"
