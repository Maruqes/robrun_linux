// The anti-cheat verdict: can this client survive the host?
//
// The enforcing host sends a 24-byte challenge every ~3 s and waits for an EAC
// attestation the shim cannot produce, then disconnects after ~73 s. The badge
// shows this function's answer, so a challenge must turn it red at once.
// Silence must never turn it green: an enforcing host can also disconnect with
// 403 without sending a single challenge (2026-11-28 and 2026-12-01), so the
// quiet state is a warning, not a safety claim.
#include "abi/bg_anticheat.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::printf("  FAIL: %s\n", what);
    ++failures;
}

bg_ac_state session_at(std::uint64_t began_ms) {
    bg_ac_state state{};
    state.session = 1;
    state.mode = 0;  // off
    state.began_ms = began_ms;
    return state;
}

bg_ac_state challenged_at(std::uint64_t last_challenge_ms) {
    bg_ac_state state = session_at(1000);
    state.challenges = 4;
    state.last_challenge_ms = last_challenge_ms;
    return state;
}

bg_ac_indicator judge(std::uint64_t now_ms, const bg_ac_state& state) {
    return bg_ac_indicate(now_ms, &state);
}

}  // namespace

int main() {
    // Layout: the shim and any external reader are separate builds, so the section body
    // must stay byte-identical.
    static_assert(offsetof(bg_ac_state, seq) == 0, "the seqlock is the first word");
    static_assert(offsetof(bg_ac_state, session) == 4, "session follows the seqlock");
    static_assert(offsetof(bg_ac_state, refused) == 8, "the refusal flag follows session");
    static_assert(offsetof(bg_ac_state, mode) == 12, "mode follows the refusal flag");
    static_assert(offsetof(bg_ac_state, began_ms) == 16, "the begin time is 8-byte aligned");
    static_assert(offsetof(bg_ac_state, last_challenge_ms) == 24, "the challenge time follows");
    static_assert(offsetof(bg_ac_state, challenges) == 32, "the counts follow");
    static_assert(offsetof(bg_ac_state, replies) == 40, "replies follows");
    static_assert(offsetof(bg_ac_state, gap_max_ms) == 48, "the measured gap is last");
    static_assert(sizeof(bg_ac_state) == 56, "no padding past the gap");
    static_assert(offsetof(bg_ac_block, state) == sizeof(bg_ac_header),
                  "the counters sit directly after the header");

    check(judge(1000, bg_ac_state{}) == BG_AC_INDICATOR_NONE,
          "an empty state has no verdict");
    check(bg_ac_indicate(1000, nullptr) == BG_AC_INDICATOR_NONE,
          "a missing state has no verdict");

    // A refused session is a configuration state, not a kick.
    bg_ac_state refused{};
    refused.refused = 1;
    refused.mode = 1;  // null
    check(judge(60000, refused) == BG_AC_INDICATOR_UNPROTECTED,
          "a refused session is named unprotected");

    // A session with no challenge waits, then names the silence. Silence is
    // not proof of safety: a host can 403 without ever challenging.
    bg_ac_state quiet = session_at(1000);
    check(judge(1000, quiet) == BG_AC_INDICATOR_WAITING,
          "a fresh session waits for its first challenge");
    check(judge(1000 + BG_AC_QUIET_MS, quiet) == BG_AC_INDICATOR_WAITING,
          "the quiet window includes its last millisecond");
    check(judge(1000 + BG_AC_QUIET_MS + 1, quiet) == BG_AC_INDICATOR_NO_CHALLENGE,
          "silence after the quiet window is not called safe");
    check(judge(1000 + 90000, quiet) == BG_AC_INDICATOR_NO_CHALLENGE,
          "a silent session past the 403 window is still not safe");
    check(judge(500, session_at(1000)) == BG_AC_INDICATOR_WAITING,
          "a begin time ahead of the clock is a sampling gap");

    // One challenge is already the countdown, however fresh it is and whether
    // or not a reply went out: an echo is not an attestation.
    bg_ac_state challenged = challenged_at(9500);
    challenged.replies = 4;
    check(judge(10000, challenged) == BG_AC_INDICATOR_DETECTED,
          "the first answered challenge is a kick countdown");
    check(judge(9500, challenged) == BG_AC_INDICATOR_DETECTED,
          "even a challenge from this instant is detected");

    bg_ac_state silent = challenged_at(9500);
    silent.replies = 0;
    check(judge(10000, silent) == BG_AC_INDICATOR_DETECTED,
          "an unanswered challenge is detected");

    // EndSession wins over old counters: a new game must not inherit them.
    bg_ac_state ended = challenged;
    ended.session = 0;
    check(judge(60000, ended) == BG_AC_INDICATOR_NONE,
          "a closed session has no verdict even with old counters");

    if (failures) {
        std::printf("anticheat_indicator_test: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("anticheat_indicator_test: ok\n");
    return 0;
}
