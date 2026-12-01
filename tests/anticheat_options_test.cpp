// EOS_AntiCheatClient_ReceiveMessageFromServerOptions: the length sits at +4
// and the pointer at +8. Reading the length at +16 reads past what the game
// passes, and a zero there silently drops every server message.
// EOS_AntiCheatClient_GetSystemConfigOptions is the SDK 1.20 shape: one API
// version field, and nothing else is read.
#include "abi/anticheat_options.hpp"

#include <cstddef>
#include <cstdio>

namespace {

using Options = eos_ac::ReceiveMessageFromServerOptions;
using SystemConfigOptions = eos_ac::GetSystemConfigOptions;

static_assert(offsetof(Options, ApiVersion) == 0, "ApiVersion is the first field");
static_assert(offsetof(Options, DataLengthBytes) == 4, "the length follows the version");
static_assert(offsetof(Options, Data) == 8, "the pointer follows the length");
static_assert(sizeof(Options) == 16, "16 bytes, the size the game allocates");
static_assert(offsetof(SystemConfigOptions, ApiVersion) == 0,
              "system-config ApiVersion is the first field");
static_assert(sizeof(SystemConfigOptions) == 4,
              "system-config options carry only the API version");

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::printf("  FAIL: %s\n", what);
    ++failures;
}

}  // namespace

int main() {
    check(offsetof(Options, DataLengthBytes) == 4, "the length is read at +4");
    check(offsetof(Options, Data) == 8, "the payload pointer is read at +8");
    check(sizeof(Options) == 16, "nothing is read past the 16 bytes the game passes");
    check(sizeof(SystemConfigOptions) == 4,
          "system-config reads only the API version");

    if (failures) {
        std::printf("anticheat_options_test: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("anticheat_options_test: ok\n");
    return 0;
}
