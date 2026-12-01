// EOS anti-cheat client surface.
//
// The game registers a MessageToServer callback, begins a session and then
// hands every server message to ReceiveMessageFromServer. Historically this
// file did nothing with any of it: the calls succeeded, the server's messages
// were dropped, and the session stayed silent.
//
// That silence is what a server running the anti-cheat half punishes. This
// translation unit keeps the surface honest and, more importantly, makes it
// observable: every anti-cheat message in both directions is written to
// eos-shim.log as hex, so the protocol can be read from a capture instead of
// guessed at.
//
// EOSSHIM_AC selects the behaviour, either from the environment or from an
// `eosshim-ac.txt` file next to the DLL:
//   off        succeed and stay silent - the historical behaviour
//   null       BeginSession answers EOS_AntiCheat_ClientProtectionNotAvailable
//              (0x2EE0), the same answer a client without an anti-cheat module
//              gives; nothing is sent. This is the default.
//   noiface    the client interface getter answers NULL, as if the module were
//              absent from the SDK
//   echo       send every server message back unchanged
//   probe:HEX  send HEX to the server on BeginSession and after every server
//              message
//
// Every message is logged regardless of the mode, so `off` is a capture mode.

#include "abi/anticheat.hpp"
#include "abi/anticheat_notifications.hpp"
#include "abi/anticheat_options.hpp"
#include "abi/anticheat_policy.hpp"
#include "abi/anticheat_publish.hpp"
#include "abi/bg_anticheat.h"
#include "abi/eos_result.hpp"
#include "core/boot.hpp"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

// EOS_AntiCheatClient_BeginSessionOptions, EOS SDK 1.19.2.
struct BeginSessionOptions {
    std::int32_t ApiVersion;
    void* LocalUserId;
    std::int32_t Mode;
};

// EOS_AntiCheatClient_OnMessageToServerCallbackInfo. Callback info structs in
// EOS carry no ApiVersion; ClientData is first.
struct MessageToServerInfo {
    void* ClientData;
    const void* MessageData;
    std::uint32_t MessageDataSizeBytes;
};

using MessageToServerCallback = void (*)(const MessageToServerInfo*);

inline constexpr std::uint32_t kMaxLoggedBytes = 160;

struct State {
    std::mutex lock;
    eos_ac::Policy policy;
    eos_ac::NotificationRegistry<MessageToServerCallback> to_server;
    bool session = false;
    std::int32_t session_mode = 0;
    unsigned long long received = 0;
    unsigned long long sent = 0;
    unsigned long long answered = 0;
    unsigned long long began_ms = 0;
    unsigned long long first_challenge_ms = 0;
    unsigned long long last_challenge_ms = 0;
    unsigned long long gap_max_ms = 0;
    bool refused = false;
    bool warned_enforcing = false;
};

State g_state;

const char* policy_name(eos_ac::Mode mode) {
    switch (mode) {
        case eos_ac::Mode::Off: return "off";
        case eos_ac::Mode::Null: return "null";
        case eos_ac::Mode::NoIface: return "noiface";
        case eos_ac::Mode::Echo: return "echo";
        case eos_ac::Mode::Probe: return "probe";
    }
    return "off";
}

// EOSSHIM_AC wins; without it, a one-line file next to the DLL selects the
// mode. Steam launches the game from its own client, so the environment is not
// available on a Proton install; the file is.
bool read_mode_file(char* out, std::size_t capacity) {
    char module[MAX_PATH] = {};
    HMODULE self = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(&g_state), &self) ||
        !GetModuleFileNameA(self, module, MAX_PATH)) {
        return false;
    }
    char* slash = std::strrchr(module, '\\');
    if (!slash) return false;
    slash[1] = '\0';

    std::string path = std::string(module) + "eosshim-ac.txt";
    FILE* file = std::fopen(path.c_str(), "r");
    if (!file) return false;
    const std::size_t read = std::fread(out, 1, capacity - 1, file);
    std::fclose(file);
    out[read] = '\0';
    for (std::size_t i = 0; i < read; ++i) {
        if (out[i] == '\r' || out[i] == '\n' || out[i] == ' ' || out[i] == '\t') {
            out[i] = '\0';
            break;
        }
    }
    return out[0] != '\0';
}

