#include "abi/anticheat_notifications.hpp"

#include <cstdio>

namespace {

void callback(const void*) {}

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::printf("  FAIL: %s\n", what);
    ++failures;
}

}  // namespace

int main() {
    using Registry = eos_ac::NotificationRegistry<decltype(&callback)>;
    Registry registry;
    int first_data = 0;
    int second_data = 0;
    const std::uint64_t first = registry.add(callback, &first_data);
    const std::uint64_t second = registry.add(callback, &second_data);
    check(first != 0 && second != 0 && first != second,
          "registrations receive distinct nonzero ids");
    check(!registry.remove(first + second + 1), "unknown id is not removed");
    check(registry.remove(first), "the requested registration is removed");
    check(!registry.remove(first), "a removed id cannot remove another handler");

    Registry::Entry entries[Registry::kCapacity] = {};
    registry.copy(entries);
    int active = 0;
    for (const Registry::Entry& entry : entries) {
        if (entry.id == 0) continue;
        ++active;
        check(entry.id == second && entry.client_data == &second_data,
              "the surviving handler keeps its id and client data");
    }
    check(active == 1, "exactly one handler survives");
    check(registry.add(nullptr, nullptr) == 0, "null callback is refused");

    Registry full;
    for (std::size_t i = 0; i < Registry::kCapacity; ++i) {
        check(full.add(callback, nullptr) != 0, "registry accepts its capacity");
    }
    check(full.add(callback, nullptr) == 0, "a full registry refuses new work");

    if (failures != 0) return 1;
    std::printf("[ok] anticheat_notifications\n");
    return 0;
}
