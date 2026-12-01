# robrun_linux

Drop-in **EOS SDK replacement** for ROB RUN on Linux/Proton. The game loads
`EOSSDK-Win64-Shipping.dll`; this builds that file and answers EOS calls
locally.

> **Not an anti-cheat bypass.** It boots the game and reaches matches on hosts
> that don't enforce EAC. On an enforcing host you get kicked `403`/`E-0503`
> after ~1 min. Details: [FINDINGS.md](FINDINGS.md).

## Quick start

```sh
./install       # build, test, find Steam, install; top-right NO CHALLENGE/DETECTED badge
./build.sh      # MinGW cross-build only -> shim/bin/EOSSDK-Win64-Shipping.dll
./tests/run.sh  # host suite: expect 7/7 green
./reset-prefs   # move player_prefs aside so the next launch starts clean
```

Install details: [INSTALL.md](INSTALL.md). The installer backs up the game's
original DLL, copies the built one into `ROB RUN_Data/Plugins/x86_64/`, and
checks the badge is compiled in. Launch from Steam.

## Status

| | |
|---|---|
| Exports | 685 = 647 generated stubs + 38 real bodies |
| Tests | 7/7 green |
| Build | clean, `-Werror` |
| Live run | 2026-12-01, Proton 10.0: attaches, logs in, reaches battle, clean exit |

## What it is

- `shim/src/core/` — log, stub, fault line, worker lifecycle.
- `shim/src/abi/` — EOS surface, ABI, result codes, anti-cheat, badge.
- `shim/src/exports.*` — generated (685 names). **Never edit by hand.**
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

Badge: grey `NO SESSION`, amber `WAITING`/`UNPROTECTED`/`NO CHALLENGE`, red
`DETECTED` (= kick countdown). Silence is not proof of safety: a host can 403
without ever challenging. Needs borderless/windowed.

## Logs

`eos-shim.log` next to the DLL. `EOSSHIM_LOG=0` disables it.

## Stuck on a bad local profile

The community fix for a launch that hangs or bounces back is to delete the
game's `player_prefs`; on Linux it lives inside the Proton prefix:

```
<library>/compatdata/<appid>/pfx/drive_c/users/<user>/AppData/LocalLow/Kefir/ROB RUN/
```

`./reset-prefs` finds that folder, refuses to run while the game is up, and
renames `player_prefs` to `player_prefs.old` (an earlier backup is kept as
`player_prefs.old.<timestamp>`). `--print` shows the paths, `--undo` puts the
backup back, `--launch` starts the game through Steam afterwards. `settings/`
is left alone — it holds resolution and account options.

## Contribute

Best contribution: a **real run's log** from an enforcing host. Capture
`eos-shim.log` + the `proxy: anticheat:` summary + server host from
`Player.log`. See §6–8 in [FINDINGS.md](FINDINGS.md).

## Disclaimer

Educational/research only. No support. Use at your own risk — bans are your
problem. Not affiliated with the game, Steam, Valve or Epic. See
[LICENSE](LICENSE).
