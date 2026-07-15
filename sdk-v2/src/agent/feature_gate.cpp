#include "feature_gate.hpp"

#include <Windows.h>

#include <cstddef>
#include <cstdint>

namespace arcane::agent {
namespace {

alignas(64) volatile LONG low_feature_bits = 0;
alignas(64) volatile LONG high_feature_bits = 0;
alignas(64) volatile LONG low_blocked_bits = 0;
alignas(64) volatile LONG high_blocked_bits = 0;

struct feature_bit final {
    volatile LONG* word = nullptr;
    LONG mask = 0;
};

[[nodiscard]] feature_bit bit_for(ipc::feature_id feature) noexcept {
    const std::size_t value = static_cast<std::size_t>(feature);
    const std::size_t count = static_cast<std::size_t>(ipc::feature_id::count);
    if (value == 0 || value >= count) {
        return {};
    }
    const std::size_t index = value - 1;
    if (index < 32) {
        return {&low_feature_bits, static_cast<LONG>(1UL << index)};
    }
    return {&high_feature_bits, static_cast<LONG>(1UL << (index - 32))};
}

} // namespace

void reset_feature_gates() noexcept {
    ::InterlockedExchange(&low_feature_bits, 0);
    ::InterlockedExchange(&high_feature_bits, 0);
    ::InterlockedExchange(&low_blocked_bits, 0);
    ::InterlockedExchange(&high_blocked_bits, 0);
}

bool block_feature(ipc::feature_id feature) noexcept {
    const feature_bit enabled_bit = bit_for(feature);
    if (enabled_bit.word == nullptr || enabled_bit.mask == 0) {
        return false;
    }
    volatile LONG* blocked_word = enabled_bit.word == &low_feature_bits
        ? &low_blocked_bits
        : &high_blocked_bits;
    (void)::InterlockedOr(blocked_word, enabled_bit.mask);
    (void)::InterlockedAnd(enabled_bit.word, ~enabled_bit.mask);
    return true;
}

bool set_feature_enabled(ipc::feature_id feature, bool enabled) noexcept {
    const feature_bit bit = bit_for(feature);
    if (bit.word == nullptr || bit.mask == 0) {
        return false;
    }
    volatile LONG* blocked_word = bit.word == &low_feature_bits
        ? &low_blocked_bits
        : &high_blocked_bits;
    const LONG blocked = ::InterlockedCompareExchange(blocked_word, 0, 0);
    if (enabled && (blocked & bit.mask) != 0) {
        (void)::InterlockedAnd(bit.word, ~bit.mask);
        return false;
    }
    if (enabled) {
        (void)::InterlockedOr(bit.word, bit.mask);
    } else {
        (void)::InterlockedAnd(bit.word, ~bit.mask);
    }
    return true;
}

bool feature_enabled(ipc::feature_id feature) noexcept {
    const feature_bit bit = bit_for(feature);
    if (bit.word == nullptr || bit.mask == 0) {
        return false;
    }
    const LONG value = ::InterlockedCompareExchange(bit.word, 0, 0);
    return (value & bit.mask) != 0;
}

} // namespace arcane::agent
