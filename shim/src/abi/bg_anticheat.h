/*
 * bg_anticheat.h - the anti-cheat session state published for readers.
 *
 * The shim is the only component that sees the client half of EOS anti-cheat:
 * the game begins a session, the server challenges it, and the shim answers.
 * The counters are kept in one seqlock-protected block in a named section any
 * local reader can map.
 *
 * A challenge is not a heartbeat. The enforcing host sends a 24-byte challenge
 * every few seconds and waits for the EAC attestation through the game's send
 * callback. This shim cannot produce one, so the first challenge starts the
 * host's countdown to a disconnect. Silence is not proof of safety: a host can
 * disconnect a silent session with 403 without ever sending a challenge
 * (observed 2026-11-28 and 2026-12-01). The state records what happened, not a
 * verdict.
 *
 * Platform-free: the host suite checks the layout.
 */
#ifndef BG_ANTICHEAT_H
#define BG_ANTICHEAT_H

#include <stdint.h>

#define BG_AC_MAGIC 0x42474143u /* "BGAC" */
#define BG_AC_VERSION 1u
#define BG_AC_SECTION "Local\\RobRun.AntiCheat.v1"

#if defined(_MSC_VER)
#  include <intrin.h>
#  define BG_AC_BARRIER() _ReadWriteBarrier()
#else
#  define BG_AC_BARRIER() __asm__ __volatile__("" ::: "memory")
#endif

typedef struct {
    uint32_t magic;   /* BG_AC_MAGIC */
    uint32_t version; /* BG_AC_VERSION */
    uint32_t size;    /* sizeof(bg_ac_state) */
    uint32_t pid;     /* shim process id */
} bg_ac_header;

typedef struct {
    volatile uint32_t seq;      /* seqlock: odd while the shim writes */
    uint32_t session;           /* 1 while BeginSession..EndSession */
    uint32_t refused;           /* 1 when BeginSession answered ClientProtectionNotAvailable */
    uint32_t mode;              /* EOSSHIM_AC mode: 0 off, 1 null, 2 noiface, 3 echo, 4 probe */
    uint64_t began_ms;          /* GetTickCount64 at BeginSession */
    uint64_t last_challenge_ms; /* GetTickCount64 of the latest server message */
    uint64_t challenges;        /* ReceiveMessageFromServer calls this session */
    uint64_t replies;           /* challenges the shim actually answered */
    uint64_t gap_max_ms;        /* largest observed interval between challenges */
} bg_ac_state;

/* One mapped section. The header is written once when the shim creates it; the
 * counters below it are rewritten under the seqlock. */
typedef struct {
    bg_ac_header header;
    bg_ac_state state;
} bg_ac_block;

#endif
