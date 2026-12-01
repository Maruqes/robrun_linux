// EOS SDK proxy shim.
//
// Stage D: every export logs its name and returns EOS_Success.
// Stage E1: the calls the observed game trail demands are implemented for real:
//           platform handle, interface handles, connect login with an async
//           callback, id token, and the anti-cheat session calls.
//
// Everything is still local: no network, no real identity, no anti-cheat.
//
// Build: build.bat (MSVC) or build_linux.sh (MinGW cross).

#define _CRT_SECURE_NO_WARNINGS

#include "abi/anticheat.hpp"
#include "abi/anticheat_badge.hpp"
#include "abi/anticheat_publish.hpp"
#include "abi/eos_result.hpp"
#include "abi/eos_types.hpp"
#include "core/boot.hpp"
#include "core/worker_state.hpp"

#include <windows.h>

#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>

#define EOS_STUB(name)                       \
    extern "C" std::int32_t name(void) {     \
        return stub(#name);                  \
    }

#include "exports.inc"

namespace {

HMODULE g_module = nullptr;

std::mutex g_workers_lock;
std::condition_variable g_workers_done;
shim_workers::State g_workers;
thread_local bool g_worker_context = false;

void finish_worker(HMODULE module) {
    {
        std::lock_guard<std::mutex> guard(g_workers_lock);
        g_workers.end();
        g_workers_done.notify_all();
    }
    // Drop the module reference acquired when this worker started. The last
    // worker unloads from its own thread, never while worker code is executing.
    FreeLibraryAndExitThread(module, 0);
}

template <typename Job, DWORD WINAPI (*Entry)(LPVOID)>
bool start_worker(Job* job) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCSTR>(&g_module), &module)) {
        return false;
    }
    job->module = module;

    std::lock_guard<std::mutex> guard(g_workers_lock);
    if (!g_workers.try_begin()) {
        FreeLibrary(module);
        return false;
    }
    HANDLE thread = CreateThread(nullptr, 0, Entry, job, 0, nullptr);
    if (!thread) {
        g_workers.end();
        FreeLibrary(module);
        return false;
    }
    CloseHandle(thread);
    return true;
}

void shutdown_workers() {
    {
        std::lock_guard<std::mutex> guard(g_workers_lock);
        g_workers.begin_shutdown();
    }

    // A callback may call EOS_Shutdown from its own worker. It cannot wait for
    // itself; the module reference keeps the code alive until that worker exits.
    if (g_worker_context) return;

    std::unique_lock<std::mutex> lock(g_workers_lock);
    g_workers_done.wait(lock, [] { return g_workers.idle(); });
}

}  // namespace

