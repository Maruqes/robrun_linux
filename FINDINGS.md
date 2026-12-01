# FINDINGS

EAC facts about ROB RUN and this shim. Skim it; don't read it.

- Reviewed 2026-12-01. Covers the published shim only.
- Labels: **[open]** = unproven, **[reported]** = community claim.

## TL;DR

- This shim is an **EOS emulator**, not an AC bypass.
- It boots, logs in, and reaches matches on hosts that **don't** enforce EAC.
- Enforcing hosts send a **24-byte challenge** → you must answer with a
  **TPM-backed attestation** this shim cannot make.
- Kick after **~60–73 s** with `403` → game shows `E-0503`.
- **Whether you're kicked is mostly the server, not your distro.**
- Some accounts look **flagged** (challenged more); switching server — or the
  Steam account, even on the same server — clears it. Likely an
  **account-level flag** [reported 2026-12-01].

## EAC, in one picture

```
start_protected_game.exe  → picks module by platform
   linux64 → 0 bytes → null client (no AC)
   win64   → 32 MB encrypted → real client
        │
EasyAntiCheat_EOS.exe (service, talks TPM) + .sys (kernel minifilter)
        │  attestation from the machine's TPM
        ▼
Epic backend  ◄── server asks it about each client
        ▲
EOSSDK  ── this shim replaces this layer only
```

## The pieces

| Layer | What it is |
|---|---|
| Bootstrapper | `start_protected_game.exe`; Linux module is **0 bytes** |
| Service | `EasyAntiCheat_EOS.exe` — uses `tbs.dll` (TPM) + `ncrypt.dll` |
| Driver | `EasyAntiCheat_EOS.sys` — FLTMGR minifilter (integrity) |
| Root of trust | real TPM with vendor EK (Intel PTT works; vTPM rejected) |
| Backend | Epic; client session is created there, not locally |

## The challenge

- Server sends **24 bytes every ~3 s** to `ReceiveMessageFromServer`.
- Client must reply via `AddNotifyMessageToServer` with an attestation.
- Attestation = TPM + EAC driver's view of the process. No user-mode fake works.
- Server gives up after **~59–73 s** → `403` → `E-0503`.

Why the obvious tricks fail:

- `echo` → echoing bytes is not an attestation.
- `off` → challenges arrive, nothing sent → kicked.
- forged reply → no Epic session behind it → kicked.
- `null` → refuses session; **sometimes** not enrolled, **not** a pass.

## Modes

| Mode | Sends | Use |
|---|---|---|
| `off` | nothing | capture challenges (shipped) |
| `null` | nothing | refuse session (compiled default) |
| `echo` | echo | show echo ≠ answer |
| `probe:<hex>` | fixed | experiments |
| `noiface` | — | dead end, crashes the build |

Stale `eosshim-ac.txt` survives rebuilds — **delete it** to restore `null`.

## Limitations

- **[hard]** Cannot pass an enforcing host. No client-side fix exists.
- Linux has **no** AC module (`linux64` = 0 bytes).
- vTPM rejected (service exit `87`); VM refused (exit `206`).
- `noiface` crashes (UnityPlayer asserts on a NULL interface).
- `0x80000100` fault on exit is **Wine noise, harmless**. Don't chase it.

## Why some accounts get detected and others don't

**What we see [reported 2026-12-01]**

- Some accounts get **flagged** and get **challenged more often** than others.
- **Changing server** sometimes stops the kick.
- If an account is **really flagged**, **changing the Steam account fixes it
  even on the same server.**

Changing the *account* clears the kick while the *machine and server stay the
same* → the flag is tied to the **account/identity**, not your PC. That is
evidence of an account-level flagging system. **[reported 2026-12-01]**

**Settled**

- Enforcement also follows the **host/pool**: some servers never challenge.
- Punishment bans are **server-side and can be HWID-wide** (new account, same
  PC can still be re-banned) — this is a *ban*, different from the live flag.
- **Behaviour** (aim/movement/reports) is a second detector.

**Hypotheses, best first**

1. **Account trust flag** — a server/backend per-account flag decides whether
   the client is challenged; cleared by a different account. <- fits the
   2026-12-01 report.
2. **Per-identity enrolment** — the server keys AC by identity, not connection.
3. Different matchmaking buckets / pool hosts behind one server name.
4. Trial/first-offence windows per account.

**Settle it:** from a flagged account and a clean account, join the **same**
server and compare `proxy: anticheat:` lines + the server host/`Uid` from
`Player.log`. Flagged shows more `recv` challenges; clean shows `no-challenges`.

## Evidence

**Live 2026-12-01 (this repo, Proton 10.0, appid 4262460)**

```
shim attached → policy=off → EOS_Connect_Login result=0
[EOS] Successfully authorized → AntiCheat connected (BuildId = 0)
→ BattleLoadScreen → Game.Quit (clean)
no challenge before quit = non-enforcing host
!!! 0x80000100 … (known Wine exit stub)
```

**Clean native Windows baseline (2026-11-30)**

```
[EOS] Successfully authorized → AntiCheat connected (BuildId = 14308)
NetworkStep - Changed on "InBattle"   → minutes, no 403
```

That's what a *real* client looks like to the server.

## Contribute

1. Run on the host you care about.
2. Capture `eos-shim.log` + the `proxy: anticheat:` summary + server host from
   `Player.log`.
3. Say which claim this confirms/contradicts, with the date.
4. Keep 681 exports; keep tests + build green.

Label every claim: **reported** / **source-read** / **live-verified**.

## Open questions

1. Is the live flag per-account? The 2026-12-01 report says yes (account switch
   clears it) — needs a flagged+clean log pair on one server to confirm.
2. Does `null` ever avoid enrolment? Seen both ways.
3. `PollStatus` violation type `2` — which enum in 1.19.2? **[open]**
4. Newer SDK names — a game patch may move the 681-name surface; re-check.
5. Do live servers honour the client's `Cheat*` messages? **[open]**

*Evidence, not authorization. See the disclaimer in `README.md`.*
