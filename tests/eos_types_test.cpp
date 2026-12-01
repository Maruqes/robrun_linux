#include "abi/eos_types.hpp"

#include <cstddef>
#include <cstdio>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::printf("  FAIL: %s\n", what);
    ++failures;
}

}  // namespace

int main() {
    using namespace e1;
    check(sizeof(LoginOptions) == 24, "EOS_Connect_LoginOptions is 24 bytes");
    check(offsetof(LoginOptions, Credentials) == 8, "connect credentials offset");
    check(sizeof(LoginCallbackInfo) == 32, "connect callback info is 32 bytes");
    check(offsetof(LoginCallbackInfo, ContinuanceToken) == 24,
          "connect continuance token offset");

    check(sizeof(AuthLoginOptions) == 24, "EOS_Auth_LoginOptions is 24 bytes");
    check(offsetof(AuthLoginOptions, ScopeFlags) == 16, "auth scope flags offset");
    check(sizeof(AuthLoginCallbackInfo) == 56, "auth callback info is 56 bytes");
    check(offsetof(AuthLoginCallbackInfo, SelectedAccountId) == 48,
          "selected account id offset");

    check(sizeof(CopyUserAuthTokenOptions) == 4, "copy-token options is 4 bytes");
    check(sizeof(CancelLoginOptions) == 4, "cancel-login options is 4 bytes");
    check(sizeof(CancelLoginCallbackInfo) == 16, "cancel-login callback info is 16 bytes");
    check(offsetof(CancelLoginCallbackInfo, ClientData) == 8,
          "cancel-login client data offset");
    check(sizeof(AuthToken) == 88, "EOS_Auth_Token is 88 bytes");
    check(offsetof(AuthToken, ApiVersion) == 0, "token api version offset");
    check(offsetof(AuthToken, App) == 8, "token app offset");
    check(offsetof(AuthToken, AccountId) == 24, "token account id offset");
    check(offsetof(AuthToken, ExpiresIn) == 40, "token access expiry offset");
    check(offsetof(AuthToken, AuthType) == 56, "token auth type offset");
    check(offsetof(AuthToken, RefreshToken) == 64, "token refresh token offset");
    check(offsetof(AuthToken, RefreshExpiresIn) == 72,
          "token refresh expiry offset");
    check(offsetof(AuthToken, RefreshExpiresAt) == 80,
          "token refresh expiry string offset");
    check(kAuthTokenApiLatest == 2, "EOS 1.20.0.3 token API version is 2");
    check(!valid_id_handle(nullptr), "a null EOS id handle is invalid");
    int id = 0;
    check(valid_id_handle(&id), "a non-null EOS id handle is valid");

    if (failures != 0) return 1;
    std::printf("[ok] eos_types\n");
    return 0;
}