namespace e1 {

Platform g_platform;
Connect g_connect;
Auth g_auth;
AntiCheatClient g_anticheat;
RTC g_rtc;
RtcAudio g_rtc_audio;

// Stand-in for the JSON web token EOS would issue. It is syntactically a
// three-segment JWS; the game decodes it and reads the claims.
const char kIdToken[] =
    "eyJhbGciOiJSUzI1NiIsInR5cCI6IkpXVCIsImtpZCI6IjAwMDAwMDAwMDAwMDAwMDAwMDAw"
    "MDAwMDAwMDAwIn0.eyJzdWIiOiIwMDAwMDAwMGExYjJjM2Q0YTFiMmMzZDQwMDAwMDAwMSIsInBm"
    "Y2lkIjoiMDAwMDAwMDBhMWIyYzNkNGExYjJjM2Q0MDAwMDAwMDIiLCJpc3MiOiJodHRwczovL2Fw"
    "aS5lcGljZ2FtZXMuZGV2L2VwaWMvaWQvdjIiLCJhdWQiOiJ4eXphNzg5MW11MGw5ajV0Nmg3Yjhu"
    "OW0wcDFxMnIzcyIsImV4cCI6NDEwMjQ0NDgwMCwiaWF0IjoxNzYzNTAwMDAwLCJqdGkiOiIwMDAw"
    "MDAwMDAwMDAwMDAwIn0.AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";

struct LoginJob {
    void* clientData = nullptr;
    LoginCallback callback = nullptr;
    HMODULE module = nullptr;
};

struct AuthJob {
    void* clientData = nullptr;
    AuthCallback callback = nullptr;
    HMODULE module = nullptr;
};

struct CancelJob {
    void* clientData = nullptr;
    CancelLoginCallback callback = nullptr;
    HMODULE module = nullptr;
};

DWORD WINAPI login_thread(LPVOID param) {
    g_worker_context = true;
    LoginJob* job = static_cast<LoginJob*>(param);
    HMODULE module = job->module;
    Sleep(10);  // never call back inside the API function: games hold locks

    LoginCallbackInfo info{};
    info.ResultCode = eos_result::kSuccess;
    info.ClientData = job->clientData;
    info.LocalUserId = const_cast<char*>(kUserId);
    shim_log("proxy: connect: login callback result=%d user=%s", info.ResultCode,
             kUserId);
    job->callback(&info);

    delete job;
    g_worker_context = false;
    finish_worker(module);
    return 0;
}

DWORD WINAPI auth_thread(LPVOID param) {
    g_worker_context = true;
    AuthJob* job = static_cast<AuthJob*>(param);
    HMODULE module = job->module;
    Sleep(10);

    AuthLoginCallbackInfo info{};
    info.ResultCode = eos_result::kSuccess;
    info.ClientData = job->clientData;
    info.LocalUserId = const_cast<char*>(kEpicId);
    info.SelectedAccountId = const_cast<char*>(kEpicId);
    shim_log("proxy: auth: login callback result=%d user=%s", info.ResultCode,
             kEpicId);
    job->callback(&info);

    delete job;
    g_worker_context = false;
    finish_worker(module);
    return 0;
}

DWORD WINAPI cancel_thread(LPVOID param) {
    g_worker_context = true;
    CancelJob* job = static_cast<CancelJob*>(param);
    HMODULE module = job->module;
    Sleep(10);

    CancelLoginCallbackInfo info{};
    // The synthetic login finishes in 10 ms, so by the time the game can ask
    // to cancel it there is nothing left to cancel. EOS_NoChange is the
    // documented answer for a valid request that cancelled no login.
    info.ResultCode = eos_result::kNoChange;
    info.ClientData = job->clientData;
    shim_log("proxy: auth: cancel callback result=%d client_data=%p", info.ResultCode,
             job->clientData);
    job->callback(&info);

    delete job;
    g_worker_context = false;
    finish_worker(module);
    return 0;
}

}  // namespace e1

extern "C" const char* EOS_GetVersion(void) {
    stub("EOS_GetVersion");
    return "1.20.0.3-60063259@Public";
}

// -- platform ---------------------------------------------------------------

extern "C" void* EOS_Platform_Create(const void*) {
    stub("EOS_Platform_Create");
    // Publish an idle state and start the top-right badge, so a loaded shim with
    // no session is distinguishable from a missing one.
    anticheat_publish::publish_idle();
    anticheat_badge::start();
    return &e1::g_platform;
}

extern "C" std::int32_t EOS_Platform_Tick(void*) {
    // The game's per-frame call. Everything here runs on the game's main thread.
    return stub("EOS_Platform_Tick");
}

extern "C" void EOS_Platform_Release(void*) {
    stub("EOS_Platform_Release");
}

extern "C" std::int32_t EOS_Shutdown(void) {
    anticheat_badge::stop();
    shutdown_workers();
    return stub("EOS_Shutdown");
}

