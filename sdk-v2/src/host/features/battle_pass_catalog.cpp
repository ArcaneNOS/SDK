#include "battle_pass_catalog.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace arcane::host {
namespace {

using template_entry = std::pair<int, std::string_view>;

constexpr std::array<template_entry, 50> templates{{
    {1, "Commend other players {target} time(s)."},
    {2, "Complete {target} raid(s)."},
    {3, "Complete {target} daily quest(s)."},
    {4, "Defeat {target} monsters within your level range."},
    {5, "Complete Rainbow Battle {target} time(s)."},
    {6, "Complete Instant Battle {target} time(s)."},
    {7, "Complete Arena of Talents {target} time(s)."},
    {9, "Catch {target} fish as an Angler."},
    {13, "Cook {target} meal(s)."},
    {14, "Complete {target} minigame raid(s)."},
    {15, "Complete the Caligor Raid {target} time(s)."},
    {16, "Upgrade specialist cards or equipment {target} time(s)."},
    {17, "Craft {target} item(s)."},
    {18, "Defeat {target} player(s) in Glacernon."},
    {19, "Reach {target} reputation."},
    {20, "Stay online for {target} minute(s)."},
    {21, "Defeat {target} boss(es) on the map."},
    {22, "Reach Celestial Spire level {target}."},
    {23, "Log in {target} day(s) in a row."},
    {24, "Spend {target} gold at NPC shops."},
    {25, "Complete {target} time-space(s)."},
    {26, "Complete {target} hidden time-space(s)."},
    {27, "Complete {target} Celestial Spire level(s)."},
    {28, "Earn Combat Arena points {target} time(s)."},
    {29, "Complete {param_text} raid {target} time(s)."},
    {30, "Defeat monster {param} {target} time(s)."},
    {31, "Craft item {param} {target} time(s)."},
    {32, "Defeat monster category {param} {target} time(s)."},
    {33, "Spin the Casino Wheel in NosVille {target} time(s)."},
    {34, "Harvest item {param} {target} time(s)."},
    {35, "Complete the Mother Cuby raid within the time limit."},
    {36, "Increase pet star rating to {param}."},
    {37, "Train any pet to training level {param}."},
    {38, "Tame {target} pet(s) with star rating {param}."},
    {39, "Increase monster training for {param}."},
    {40, "Complete {target} raid(s) with minimum entry level {param}."},
    {41, "Complete {target} raid(s) with minimum champion level {param}."},
    {42, "Complete {target} time-space(s) with minimum level {param}."},
    {43, "Complete Combat Arena {target} time(s) with at least {param} points."},
    {44, "Complete Time-Space {param_text} {target} time(s)."},
    {45, "Reach character level {target}."},
    {46, "Reach champion level {target}."},
    {47, "Complete Quest {param_text}."},
    {48, "Reach phase {target} in Dodge Meteor."},
    {49, "Reach {target} action points in Bushi King Defence."},
    {50, "Complete Celestial Spire Catacombs level {param} {target} time(s)."},
    {51, "Complete Celestial Spire Catacombs level {param} within the time limit."},
    {100, "Open the Battle Pass {target} time(s)."},
    {101, "Make SP {param} one time."},
    {102, "Make {target} life-style quest(s) (Cook, Trainer, Angler)."},
}};

[[nodiscard]] std::string_view find_template(std::int16_t mission_type) noexcept {
    for (const auto& [type, value] : templates) {
        if (type == mission_type) return value;
    }
    return {};
}

[[nodiscard]] std::string_view group_name(std::int16_t group) noexcept {
    switch (group) {
        case 0: return "Daily";
        case 1: return "Weekly";
        case 2: return "Seasonal";
        default: return "Unknown";
    }
}

[[nodiscard]] std::int32_t effective_parameter_value(
    const battle_pass_mission& mission) noexcept {
    if (mission.mission_type == 101 &&
        (mission.select_id == 110 || mission.parameter_value == 2060)) {
        return 3;
    }
    if (mission.mission_type == 101 &&
        (mission.select_id == 205 || mission.parameter_value == 2100)) {
        return 4;
    }
    return mission.parameter_value;
}

[[nodiscard]] std::string_view effective_parameter_text(
    const battle_pass_mission& mission) noexcept {
    if (!mission.parameter_text.view().empty()) {
        return mission.parameter_text.view();
    }
    if (mission.mission_type == 29 && mission.parameter_value == 23) return "Zenas";
    if (mission.mission_type == 29 && mission.parameter_value == 24) return "Erenia";
    if (mission.mission_type == 47 &&
        (mission.select_id == 107 || mission.parameter_value == 3331)) {
        return "Eri Windspear and Rect Lat's Choice";
    }
    if (mission.mission_type == 47 &&
        (mission.select_id == 206 || mission.parameter_value == 5513)) {
        return "The Burning Sword";
    }
    if (mission.mission_type == 47 &&
        (mission.select_id == 306 || mission.parameter_value == 6072)) {
        return "Angels vs. Demons 27";
    }
    if (mission.mission_type == 101 &&
        (mission.select_id == 110 || mission.parameter_value == 3 ||
         mission.parameter_value == 2060)) {
        return "3";
    }
    if (mission.mission_type == 101 &&
        (mission.select_id == 205 || mission.parameter_value == 4 ||
         mission.parameter_value == 2100)) {
        return "4";
    }
    return {};
}

void append_token(
    std::string& output,
    std::string_view token,
    const battle_pass_mission& mission) {
    if (token == "{type}") output += std::to_string(mission.mission_type);
    else if (token == "{group}") output += group_name(mission.mission_group);
    else if (token == "{current}") output += std::to_string(mission.current);
    else if (token == "{target}") output += std::to_string(mission.target);
    else if (token == "{param}") {
        output += std::to_string(effective_parameter_value(mission));
    } else if (token == "{raw_status}") output += std::to_string(mission.raw_status);
    else if (token == "{param_text}") output += effective_parameter_text(mission);
    else output += token;
}

} // namespace

std::string render_battle_pass_description(const battle_pass_mission& mission) {
    const std::string_view source = find_template(mission.mission_type);
    if (source.empty()) return {};

    std::string output;
    output.reserve(source.size() + 64U);
    std::size_t cursor = 0;
    while (cursor < source.size()) {
        const std::size_t begin = source.find('{', cursor);
        if (begin == std::string_view::npos) {
            output.append(source.substr(cursor));
            break;
        }
        output.append(source.substr(cursor, begin - cursor));
        const std::size_t end = source.find('}', begin);
        if (end == std::string_view::npos) {
            output.append(source.substr(begin));
            break;
        }
        append_token(output, source.substr(begin, end - begin + 1U), mission);
        cursor = end + 1U;
    }
    return output;
}

} // namespace arcane::host
