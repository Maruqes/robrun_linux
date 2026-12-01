// Publishing the anti-cheat session state.
//
// The shim owns a small named section so another process can read the state.
// Windows-only, so the host suite never compiles this file.
#pragma once

#include "abi/bg_anticheat.h"

namespace anticheat_publish {

// Writes one consistent snapshot. The first call creates the section. The
// caller fills every field it owns except `seq`, which the publisher writes.
void publish(const bg_ac_state& state);

// Creates the section with an idle state when it does not exist yet, so a reader
// can tell "shim loaded, no session" from "no shim". A live session or a
// finished one with counters is never overwritten.
void publish_idle();

}  // namespace anticheat_publish
