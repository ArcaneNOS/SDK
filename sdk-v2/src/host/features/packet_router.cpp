#include "packet_router.hpp"

#include <array>

namespace arcane::host {
namespace {

struct route_entry final {
    std::string_view header;
    ipc::feature_id feature;
};

constexpr std::array routes{
    route_entry{"cqst", ipc::feature_id::community_quests},
    route_entry{"arc_tmr", ipc::feature_id::status_timers},
    route_entry{"arc_spset", ipc::feature_id::specialist_build_sets},
    route_entry{"gest", ipc::feature_id::gold_eater},
    route_entry{"geres", ipc::feature_id::gold_eater},
    route_entry{"gefin", ipc::feature_id::gold_eater},
    route_entry{"ark_boss", ipc::feature_id::map_boss},
    route_entry{"mapout", ipc::feature_id::map_boss},
    route_entry{"rbxdrop", ipc::feature_id::raid_box_drop},
    route_entry{"ftpt", ipc::feature_id::ftpt_gauge},
    route_entry{"arc_tblk", ipc::feature_id::space_target_block},
    route_entry{"arc_gtalk", ipc::feature_id::guard_talk},
    route_entry{"ark_ico", ipc::feature_id::role_rank_icons},
    route_entry{"NoS0577", ipc::feature_id::login_authorization},
    route_entry{"serv", ipc::feature_id::connection_state},
    route_entry{"c_info", ipc::feature_id::character_customization},
    route_entry{"at", ipc::feature_id::minimap_layout},
};

} // namespace

std::string_view packet_router::header(std::string_view packet) noexcept {
    const std::size_t first = packet.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t end = packet.find_first_of(" \t\r\n\0", first);
    return packet.substr(first, end == std::string_view::npos ? packet.size() - first : end - first);
}

ipc::feature_id packet_router::route(std::string_view packet) const noexcept {
    const std::string_view packet_header = header(packet);
    for (const route_entry& entry : routes) {
        if (entry.header == packet_header) {
            return entry.feature;
        }
    }
    return ipc::feature_id::packet_bridge;
}

} // namespace arcane::host
