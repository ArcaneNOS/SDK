#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace arcane::ipc {

inline constexpr std::uint32_t protocol_magic = 0x32435241U; // ARC2
inline constexpr std::uint16_t protocol_major = 1;
inline constexpr std::uint16_t protocol_minor = 0;
// Battle-pass mission lists can exceed 1 KiB once text parameters are percent
// encoded. Keep the IPC message bounded, but large enough to transport one
// complete server packet without silently dropping it in the agent bridge.
inline constexpr std::size_t max_payload_size = 4096;
inline constexpr std::size_t session_nonce_size = 32;

enum class message_type : std::uint16_t {
    handshake = 1,
    handshake_result = 2,
    event = 3,
    command = 4,
    heartbeat = 5,
    shutdown = 6,
};

enum class event_type : std::uint16_t {
    lifecycle = 1,
    packet_sent = 2,
    packet_received = 3,
    key_bind = 4,
    native_action = 5,
    health = 6,
    state_sample = 7,
};

enum class lifecycle_event : std::uint32_t {
    connection_closed = 1,
};

enum class command_type : std::uint16_t {
    set_feature_enabled = 1,
    send_packet = 2,
    apply_ui_diff = 3,
    publish_snapshot = 4,
    close_feature_ui = 5,
};

enum class feature_id : std::uint16_t {
    character_customization = 1,
    connection_state,
    map_color,
    game_file_catalog,
    battle_pass,
    community_quests,
    packet_bridge,
    raid_list,
    raid_box_drop,
    standard_info,
    character_creation,
    upgrade_timing,
    upgrade_booster,
    item_buff_slots,
    ftpt_gauge,
    companion_skill_bar,
    ancelloan_skill_bar,
    minimap_layout,
    specialist_build_sets,
    status_timers,
    map_boss,
    gold_eater,
    title_favorite,
    role_name_color,
    role_rank_icons,
    reputation_icons,
    wing_override,
    dragon_fairy,
    motion_emotes,
    space_target_block,
    guard_talk,
    quickslot_mount,
    sp_perfection_limited,
    crafting_sp_card,
    family_reward_fxp,
    transport_crypto,
    login_authorization,
    stock_safety_guards,
    discord_presence,
    rarity_text,
    resolution_options,
    armor_weapon_glow,
    fps_timing,
    postbox_bulk_delete,
    inventory_search,
    count,
};

#pragma pack(push, 1)
struct frame_header final {
    std::uint32_t magic = protocol_magic;
    std::uint16_t major = protocol_major;
    std::uint16_t minor = protocol_minor;
    message_type type{};
    std::uint16_t flags = 0;
    std::uint32_t payload_size = 0;
    std::uint64_t sequence = 0;
};

struct handshake_payload final {
    std::array<std::byte, session_nonce_size> nonce{};
    std::array<std::byte, 32> client_sha256{};
    std::uint32_t reserved = 0;
    std::uint32_t host_pid = 0;
    std::uint32_t game_pid = 0;
    std::uint32_t agent_build = 0;
    std::uint64_t capability_bits = 0;
};

struct event_payload final {
    event_type type{};
    feature_id feature{};
    std::uint32_t data_size = 0;
    std::array<std::byte, max_payload_size> data{};
};

struct command_payload final {
    command_type type{};
    feature_id feature{};
    std::uint32_t data_size = 0;
    std::array<std::byte, max_payload_size> data{};
};
#pragma pack(pop)

static_assert(std::is_trivially_copyable_v<frame_header>);
static_assert(std::is_trivially_copyable_v<handshake_payload>);
static_assert(std::is_trivially_copyable_v<event_payload>);
static_assert(std::is_trivially_copyable_v<command_payload>);
static_assert(sizeof(frame_header) == 24);
static_assert(sizeof(event_payload) == max_payload_size + 8);
static_assert(sizeof(command_payload) == max_payload_size + 8);

} // namespace arcane::ipc