#define EOS_INTERFACE_GETTER(name, handle)              \
    extern "C" void* name(void*) {                      \
        stub(#name);                                    \
        return &e1::handle;                             \
    }

EOS_INTERFACE_GETTER(EOS_Platform_GetConnectInterface, g_connect)
EOS_INTERFACE_GETTER(EOS_Platform_GetAuthInterface, g_auth)
// The anti-cheat interface is the one getter that may answer NULL.
extern "C" void* EOS_Platform_GetAntiCheatClientInterface(void*) {
    stub("EOS_Platform_GetAntiCheatClientInterface");
    if (!shim_anticheat_interface_available()) return nullptr;
    return &e1::g_anticheat;
}
EOS_INTERFACE_GETTER(EOS_Platform_GetRTCInterface, g_rtc)
EOS_INTERFACE_GETTER(EOS_RTC_GetAudioInterface, g_rtc_audio)

// -- connect ----------------------------------------------------------------

extern "C" std::int32_t EOS_Connect_Login(void*, const e1::LoginOptions*,
                                          void* clientData, e1::LoginCallback callback) {
    stub("EOS_Connect_Login");
    if (!callback) {
        shim_log("proxy: connect: login refused: no callback result=%d",
                 eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }
    auto* job = new e1::LoginJob{clientData, callback, nullptr};
    if (!start_worker<e1::LoginJob, e1::login_thread>(job)) {
        shim_log("proxy: connect: login worker unavailable result=%d error=%lu",
                 eos_result::kInvalidParameters, GetLastError());
        delete job;
        return eos_result::kInvalidParameters;
    }
    return eos_result::kSuccess;
}

extern "C" std::int32_t EOS_Connect_GetLoginStatus(void*, void*) {
    stub("EOS_Connect_GetLoginStatus");
    return eos_result::kLoginStatusLoggedIn;
}

extern "C" std::int32_t EOS_Connect_CopyIdToken(void*, const e1::CopyIdTokenOptions*,
                                                e1::IdToken** out) {
    stub("EOS_Connect_CopyIdToken");
    if (!out) {
        shim_log("proxy: connect: copy id token refused: no out slot result=%d",
                 eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }
    auto* token = new e1::IdToken{};
    token->ApiVersion = 1;
    token->ProductUserId = const_cast<char*>(e1::kUserId);
    token->JsonWebToken = e1::kIdToken;
    *out = token;
    return eos_result::kSuccess;
}

extern "C" void EOS_Connect_IdToken_Release(e1::IdToken* token) {
    stub("EOS_Connect_IdToken_Release");
    delete token;
}

extern "C" std::uint64_t EOS_Connect_AddNotifyAuthExpiration(void*, const void*, void*,
                                                             void*) {
    stub("EOS_Connect_AddNotifyAuthExpiration");
    return 1;
}

// -- auth -------------------------------------------------------------------

extern "C" std::int32_t EOS_Auth_Login(void*, const e1::AuthLoginOptions*,
                                       void* clientData, e1::AuthCallback callback) {
    stub("EOS_Auth_Login");
    if (!callback) {
        shim_log("proxy: auth: login refused: no callback result=%d",
                 eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }
    auto* job = new e1::AuthJob{clientData, callback, nullptr};
    if (!start_worker<e1::AuthJob, e1::auth_thread>(job)) {
        shim_log("proxy: auth: login worker unavailable result=%d error=%lu",
                 eos_result::kInvalidParameters, GetLastError());
        delete job;
        return eos_result::kInvalidParameters;
    }
    return eos_result::kSuccess;
}

extern "C" std::int32_t EOS_Auth_GetLoginStatus(void*, void*) {
    stub("EOS_Auth_GetLoginStatus");
    return eos_result::kLoginStatusLoggedIn;
}

// EOS_Auth_CancelLogin cancels an in-progress login. The synthetic login
// finishes in 10 ms, so NoChange is the honest answer; the callback still runs
// on a worker thread, as the asynchronous contract requires.
extern "C" void EOS_Auth_CancelLogin(void* handle,
                                     const e1::CancelLoginOptions* options,
                                     void* clientData,
                                     e1::CancelLoginCallback callback) {
    stub("EOS_Auth_CancelLogin");
    const std::int32_t api = options ? options->ApiVersion : 0;
    if (!callback) {
        shim_log("proxy: auth: cancel ignored: no callback api=%d handle=%p", api, handle);
        return;
    }
    auto* job = new e1::CancelJob{clientData, callback, nullptr};
    if (!start_worker<e1::CancelJob, e1::cancel_thread>(job)) {
        shim_log("proxy: auth: cancel worker unavailable api=%d error=%lu", api,
                 GetLastError());
        delete job;
        return;
    }
    shim_log("proxy: auth: cancel requested api=%d handle=%p", api, handle);
}

// EOS_Presence_HasExplicitPresence answers EOS_Bool, not a result code. The
// shim keeps no presence cache, so the answer is always EOS_FALSE.
extern "C" std::int32_t EOS_Presence_HasExplicitPresence(void*, const void*) {
    stub("EOS_Presence_HasExplicitPresence");
    return 0;
}

extern "C" std::int32_t EOS_Auth_CopyUserAuthToken(
    void*, const e1::CopyUserAuthTokenOptions*, void* local_user_id,
    e1::AuthToken** out) {
    stub("EOS_Auth_CopyUserAuthToken");
    if (!local_user_id || !out) {
        shim_log("proxy: auth: copy user auth token refused: user=%p out=%p result=%d",
                 local_user_id, out, eos_result::kInvalidParameters);
        return eos_result::kInvalidParameters;
    }
    auto* token = new e1::AuthToken{};
    token->ApiVersion = e1::kAuthTokenApiLatest;
    token->App = "RobRun";
    token->ClientId = "emulator";
    token->AccountId = local_user_id;
    token->AccessToken = "emulator-access-token";
    token->ExpiresIn = 3600.0;
    token->ExpiresAt = e1::kTokenExpiresAt;
    token->AuthType = 1;
    token->RefreshToken = "emulator-refresh-token";
    token->RefreshExpiresIn = 86400.0;
    token->RefreshExpiresAt = e1::kTokenExpiresAt;
    *out = token;
    return eos_result::kSuccess;
}

extern "C" void* EOS_Auth_GetLoggedInAccountByIndex(void*, std::int32_t index) {
    stub("EOS_Auth_GetLoggedInAccountByIndex");
    return index == 0 ? const_cast<char*>(e1::kEpicId) : nullptr;
}

extern "C" std::int32_t EOS_Auth_GetLoggedInAccountsCount(void*) {
    stub("EOS_Auth_GetLoggedInAccountsCount");
    return 1;
}

extern "C" void EOS_Auth_Token_Release(e1::AuthToken* token) {
    stub("EOS_Auth_Token_Release");
    delete token;
}

extern "C" void* EOS_EpicAccountId_FromString(const char* value) {
    stub("EOS_EpicAccountId_FromString");
    if (!value || std::strlen(value) != 32) return nullptr;
    return const_cast<char*>(e1::kEpicId);
}

extern "C" std::int32_t EOS_EpicAccountId_ToString(void*, char* buffer,
                                                   std::int32_t* length) {
    stub("EOS_EpicAccountId_ToString");
    const std::int32_t offered = length ? *length : -1;
    const std::int32_t result =
        eos_result::copy_id_string(e1::kEpicId, sizeof e1::kEpicId, buffer, length);
    if (result != eos_result::kSuccess) {
        shim_log("proxy: ids: epic account to-string result=%d offered=%d need=%zu",
                 result, offered, sizeof e1::kEpicId);
    }
    return result;
}

// -- ids --------------------------------------------------------------------

extern "C" void* EOS_ProductUserId_FromString(const char* value) {
    stub("EOS_ProductUserId_FromString");
    if (!value || std::strlen(value) != 32) return nullptr;
    return const_cast<char*>(e1::kUserId);
}

extern "C" std::int32_t EOS_ProductUserId_IsValid(const char* value) {
    return e1::valid_id_handle(value) ? 1 : 0;
}
extern "C" std::int32_t EOS_EpicAccountId_IsValid(const char* value) {
    return e1::valid_id_handle(value) ? 1 : 0;
}

extern "C" std::int32_t EOS_EResult_IsOperationComplete(std::int32_t result) {
    return eos_result::operation_complete(result) ? 1 : 0;
}

extern "C" std::int32_t EOS_ProductUserId_ToString(void*, char* buffer,
                                                   std::int32_t* length) {
    stub("EOS_ProductUserId_ToString");
    const std::int32_t offered = length ? *length : -1;
    const std::int32_t result =
        eos_result::copy_id_string(e1::kUserId, sizeof e1::kUserId, buffer, length);
    if (result != eos_result::kSuccess) {
        shim_log("proxy: ids: product user to-string result=%d offered=%d need=%zu",
                 result, offered, sizeof e1::kUserId);
    }
    return result;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
    } else if (reason == DLL_PROCESS_DETACH) {
        // Worker module references make an explicit unload wait for callbacks.
        // Process termination needs no wait, and waiting here would run under
        // the loader lock.
        shim_restore_fault_filter();
    }
    return TRUE;
}
