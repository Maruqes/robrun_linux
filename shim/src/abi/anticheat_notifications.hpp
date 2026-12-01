#pragma once

#include <cstddef>
#include <cstdint>

namespace eos_ac {

// EOS permits more than one notification registration. The Windows wrapper
// serializes access; this pure registry owns id allocation and removal.
template <typename Callback>
class NotificationRegistry {
public:
    static constexpr std::size_t kCapacity = 16;

    struct Entry {
        std::uint64_t id = 0;
        Callback callback = nullptr;
        void* client_data = nullptr;
    };

    std::uint64_t add(Callback callback, void* client_data) {
        if (callback == nullptr) return 0;
        for (Entry& entry : entries_) {
            if (entry.id != 0) continue;
            if (next_id_ == 0) ++next_id_;
            entry.id = next_id_++;
            entry.callback = callback;
            entry.client_data = client_data;
            return entry.id;
        }
        return 0;
    }

    bool remove(std::uint64_t id) {
        for (Entry& entry : entries_) {
            if (entry.id != id) continue;
            entry = Entry{};
            return true;
        }
        return false;
    }

    void copy(Entry (&out)[kCapacity]) const {
        for (std::size_t i = 0; i < kCapacity; ++i) out[i] = entries_[i];
    }

private:
    Entry entries_[kCapacity] = {};
    std::uint64_t next_id_ = 2;
};

}  // namespace eos_ac
