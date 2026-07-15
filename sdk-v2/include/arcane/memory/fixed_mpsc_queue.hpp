#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace arcane::memory {

// Fixed-capacity, allocation-free multi-producer/single-consumer queue.
// Producers never wait: a full queue increments the drop counter and returns false.
template <typename T, std::size_t Capacity>
class fixed_mpsc_queue final {
    static_assert(Capacity > 1);
    static_assert(std::is_trivially_copyable_v<T>);

    struct alignas(64) slot final {
        volatile LONG ready = 0;
        T value{};
    };

public:
    fixed_mpsc_queue() noexcept = default;
    fixed_mpsc_queue(const fixed_mpsc_queue&) = delete;
    fixed_mpsc_queue& operator=(const fixed_mpsc_queue&) = delete;

    [[nodiscard]] bool try_push(const T& value) noexcept {
        LONG ticket = 0;
        for (;;) {
            const LONG write = load(write_ticket_);
            const LONG read = load(read_ticket_);
            const auto used = static_cast<std::uint32_t>(write) - static_cast<std::uint32_t>(read);
            if (used >= Capacity) {
                ::InterlockedIncrement(&dropped_);
                return false;
            }
            if (::InterlockedCompareExchange(&write_ticket_, write + 1, write) == write) {
                ticket = write;
                break;
            }
        }

        slot& target = slots_[static_cast<std::uint32_t>(ticket) % Capacity];
        target.value = value;
        ::InterlockedExchange(&target.ready, 1);
        return true;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept {
        const LONG ticket = load(read_ticket_);
        slot& source = slots_[static_cast<std::uint32_t>(ticket) % Capacity];
        if (load(source.ready) == 0) {
            return false;
        }

        value = source.value;
        ::InterlockedExchange(&source.ready, 0);
        ::InterlockedExchange(&read_ticket_, ticket + 1);
        return true;
    }

    [[nodiscard]] std::uint32_t dropped() const noexcept {
        return static_cast<std::uint32_t>(load(dropped_));
    }

private:
    static LONG load(const volatile LONG& value) noexcept {
        return ::InterlockedCompareExchange(const_cast<volatile LONG*>(&value), 0, 0);
    }

    std::array<slot, Capacity> slots_{};
    alignas(64) volatile LONG write_ticket_ = 0;
    alignas(64) volatile LONG read_ticket_ = 0;
    alignas(64) volatile LONG dropped_ = 0;
};

} // namespace arcane::memory
