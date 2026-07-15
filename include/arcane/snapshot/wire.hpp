#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include <arcane/ipc/protocol.hpp>

namespace arcane::snapshot::wire {

inline constexpr std::size_t maximum_entries = 256;
inline constexpr std::uint16_t batch_begin = 0x0001U;
inline constexpr std::uint16_t batch_end = 0x0002U;

#pragma pack(push, 1)
struct batch_header final {
    std::uint64_t revision = 0;
    std::uint16_t offset = 0;
    std::uint16_t entry_count = 0;
    std::uint16_t total_count = 0;
    std::uint16_t flags = 0;
};

struct target_block_entry final {
    std::int32_t visual_type = 0;
    std::int32_t entity_id = 0;
};

struct guard_talk_entry final {
    std::int32_t entity_id = 0;
};

struct rank_icon_entry final {
    std::int32_t character_id = 0;
    std::uint16_t image_id = 0;
};
#pragma pack(pop)

static_assert(sizeof(batch_header) == 16);
static_assert(sizeof(target_block_entry) == 8);
static_assert(sizeof(guard_talk_entry) == 4);
static_assert(sizeof(rank_icon_entry) == 6);
static_assert(std::is_trivially_copyable_v<batch_header>);
static_assert(std::is_trivially_copyable_v<target_block_entry>);
static_assert(std::is_trivially_copyable_v<guard_talk_entry>);
static_assert(std::is_trivially_copyable_v<rank_icon_entry>);
static_assert(sizeof(batch_header) + sizeof(target_block_entry) <= ipc::max_payload_size);

} // namespace arcane::snapshot::wire
