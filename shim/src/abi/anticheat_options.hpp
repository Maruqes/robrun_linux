// EOS_AntiCheatClient option structs, EOS SDK 1.20.0.3.
//
// ReceiveMessageFromServerOptions: ApiVersion, DataLengthBytes, Data.
// GetSystemConfigOptions: ApiVersion only.
//
// Platform-free on purpose: the host suite checks the field offsets, so this
// file must not include a Windows header.
#pragma once

#include <cstdint>

namespace eos_ac {

struct ReceiveMessageFromServerOptions {
    std::int32_t ApiVersion;
    std::uint32_t DataLengthBytes;
    const void* Data;
};

struct GetSystemConfigOptions {
    std::int32_t ApiVersion;
};

}  // namespace eos_ac
