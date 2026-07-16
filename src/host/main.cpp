#include <Windows.h>

#include <exception>
#include <utility>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/diagnostics/crash_diagnostics.hpp>

#include "command_line.hpp"
#include "host_configuration.hpp"
#include "host_runtime.hpp"

int wmain(int argc, wchar_t** argv) {
    (void)arcane::diagnostics::initialize_crash_diagnostics(
        ::GetModuleHandleW(nullptr),
        "host",
        arcane::contracts::sha256_hex.data());
    try {
        arcane::diagnostics::record_crash_breadcrumb("host.command-line");
        auto options = arcane::host::parse_command_line(argc, argv);
        if (!options) {
            return static_cast<int>(ERROR_INVALID_PARAMETER);
        }
        arcane::diagnostics::record_crash_breadcrumb("host.configuration");
        arcane::host::host_configuration configuration;
        if (!arcane::host::host_configuration::load_or_default(
                options->config_path,
                configuration)) {
            return static_cast<int>(ERROR_BAD_CONFIGURATION);
        }
        arcane::diagnostics::record_crash_breadcrumb("host.runtime");
        arcane::host::host_runtime runtime(std::move(*options), configuration);
        return static_cast<int>(runtime.run());
    } catch (const std::exception& error) {
        arcane::diagnostics::record_fatal_message(error.what());
        return static_cast<int>(ERROR_UNHANDLED_EXCEPTION);
    } catch (...) {
        arcane::diagnostics::record_fatal_message("unknown C++ exception");
        return static_cast<int>(ERROR_UNHANDLED_EXCEPTION);
    }
}
