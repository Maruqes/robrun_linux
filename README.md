# robrun_linux

Drop-in **EOS SDK replacement** for ROB RUN on Linux/Proton. The game loads
`EOSSDK-Win64-Shipping.dll`; this builds that file and answers EOS calls
locally.

> **Not an anti-cheat bypass.** It boots the game and reaches matches on hosts
> that don't enforce EAC. On an enforcing host you get kicked `403`/`E-0503`
> after ~1 min. Details: [FINDINGS.md](FINDINGS.md).

## Quick start

```sh
./build.sh      # MinGW cross-build -> shim/bin/EOSSDK-Win64-Shipping.dll
./tests/run.sh  # host suite: expect 7/7 green
```

Install: see [INSTALL.md](INSTALL.md). Back up the game's original DLL, copy the
built one into `ROB RUN_Data/Plugins/x86_64/`, launch from Steam.

## Status

| | |
|---|---|
| Exports | 681 = 648 generated stubs + 33 real bodies |
| Tests | 7/7 green |
| Build | clean, `-Werror` |
| Live run | 2026-12-01, Proton 10.0: attaches, logs in, reaches battle, clean exit |

## What it is

- `shim/src/core/` — log, stub, fault line, worker lifecycle.
- `shim/src/abi/` — EOS surface, ABI, result codes, anti-cheat, badge.
- `shim/src/exports.*` — generated (681 names). **Never edit by hand.**
- `shim/tools/gen_stubs.py` — regenerates from `shim/data/eos-proxy.def`.

## Anti-cheat modes

`EOSSHIM_AC` or `eosshim-ac.txt` next to the DLL:

| Mode | Sends | Use |
|---|---|---|
| `off` | nothing | capture host challenges (shipped) |
| `null` | nothing | refuse session (compiled default) |
| `echo` | echo | prove echo ≠ answer |
| `probe:<hex>` | fixed bytes | experiments |
| `noiface` | — | dead end, crashes |

Badge: grey `NO SESSION`, amber `WAITING`/`UNPROTECTED`, green `UNDETECTED`,
red `DETECTED` (= kick countdown). Needs borderless/windowed.

## Logs

`eos-shim.log` next to the DLL. `EOSSHIM_LOG=0` disables it.

## Contribute

Best contribution: a **real run's log** from an enforcing host. Capture
`eos-shim.log` + the `proxy: anticheat:` summary + server host from
`Player.log`. See §6–8 in [FINDINGS.md](FINDINGS.md).

## Disclaimer

Educational/research only. No support. Use at your own risk — bans are your
problem. Not affiliated with the game, Steam, Valve or Epic. See
[LICENSE](LICENSE).
