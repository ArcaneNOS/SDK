#include <cstdlib>
#include <iostream>
#include <string_view>

#include "upgrade_packet_rewriter.hpp"

namespace {

void require(bool value, const char* message) {
    if (!value) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void expect_rewrite(
    std::string_view input,
    bool enabled,
    std::string_view expected,
    bool changed = true) {
    arcane::agent::rewritten_upgrade_packet output{};
    require(
        arcane::agent::upgrade_packet_rewriter::rewrite(input, enabled, output),
        "supported upgrade packet was rejected");
    require(output.changed == changed, "unexpected changed flag");
    const std::string_view actual(output.bytes.data(), output.size);
    if (actual != expected) {
        std::cerr << "rewritten packet mismatch input=[" << input << "] expected=["
                  << expected << "] actual=[" << actual << "]\n";
        std::exit(1);
    }
}

} // namespace

int main() {
    using arcane::agent::upgrade_packet_rewriter;
    expect_rewrite("up_gr 9 1 42", true, "up_gr 9 1 42 0 0 0 1");
    expect_rewrite(
        "up_gr 43 3 7\x0B", true, "up_gr 43 3 7 0 0 0 1\x0B");
    expect_rewrite(
        "up_gr 1 0 42\x0B", false, "up_gr 1 0 42 0 0 0 0\x0B");
    expect_rewrite("up_gr 25 0 62 1 0", false, "up_gr 25 0 62 1 0 0 0");
    expect_rewrite(
        "up_gr 20 3 7 1 88 99 0 123",
        true,
        "up_gr 20 3 7 1 88 99 1 123");
    expect_rewrite(
        "up_gr 20 3 7 1 88 99 1 123",
        false,
        "up_gr 20 3 7 1 88 99 0 123");
    expect_rewrite(
        "up_gr 20 3 7 1 88 99 1 123",
        true,
        "up_gr 20 3 7 1 88 99 1 123",
        false);
    require(!upgrade_packet_rewriter::supported("up_gr 83 1 42"),
        "unsupported upgrade type was accepted");
    require(!upgrade_packet_rewriter::supported("u_s 1 2 3"),
        "unrelated packet was accepted");
    std::cout << "FOCUSED_UPGRADE_PACKET=PASS\n";
    return 0;
}
