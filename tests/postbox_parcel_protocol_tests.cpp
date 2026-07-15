#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

#include "postbox_parcel_protocol.hpp"

namespace {

void require(bool value, const char* message) {
    if (!value) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void expect_update(
    std::string_view packet,
    arcane::agent::parcel_update_kind kind,
    std::uint8_t slot) {
    arcane::agent::parcel_update update{};
    require(arcane::agent::parse_parcel_update(packet, update),
        "valid parcel update was rejected");
    require(update.kind == kind, "parcel update kind mismatch");
    require(update.slot == slot, "parcel update slot mismatch");
}

} // namespace

int main() {
    using arcane::agent::parcel_update_kind;
    expect_update(
        "parcel 1 1 0 2 0 2607151200 Sender 1363 1 0",
        parcel_update_kind::present,
        0);
    expect_update("parcel 1 1 49 2 0 x", parcel_update_kind::present, 49);
    expect_update("parcel 2 1 17", parcel_update_kind::removed, 17);
    expect_update("parcel 7 1 31", parcel_update_kind::removed, 31);

    arcane::agent::parcel_update update{};
    require(!arcane::agent::parse_parcel_update("parcel 5 1 4", update),
        "inventory-full parcel response was treated as removal");
    require(!arcane::agent::parse_parcel_update("parcel 7 2 4", update),
        "sent-list parcel was treated as received-list removal");
    require(!arcane::agent::parse_parcel_update("parcel 7 1 50", update),
        "out-of-range parcel slot was accepted");
    require(!arcane::agent::parse_parcel_update("post 2 1 3", update),
        "note packet was treated as parcel update");

    std::array<char, 16> packet{};
    std::size_t size = 0;
    require(arcane::agent::format_parcel_delete_packet(0, packet, size),
        "slot-zero delete packet was rejected");
    require(std::string_view(packet.data(), size) == "pcl 5 0",
        "slot-zero delete packet mismatch");
    require(arcane::agent::format_parcel_delete_packet(49, packet, size),
        "slot-49 delete packet was rejected");
    require(std::string_view(packet.data(), size) == "pcl 5 49",
        "slot-49 delete packet mismatch");
    require(!arcane::agent::format_parcel_delete_packet(50, packet, size),
        "out-of-range delete packet was formatted");

    std::cout << "FOCUSED_POSTBOX_PROTOCOL=PASS\n";
    return 0;
}