BOOL CALLBACK load_policy(PINIT_ONCE, PVOID, PVOID*) {
    char text[256] = {};
    const DWORD env_len = GetEnvironmentVariableA("EOSSHIM_AC", text, sizeof text);
    if (env_len >= sizeof text) {
        shim_log("proxy: anticheat: EOSSHIM_AC ignored: %lu chars exceed %zu, keeping default %s",
                 static_cast<unsigned long>(env_len), sizeof text - 1,
                 policy_name(g_state.policy.mode));
        return TRUE;
    }
    if (!env_len && !read_mode_file(text, sizeof text)) {
        shim_log("proxy: anticheat: policy=%s (default) probe_len=0",
                 policy_name(g_state.policy.mode));
        return TRUE;
    }

    eos_ac::Policy parsed;
    if (eos_ac::parse_policy(text, &parsed)) {
        g_state.policy = parsed;
        shim_log("proxy: anticheat: policy=%s probe_len=%zu", policy_name(parsed.mode),
                 parsed.probe_len);
        return TRUE;
    }
    shim_log("proxy: anticheat: EOSSHIM_AC=%s is not understood, keeping default %s", text,
             policy_name(g_state.policy.mode));
    return TRUE;
}

INIT_ONCE g_policy_once = INIT_ONCE_STATIC_INIT;

void policy() { InitOnceExecuteOnce(&g_policy_once, load_policy, nullptr, nullptr); }

const char* hex_of(const std::uint8_t* data, std::size_t len, char* scratch,
                   std::size_t scratch_len) {
    return eos_ac::hex_text(data, len, kMaxLoggedBytes, scratch, scratch_len);
}

// Hands one message to the callback the game registered with
// AddNotifyMessageToServer. Must run on the thread the game called us from:
// the callback goes straight back into the game's network send path. The
// callback snapshot is taken under the lock and invoked without it, because
// the game is allowed to re-enter the shim from inside the callback. Returns
// true when at least one handler actually took the message.
bool send_to_server(const std::uint8_t* data, std::size_t len) {
    using Registry = eos_ac::NotificationRegistry<MessageToServerCallback>;
    Registry::Entry entries[Registry::kCapacity] = {};
    std::size_t count = 0;
    {
        std::lock_guard<std::mutex> guard(g_state.lock);
        g_state.to_server.copy(entries);
        for (const Registry::Entry& entry : entries) {
            if (entry.id != 0) ++count;
        }
    }
    if (count == 0) {
        shim_log("proxy: anticheat: send dropped len=%zu: no MessageToServer handler", len);
        return false;
    }

    for (const Registry::Entry& entry : entries) {
        if (entry.id == 0) continue;
        MessageToServerInfo info{};
        info.ClientData = entry.client_data;
        info.MessageData = data;
        info.MessageDataSizeBytes = static_cast<std::uint32_t>(len);
        entry.callback(&info);
        std::lock_guard<std::mutex> guard(g_state.lock);
        ++g_state.sent;
    }
    return true;
}

// Copies the session counters into the state the named section exposes to any
// local reader. A failure to publish never changes the anti-cheat result the
// game gets.
void publish_state() {
    bg_ac_state snapshot{};
    {
        std::lock_guard<std::mutex> guard(g_state.lock);
        snapshot.session = g_state.session ? 1u : 0u;
        snapshot.refused = g_state.refused ? 1u : 0u;
        snapshot.mode = static_cast<std::uint32_t>(g_state.policy.mode);
        snapshot.began_ms = g_state.began_ms;
        snapshot.last_challenge_ms = g_state.last_challenge_ms;
        snapshot.challenges = g_state.received;
        snapshot.replies = g_state.answered;
        snapshot.gap_max_ms = g_state.gap_max_ms;
    }
    anticheat_publish::publish(snapshot);
}

}  // namespace

extern "C" std::int32_t shim_anticheat_interface_available() {
    policy();
    return eos_ac::interface_available(g_state.policy) ? 1 : 0;
}

extern "C" std::int32_t EOS_AntiCheatClient_BeginSession(void*,
                                                         const BeginSessionOptions* options) {
    stub("EOS_AntiCheatClient_BeginSession");
    policy();

    const std::int32_t api = options ? options->ApiVersion : 0;
    const std::int32_t mode = options ? options->Mode : 0;

    shim_log("proxy: anticheat: begin api=%d mode=%d", api, mode);

    if (g_state.policy.mode == eos_ac::Mode::Null) {
        shim_log("proxy: anticheat: begin refused result=0x%x (ClientProtectionNotAvailable)",
                 eos_result::kClientProtectionNotAvailable);
        // The published state marks this as an unprotected client, not as an
        // idle one.
        {
            std::lock_guard<std::mutex> guard(g_state.lock);
            g_state.refused = true;
        }
        publish_state();
        return eos_result::kClientProtectionNotAvailable;
    }

    {
        std::lock_guard<std::mutex> guard(g_state.lock);
        g_state.session = true;
        g_state.session_mode = mode;
        g_state.received = 0;
        g_state.sent = 0;
        g_state.answered = 0;
        g_state.began_ms = GetTickCount64();
        g_state.first_challenge_ms = 0;
        g_state.last_challenge_ms = 0;
        g_state.gap_max_ms = 0;
        g_state.refused = false;
        g_state.warned_enforcing = false;
    }
    publish_state();

    if (g_state.policy.mode == eos_ac::Mode::Probe && g_state.policy.probe_len) {
        char scratch[kMaxLoggedBytes * 2 + 1] = {};
        const auto hex = hex_of(g_state.policy.probe, g_state.policy.probe_len, scratch,
                                sizeof scratch);
        shim_log("proxy: anticheat: send begin probe len=%zu data=%s",
                 g_state.policy.probe_len, hex);
        send_to_server(g_state.policy.probe, g_state.policy.probe_len);
    }

    return eos_result::kSuccess;
}

