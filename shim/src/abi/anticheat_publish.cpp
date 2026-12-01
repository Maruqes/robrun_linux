#include "abi/anticheat_publish.hpp"

#include <windows.h>

#include <cstring>
#include <mutex>

#include "core/boot.hpp"

namespace anticheat_publish {
namespace {

HANDLE g_mapping = nullptr;
bg_ac_block* g_block = nullptr;
bool g_failed = false;

// The seqlock assumes one writer at a time and the badge thread reads the same
// state, so both sides work under this lock.
std::mutex g_lock;
bg_ac_state g_last{};

bool open_section() {
    if (g_block) return true;
    if (g_failed) return false;

    g_mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                   sizeof(bg_ac_block), BG_AC_SECTION);
    if (!g_mapping) {
        g_failed = true;
        shim_log("proxy: anticheat: publish disabled, CreateFileMapping error=%lu",
                 static_cast<unsigned long>(GetLastError()));
        return false;
    }
    const bool created = GetLastError() != ERROR_ALREADY_EXISTS;

    void* view = MapViewOfFile(g_mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(bg_ac_block));
    if (!view) {
        g_failed = true;
        shim_log("proxy: anticheat: publish disabled, MapViewOfFile error=%lu",
                 static_cast<unsigned long>(GetLastError()));
        CloseHandle(g_mapping);
        g_mapping = nullptr;
        return false;
    }

    g_block = static_cast<bg_ac_block*>(view);
    // A reader may keep the mapping alive across game restarts, so a shim that
    // opens a section stamped with another pid starts from zero.
    const std::uint32_t previous_pid =
        g_block->header.magic == BG_AC_MAGIC ? g_block->header.pid : 0;
    const bool reused = !created && previous_pid != GetCurrentProcessId();
    if (created || reused) std::memset(g_block, 0, sizeof(bg_ac_block));

    g_block->header.magic = BG_AC_MAGIC;
    g_block->header.version = BG_AC_VERSION;
    g_block->header.size = sizeof(bg_ac_state);
    g_block->header.pid = GetCurrentProcessId();
    shim_log("proxy: anticheat: publish %s pid=%lu size=%zu",
             created ? "created" : (reused ? "reused, reset" : "opened"),
             static_cast<unsigned long>(g_block->header.pid), sizeof(bg_ac_block));
    return true;
}

// One write. Callers hold g_lock.
void write_locked(const bg_ac_state& state) {
    g_last = state;
    if (!g_block) return;

    bg_ac_state& out = g_block->state;
    const std::uint32_t seq = out.seq;

    out.seq = seq + 1;
    BG_AC_BARRIER();
    out.session = state.session;
    out.refused = state.refused;
    out.mode = state.mode;
    out.began_ms = state.began_ms;
    out.last_challenge_ms = state.last_challenge_ms;
    out.challenges = state.challenges;
    out.replies = state.replies;
    out.gap_max_ms = state.gap_max_ms;
    BG_AC_BARRIER();
    out.seq = seq + 2;
}

}  // namespace

void publish(const bg_ac_state& state) {
    const std::lock_guard<std::mutex> guard(g_lock);
    if (!open_section()) {
        g_last = state;
        return;
    }
    write_locked(state);
}

void publish_idle() {
    const std::lock_guard<std::mutex> guard(g_lock);
    if (!open_section()) return;
    if (g_block->state.session != 0 || g_block->state.challenges != 0) return;
    write_locked(bg_ac_state{});
}

void snapshot(bg_ac_state& out) {
    const std::lock_guard<std::mutex> guard(g_lock);
    out = g_last;
}

}  // namespace anticheat_publish
