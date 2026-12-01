/*
 * bg_anticheat.h - the anti-cheat session state and the badge verdict.
 *
 * The shim is the only component that sees the client half of EOS anti-cheat:
 * the game begins a session, the server challenges it, and the shim answers.
 * The counters are kept in one seqlock-protected block and a small window in
 * the corner of the screen reports what they mean.
 *
 * A challenge is not a heartbeat. The enforcing host sends a 24-byte challenge
 * every few seconds and waits for the EAC attestation through the game's send
 * callback. This shim cannot produce one, so the first challenge starts the
 * host's countdown to a disconnect. Green therefore means the server never
 * challenged the session at all, which is the state that survives.
 *
 * Platform-free: the host suite checks the verdict function and the layout.
 */
#ifndef BG_ANTICHEAT_H
#define BG_ANTICHEAT_H

#include <stdint.h>

#define BG_AC_MAGIC 0x42474143u /* "BGAC" */
#define BG_AC_VERSION 1u
#define BG_AC_SECTION "Local\\RobRun.AntiCheat.v1"

/* How long a begun session may run before a server that never challenged is
 * called safe. An enforcing host's first challenge lands about 3 s after
 * begin, so this only waits out a session that has nothing to answer. */
#define BG_AC_QUIET_MS 15000u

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

/* What the badge shows. */
typedef enum {
    BG_AC_INDICATOR_NONE = 0,    /* no session yet */
    BG_AC_INDICATOR_UNPROTECTED, /* BeginSession was refused: no protection at all */
    BG_AC_INDICATOR_WAITING,     /* session begun, the server has not challenged yet */
    BG_AC_INDICATOR_UNDETECTED,  /* the server never challenged this session */
    BG_AC_INDICATOR_DETECTED     /* a challenge arrived that the shim cannot answer */
} bg_ac_indicator;

/* The whole decision, so the badge and the host suite share one definition.
 * `now_ms` is GetTickCount64, the same clock in every process of the session.
 */
static inline bg_ac_indicator bg_ac_indicate(uint64_t now_ms, const bg_ac_state* state) {
    if (!state) return BG_AC_INDICATOR_NONE;

    /* The policy refused BeginSession, so no challenge can ever arrive. That is
     * a configuration state, not a kick. */
    if (!state->session)
        return state->refused ? BG_AC_INDICATOR_UNPROTECTED : BG_AC_INDICATOR_NONE;

    /* A challenge the shim cannot answer is the host's kick countdown. */
    if (state->challenges != 0) return BG_AC_INDICATOR_DETECTED;

    /* No challenge yet: waiting, then green once a quiet session has shown the
     * server is not enforcing. A begin time ahead of now is a sampling gap. */
    if (now_ms < state->began_ms) return BG_AC_INDICATOR_WAITING;
    if (now_ms - state->began_ms <= BG_AC_QUIET_MS) return BG_AC_INDICATOR_WAITING;
    return BG_AC_INDICATOR_UNDETECTED;
}

#endif
