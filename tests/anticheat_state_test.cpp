// The published anti-cheat state: layout and identity.
//
// The shim writes the block under a seqlock and any local process may map the
// same named section with its own build of bg_anticheat.h, so the header and the
// body must stay byte-identical and the magic/version must not drift.
#include "abi/bg_anticheat.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::printf("  FAIL: %s\n", what);
    ++failures;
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

    // Identity: a reader uses these values to recognise the section.
    check(BG_AC_MAGIC == 0x42474143u, "the magic spells BGAC");
    check(BG_AC_VERSION == 1u, "the version is the one readers know");
    check(std::strcmp(BG_AC_SECTION, "Local\\RobRun.AntiCheat.v1") == 0,
          "the section name is the published one");

    // A zeroed state is the idle block the shim publishes before any session.
    const bg_ac_state idle{};
    check(idle.session == 0 && idle.refused == 0 && idle.mode == 0,
          "a zeroed state has no session, no refusal and mode off");
    check(idle.challenges == 0 && idle.replies == 0 && idle.gap_max_ms == 0,
          "a zeroed state has no counters");

    if (failures) {
        std::printf("anticheat_state_test: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("anticheat_state_test: ok\n");
    return 0;
}
