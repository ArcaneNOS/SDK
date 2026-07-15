#include <iostream>
#include <string_view>

#include "battle_pass_catalog.hpp"

namespace {

[[nodiscard]] bool expect(bool condition, std::string_view message) {
    if (!condition) std::cerr << message << '\n';
    return condition;
}

} // namespace

int main() {
    bool passed = true;

    arcane::host::battle_pass_mission quest{};
    quest.select_id = 107;
    quest.mission_type = 47;
    quest.parameter_value = 3331;
    passed &= expect(
        arcane::host::render_battle_pass_description(quest) ==
            "Complete Quest Eri Windspear and Rect Lat's Choice.",
        "custom quest fallback must replace the stock 'none' description");

    arcane::host::battle_pass_mission daily{};
    daily.select_id = 15;
    daily.mission_type = 3;
    daily.target = 15;
    passed &= expect(
        arcane::host::render_battle_pass_description(daily) ==
            "Complete 15 daily quest(s).",
        "numeric missions must also receive a stock-row override");

    if (!passed) return 1;
    std::cout << "FOCUSED_BATTLE_PASS_CATALOG=PASS\n";
    return 0;
}