extern "C" std::int32_t EOS_AntiCheatClient_EndSession(void*) {
    stub("EOS_AntiCheatClient_EndSession");

    {
        std::lock_guard<std::mutex> guard(g_state.lock);

        const unsigned long long now = GetTickCount64();
        const unsigned long long lasted = g_state.began_ms ? now - g_state.began_ms : 0;
        const unsigned long long first = g_state.first_challenge_ms && g_state.began_ms
                                             ? g_state.first_challenge_ms - g_state.began_ms
                                             : 0;
        const eos_ac::Verdict verdict =
            eos_ac::verdict_for(g_state.policy, g_state.received, g_state.sent);

        shim_log("proxy: anticheat: end mode=%d received=%llu sent=%llu", g_state.session_mode,
                 g_state.received, g_state.sent);
        shim_log("proxy: anticheat: summary policy=%s lasted_ms=%llu challenges=%llu sends=%llu "
                 "first_challenge_ms=%llu verdict=%s",
                 policy_name(g_state.policy.mode), lasted, g_state.received, g_state.sent, first,
                 eos_ac::verdict_name(verdict));
        if (verdict == eos_ac::Verdict::Silent) {
            shim_log("proxy: anticheat: the host ran the anti-cheat server half and this client "
                     "never answered, so it was disconnected with 403/E-0503");
            shim_log("proxy: anticheat: no policy mode produces the EAC attestation; only a host "
                     "without the server half survives");
        }

        g_state.session = false;
        g_state.session_mode = 0;
        g_state.began_ms = 0;
        g_state.first_challenge_ms = 0;
        g_state.last_challenge_ms = 0;
        g_state.gap_max_ms = 0;
        g_state.refused = false;
        g_state.warned_enforcing = false;
    }
    publish_state();
    return eos_result::kSuccess;
}

