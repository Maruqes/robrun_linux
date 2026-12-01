# shim

`EOSSDK-Win64-Shipping.dll` - the DLL that replaces the game's EOS SDK on disk.
It publishes the full EOS export surface the game imports.

## Build (Linux, MinGW-w64)

```sh
sudo dnf install -y mingw64-gcc-c++      # Fedora
sudo apt install g++-mingw-w64-x86-64    # Debian/Ubuntu
sudo pacman -S mingw-w64-gcc             # Arch

./build_linux.sh
```

Or `./build.sh` from the repository root. Output is
`bin/EOSSDK-Win64-Shipping.dll` plus `bin/loadtest.exe`.

## Build (Windows)

MSVC, from a Developer Command Prompt with `cl.exe` in PATH:

```bat
build.bat
```

MinGW-w64 (`w64devkit` works without an installer):

```bat
build_mingw.bat
```

## Verify

Host suite for the platform-free translation units, from the repository root:

```sh
tests/run.sh
```

Export surface, on Windows:

```bat
bin\loadtest.exe bin\EOSSDK-Win64-Shipping.dll src\exports.def
:: expect: checked=685 missing=0
```

## Regenerate stubs

Only when `data/eos-proxy.def` changes:

```sh
python3 tools/gen_stubs.py
```

The generator reads `data/eos-proxy.def` (685 names from the genuine SDK
1.20.0.3) and writes a local `src/exports.def`.

## Log and switches

The DLL appends to `eos-shim.log` next to itself. `EOSSHIM_LOG=0` disables it.
`EOSSHIM_AC` selects the anti-cheat client policy: `null`, `off`, `noiface`,
`echo`, or `probe:<hex>`. `EOSSHIM_AC` can also come from an `eosshim-ac.txt`
file next to the DLL, which is the only way to set it on a Steam/Proton launch;
the build copies `data/eosshim-ac.txt` (`off`) to `bin/`, and a missing file
leaves the code default, `null`.

## Anti-cheat badge

The shim draws a small always-on-top badge in the top-right corner of the work
area on its own thread: amber `WAITING` for the first 15 s, amber `NO CHALLENGE`
after that while the server stays silent, red `DETECTED` at the first challenge,
amber `UNPROTECTED` when the policy refuses `BeginSession`, grey `NO SESSION`
before a session. Silence is not proof of safety — a host can 403 without ever
challenging — so the badge never claims the client is undetected. A challenge is
a request for the EAC attestation; this shim cannot produce one, so red is the
host's kick countdown, not a warning
that can be cleared. A topmost window cannot cover exclusive fullscreen, so the
game must run borderless or windowed.
