// The anti-cheat badge: one small always-on-top line in the top-right corner of
// the screen, green while the server is not challenging the session and red as
// soon as it challenges a client the shim cannot attest.
//
// Owned by the shim because this tree ships one DLL and no companion process.
// The window runs on its own thread, ignores the mouse and never takes focus;
// it is diagnostic and does not touch the game.
#pragma once

namespace anticheat_badge {

// Starts the badge thread. Safe to call more than once; a failure is logged and
// the shim keeps working.
void start();

// Stops and joins the thread. Called from EOS_Shutdown.
void stop();

}  // namespace anticheat_badge
