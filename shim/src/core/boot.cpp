// Shim boot: the log and the shared stub that every unimplemented export is
// routed to.

#include "core/boot.hpp"

#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace {

constexpr std::uint32_t kLogFirst = 32;
constexpr std::uint32_t kLogEveryNth = 128;

struct State {
    std::mutex lock;
    FILE* file = nullptr;
    bool enabled = true;
    std::unordered_map<const char*, std::uint32_t> calls;
};

State g_state;

BOOL CALLBACK open_log(PINIT_ONCE, PVOID, PVOID*) {
    char flag[8] = {};
    if (GetEnvironmentVariableA("EOSSHIM_LOG", flag, sizeof flag) && flag[0] == '0') {
        g_state.enabled = false;
        return TRUE;
    }

    char module[MAX_PATH] = {};
    HMODULE self = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(&g_state), &self) ||
        !GetModuleFileNameA(self, module, MAX_PATH)) {
        g_state.enabled = false;
        return TRUE;
    }

    if (char* slash = strrchr(module, '\\')) {
        slash[1] = '\0';
    } else {
        module[0] = '\0';
    }

    std::string path = std::string(module) + "eos-shim.log";
    g_state.file = std::fopen(path.c_str(), "a");
    if (!g_state.file) {
        g_state.enabled = false;
        return TRUE;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(g_state.file, "=== shim attached pid=%lu %04d-%02d-%02d %02d:%02d:%02d ===\n",
                 GetCurrentProcessId(), st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond);
    std::fflush(g_state.file);
    return TRUE;
}

INIT_ONCE g_open_once = INIT_ONCE_STATIC_INIT;

}  // namespace

int stub(const char* name) {
    InitOnceExecuteOnce(&g_open_once, open_log, nullptr, nullptr);

    std::lock_guard<std::mutex> guard(g_state.lock);
    const std::uint32_t n = ++g_state.calls[name];
    if (!g_state.enabled || !g_state.file) {
        return 0;
    }
    if (n > kLogFirst && (n % kLogEveryNth) != 0) {
        return 0;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(g_state.file,
                 "[%02d:%02d:%02d.%03d pid=%lu tid=%lu n=%llu] %s%s\n",
                 st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                 GetCurrentProcessId(), GetCurrentThreadId(),
                 static_cast<unsigned long long>(n), name,
                 n > kLogFirst ? " (repeat)" : "");
    std::fflush(g_state.file);
    return 0;
}

void shim_log(const char* fmt, ...) {
    InitOnceExecuteOnce(&g_open_once, open_log, nullptr, nullptr);

    std::lock_guard<std::mutex> guard(g_state.lock);
    if (!g_state.enabled || !g_state.file) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(g_state.file, "[%02d:%02d:%02d.%03d pid=%lu tid=%lu] ", st.wHour, st.wMinute,
                 st.wSecond, st.wMilliseconds, GetCurrentProcessId(), GetCurrentThreadId());
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(g_state.file, fmt, ap);
    va_end(ap);
    std::fputc('\n', g_state.file);
    std::fflush(g_state.file);
}

// ---------------------------------------------------------------------------
// crash probe: if the process dies on a native fault, say where
// ---------------------------------------------------------------------------
namespace {

LPTOP_LEVEL_EXCEPTION_FILTER g_previous_fault_filter = nullptr;

LONG WINAPI on_fault(EXCEPTION_POINTERS* info) {
    // A fault may happen while this thread holds g_state.lock inside stub() or
    // shim_log(). Taking that lock here would deadlock the crash handler, so
    // the ungated fault line uses a separate append handle and no CRT stream.
    const EXCEPTION_RECORD* rec = info->ExceptionRecord;
    void* address = rec->ExceptionAddress;

    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&g_state), &self);

    MEMORY_BASIC_INFORMATION mbi{};
    const char* where = "unknown";
    char module_name[MAX_PATH] = {};
    unsigned long long rva = 0;

    if (VirtualQuery(address, &mbi, sizeof mbi) && mbi.AllocationBase) {
        if (mbi.AllocationBase == self) {
            where = "inside our shim";
            rva = reinterpret_cast<unsigned long long>(address) -
                  reinterpret_cast<unsigned long long>(self);
        } else {
            HMODULE owner = nullptr;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   static_cast<LPCSTR>(mbi.AllocationBase), &owner) &&
                owner) {
                if (GetModuleFileNameA(owner, module_name, MAX_PATH)) where = module_name;
                rva = reinterpret_cast<unsigned long long>(address) -
                      reinterpret_cast<unsigned long long>(owner);
            }
        }
    }

    char line[2048] = {};
    std::snprintf(line, sizeof line,
                  "!!! fault code=0x%08lx address=%p (%s + %#llx) thread=%lu\n",
                  static_cast<unsigned long>(rec->ExceptionCode), address, where, rva,
                  GetCurrentThreadId());

    char path[MAX_PATH] = {};
    if (self && GetModuleFileNameA(self, path, MAX_PATH)) {
        if (char* slash = std::strrchr(path, '\\')) slash[1] = '\0';
        else path[0] = '\0';
    }
    std::strncat(path, "eos-shim.log", sizeof path - std::strlen(path) - 1);
    HANDLE file = CreateFileA(path, FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
        CloseHandle(file);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

}  // namespace

// Registered from DllMain through a one-shot initialiser so it is installed
// before the game makes its first call.
static const bool g_fault_hook = [] {
    g_previous_fault_filter = SetUnhandledExceptionFilter(on_fault);
    return true;
}();

void shim_restore_fault_filter() {
    SetUnhandledExceptionFilter(g_previous_fault_filter);
}
