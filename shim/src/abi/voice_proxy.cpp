#include "abi/anticheat.hpp"
#include "core/boot.hpp"

#include <cstdint>

#define EOS_STUB(name) extern "C" std::int32_t name(void) { return stub(#name); }
#include "voice_proxy_stubs.inc"

namespace {
char anticheat_handle;
}

extern "C" void* EOS_Platform_GetAntiCheatClientInterface(void*) {
    stub("EOS_Platform_GetAntiCheatClientInterface");
    return shim_anticheat_interface_available() ? &anticheat_handle : nullptr;
}
