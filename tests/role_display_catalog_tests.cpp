#include <iostream>

#include "role_display_catalog.hpp"

int main() {
    arcane::agent::role_display_override display{};
    if (!arcane::agent::resolve_role_display(2, display) ||
        display.color != 0xFFC000FFU || display.prefix != L"[GM]") {
        return 1;
    }
    if (!arcane::agent::resolve_role_display(12, display) ||
        display.color != 0xFFFFA500U || display.prefix != L"[MOD]") {
        return 1;
    }
    if (!arcane::agent::resolve_role_display(15, display) ||
        display.color != 0xFFFF4040U || display.prefix != L"[ADM]") {
        return 1;
    }
    if (arcane::agent::resolve_role_display(42, display)) {
        return 1;
    }
    std::cout << "FOCUSED_ROLE_CATALOG=PASS\n";
    return 0;
}
