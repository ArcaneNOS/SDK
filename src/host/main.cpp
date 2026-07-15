#include <Windows.h>

#include <utility>

#include "command_line.hpp"
#include "host_configuration.hpp"
#include "host_runtime.hpp"

int wmain(int argc, wchar_t** argv) {
    try {
        auto options = arcane::host::parse_command_line(argc, argv);
        if (!options) {
            return static_cast<int>(ERROR_INVALID_PARAMETER);
        }
        arcane::host::host_configuration configuration;
        if (!arcane::host::host_configuration::load_or_default(
                options->config_path,
                configuration)) {
            return static_cast<int>(ERROR_BAD_CONFIGURATION);
        }
        arcane::host::host_runtime runtime(std::move(*options), configuration);
        return static_cast<int>(runtime.run());
    } catch (...) {
        return static_cast<int>(ERROR_UNHANDLED_EXCEPTION);
    }
}
