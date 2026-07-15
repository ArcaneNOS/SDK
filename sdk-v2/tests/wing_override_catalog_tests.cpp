#include <cstdint>
#include <cstdio>
#include <limits>

#include "wing_override_hook.hpp"

int main() {
    using arcane::agent::resolve_additional_wing;
    constexpr std::int32_t missing = std::numeric_limits<std::int32_t>::min();
    if (resolve_additional_wing(101, 1) != 7000 ||
        resolve_additional_wing(101, 10) != 7004 ||
        resolve_additional_wing(101, 15) != 7009 ||
        resolve_additional_wing(101, 20) != 7009 ||
        resolve_additional_wing(101, 0) != missing ||
        resolve_additional_wing(101, 21) != missing ||
        resolve_additional_wing(100, 10) != missing) {
        std::puts("wing override catalog mismatch");
        return 1;
    }
    std::puts("FOCUSED_WING_OVERRIDE=PASS");
    return 0;
}
