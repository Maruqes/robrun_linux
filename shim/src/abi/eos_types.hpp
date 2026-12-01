#pragma once

#include <cstddef>
#include <cstdint>

namespace e1 {

// Opaque handles are stable non-null addresses in this local shim.
struct Platform {};
struct Connect {};
struct Auth {};
struct AntiCheatClient {};
struct RTC {};
struct RtcAudio {};

// Product user ids are 32 hexadecimal characters; EOS formats them uppercase.
inline constexpr char kUserId[] = "00000000A1B2C3D4A1B2C3D400000001";
inline constexpr char kEpicId[] = "00000000DEADBEEF0000000000000001";
inline constexpr char kTokenExpiresAt[] = "2100-01-01T00:00:00.000Z";

// EOS SDK 1.20.0.3 layouts. These definitions are platform-free so the host
// suite can pin their sizes and field offsets before a Windows build uses them.
struct Credentials {
    std::int32_t ApiVersion;
    const char* Token;
    std::int32_t Type;
};

struct LoginOptions {
    std::int32_t ApiVersion;
    const struct Credentials* Credentials;
    const void* UserLoginInfo;
};

struct LoginCallbackInfo {
    std::int32_t ResultCode;
    void* ClientData;
    void* LocalUserId;
    void* ContinuanceToken;
};

using LoginCallback = void (*)(const LoginCallbackInfo*);

struct CopyIdTokenOptions {
    std::int32_t ApiVersion;
    void* LocalUserId;
};

struct IdToken {
    std::int32_t ApiVersion;
    void* ProductUserId;
    const char* JsonWebToken;
};

struct AuthCredentials {
    std::int32_t ApiVersion;
    const char* Id;
    const char* Token;
    std::int32_t Type;
};

struct AuthLoginOptions {
    std::int32_t ApiVersion;
    const struct AuthCredentials* Credentials;
    std::int32_t ScopeFlags;
};

struct AuthLoginCallbackInfo {
    std::int32_t ResultCode;
    void* ClientData;
    void* LocalUserId;
    const void* PinGrantInfo;
    void* ContinuanceToken;
    const void* AccountFeatureRestrictedInfo;
    void* SelectedAccountId;
};

using AuthCallback = void (*)(const AuthLoginCallbackInfo*);

// EOS_Auth_CancelLogin is asynchronous: options carry only the API version,
// and the completion info is the result plus the caller's client data.
struct CancelLoginOptions {
    std::int32_t ApiVersion;
};

struct CancelLoginCallbackInfo {
    std::int32_t ResultCode;
    void* ClientData;
};

using CancelLoginCallback = void (*)(const CancelLoginCallbackInfo*);

struct CopyUserAuthTokenOptions {
    std::int32_t ApiVersion;
};

struct AuthToken {
    std::int32_t ApiVersion;
    const char* App;
    const char* ClientId;
    void* AccountId;
    const char* AccessToken;
    double ExpiresIn;
    const char* ExpiresAt;
    std::int32_t AuthType;
    const char* RefreshToken;
    double RefreshExpiresIn;
    const char* RefreshExpiresAt;
};

inline constexpr std::int32_t kAuthTokenApiLatest = 2;

// EOS id handles are opaque pointers. Null is never a valid product user or
// Epic account id, even though every non-null stand-in handle is accepted.
inline bool valid_id_handle(const void* value) { return value != nullptr; }

}  // namespace e1