extern "C" std::int32_t EOS_AntiCheatClient_GetSystemConfig(
    void*, const eos_ac::GetSystemConfigOptions* options, std::int32_t* out) {
    stub("EOS_AntiCheatClient_GetSystemConfig");
    policy();

    const std::int32_t api = options ? options->ApiVersion : 0;
    if (!options || !out) {
        shim_log("proxy: anticheat: system-config refused api=%d options=%p out=%p result=%d",
                 api, static_cast<const void*>(options), static_cast<void*>(out),
                 eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }

    // No EAC client module is loaded, so there is no system configuration to
    // report. The genuine SDK answers NotImplemented in exactly this state
    // (the failsafe null client), and the game treats that as "not available".
    shim_log("proxy: anticheat: system-config api=%d result=0x%x (no client module)",
             api, eos_result::kNotImplemented);
    return eos_result::kNotImplemented;
}

// Persistent settings are stored by the EAC client module. With no module
// loaded the genuine SDK answers NotImplemented; nothing is cached here.
extern "C" std::int32_t EOS_AntiCheatClient_GetPersistentSetting(
    void*, const void* raw_options, void* out) {
    stub("EOS_AntiCheatClient_GetPersistentSetting");
    policy();
    const std::int32_t api =
        raw_options ? *static_cast<const std::int32_t*>(raw_options) : 0;
    if (!raw_options || !out) {
        shim_log("proxy: anticheat: persistent-get refused api=%d options=%p out=%p "
                 "result=%d", api, raw_options, out, eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }
    shim_log("proxy: anticheat: persistent-get api=%d result=0x%x (no client module)",
             api, eos_result::kNotImplemented);
    return eos_result::kNotImplemented;
}

extern "C" std::int32_t EOS_AntiCheatClient_SetPersistentSetting(
    void*, const void* raw_options) {
    stub("EOS_AntiCheatClient_SetPersistentSetting");
    policy();
    const std::int32_t api =
        raw_options ? *static_cast<const std::int32_t*>(raw_options) : 0;
    if (!raw_options) {
        shim_log("proxy: anticheat: persistent-set refused api=0 options=null result=%d",
                 eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }
    shim_log("proxy: anticheat: persistent-set api=%d result=0x%x (no client module)",
             api, eos_result::kNotImplemented);
    return eos_result::kNotImplemented;
}

extern "C" std::uint64_t EOS_AntiCheatClient_AddNotifyMessageToServer(
    void*, const void*, void* client_data, MessageToServerCallback callback) {
    stub("EOS_AntiCheatClient_AddNotifyMessageToServer");

    std::lock_guard<std::mutex> guard(g_state.lock);
    const std::uint64_t id = g_state.to_server.add(callback, client_data);
    shim_log("proxy: anticheat: handler add id=%llu callback=%p client_data=%p", id,
             reinterpret_cast<void*>(callback), client_data);
    return id;
}

extern "C" std::int32_t EOS_AntiCheatClient_RemoveNotifyMessageToServer(void*,
                                                                       std::uint64_t id) {
    stub("EOS_AntiCheatClient_RemoveNotifyMessageToServer");

    std::lock_guard<std::mutex> guard(g_state.lock);
    const bool removed = g_state.to_server.remove(id);
    shim_log("proxy: anticheat: handler remove id=%llu found=%d", id,
             removed ? 1 : 0);
    return eos_result::kSuccess;
}

extern "C" std::int32_t EOS_AntiCheatClient_ReceiveMessageFromServer(void*,
                                                                     const void* raw_options) {
    policy();
    if (!raw_options) {
        shim_log("proxy: anticheat: recv dropped: no options result=%d",
                 eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }

    const auto* options =
        static_cast<const eos_ac::ReceiveMessageFromServerOptions*>(raw_options);
    const std::uint32_t len = options->DataLengthBytes;
    const void* data = options->Data;

    unsigned long long received = 0;
    unsigned long long sent = 0;
    unsigned long long since_begin_ms = 0;
    bool first_challenge = false;
    bool warn_enforcing = false;
    {
        std::lock_guard<std::mutex> guard(g_state.lock);
        const unsigned long long now = GetTickCount64();
        received = ++g_state.received;
        sent = g_state.sent + 1;
        if (g_state.last_challenge_ms && now > g_state.last_challenge_ms) {
            const unsigned long long gap = now - g_state.last_challenge_ms;
            if (gap > g_state.gap_max_ms) g_state.gap_max_ms = gap;
        }
        g_state.last_challenge_ms = now;
        if (g_state.received == 1 && g_state.began_ms) {
            g_state.first_challenge_ms = now;
            since_begin_ms = now - g_state.began_ms;
            first_challenge = true;
            warn_enforcing =
                g_state.policy.mode == eos_ac::Mode::Off && !g_state.warned_enforcing;
            g_state.warned_enforcing = g_state.warned_enforcing || warn_enforcing;
        }
    }
    publish_state();

    if (first_challenge) {
        shim_log("proxy: anticheat: first challenge %llu ms after begin", since_begin_ms);
        if (warn_enforcing) {
            shim_log("proxy: anticheat: ENFORCING HOST: this host runs the anti-cheat server half");
            shim_log("proxy: anticheat: no policy mode produces the EAC attestation, so this "
                     "client will be disconnected with 403/E-0503");
            shim_log("proxy: anticheat: only a host without the server half survives");
        }
    }

    char scratch[kMaxLoggedBytes * 2 + 1] = {};
    const auto hex = hex_of(static_cast<const std::uint8_t*>(data), len, scratch,
                            sizeof scratch);

    shim_log("proxy: anticheat: recv n=%llu api=%d len=%u data=%s%s", received,
             options->ApiVersion, len, hex, len > kMaxLoggedBytes ? " (truncated)" : "");

    if (!data || len == 0) {
        shim_log("proxy: anticheat: recv ignored: empty payload");
        return eos_result::kSuccess;
    }

    std::vector<std::uint8_t> reply(len);
    const std::size_t reply_len =
        eos_ac::reply_for(g_state.policy, static_cast<const std::uint8_t*>(data), len,
                         reply.data(), reply.size());
    if (reply_len == 0) return eos_result::kSuccess;

    char reply_hex[kMaxLoggedBytes * 2 + 1] = {};
    const auto text = hex_of(reply.data(), reply_len, reply_hex, sizeof reply_hex);
    shim_log("proxy: anticheat: send n=%llu len=%zu data=%s", sent, reply_len, text);
    if (!send_to_server(reply.data(), reply_len)) return eos_result::kSuccess;

    // Only a reply the game actually took counts as answered: a dropped send
    // leaves the server silent and the client kicked.
    {
        std::lock_guard<std::mutex> guard(g_state.lock);
        ++g_state.answered;
    }
    publish_state();
    return eos_result::kSuccess;
}
