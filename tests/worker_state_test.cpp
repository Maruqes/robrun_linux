#include "core/worker_state.hpp"

#include <cstdio>

int main() {
    shim_workers::State idle;
    if (!idle.begin_shutdown() || !idle.idle()) {
        std::printf("[!] worker_state: idle shutdown did not complete\n");
        return 1;
    }

    shim_workers::State state;
    if (!state.try_begin() || !state.try_begin()) {
        std::printf("[!] worker_state: active workers were rejected\n");
        return 1;
    }
    if (state.begin_shutdown()) {
        std::printf("[!] worker_state: shutdown completed with active workers\n");
        return 1;
    }
    if (state.try_begin()) {
        std::printf("[!] worker_state: shutdown accepted new work\n");
        return 1;
    }
    state.end();
    if (state.idle()) {
        std::printf("[!] worker_state: one active worker was lost\n");
        return 1;
    }
    state.end();
    if (!state.idle() || !state.shutting_down()) {
        std::printf("[!] worker_state: final worker did not complete shutdown\n");
        return 1;
    }
    if (state.begin_shutdown()) {
        std::printf("[!] worker_state: repeated shutdown was treated as first\n");
        return 1;
    }
    std::printf("[ok] worker_state\n");
    return 0;
}
