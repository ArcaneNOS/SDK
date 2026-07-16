#include <Windows.h>

#include <cstddef>
#include <cstdint>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/diagnostics/crash_diagnostics.hpp>

#include "agent_runtime.hpp"

namespace {

HMODULE agent_module = nullptr;

} // namespace

extern "C" __declspec(dllexport) int __cdecl arcane_agent_start(HMODULE module) {
    HMODULE resolved_module = module != nullptr ? module : agent_module;
    (void)arcane::diagnostics::initialize_crash_diagnostics(
        resolved_module,
        "agent",
        arcane::contracts::sha256_hex.data());
    return arcane::agent::runtime().start(resolved_module) ? 1 : 0;
}
extern "C" __declspec(dllexport) void __cdecl arcane_agent_stop() {
    arcane::agent::runtime().stop();
}

extern "C" __declspec(dllexport) int __cdecl arcane_agent_emit_packet(
    int sent,
    const char* data,
    std::uint32_t size) {
    return arcane::agent::runtime().emit_packet(sent != 0, data, size) ? 1 : 0;
}

extern "C" __declspec(dllexport) int __cdecl arcane_agent_emit_native_action(
    std::uint16_t feature,
    std::uint32_t action,
    std::uint32_t argument) {
    return arcane::agent::runtime().emit_native_action(
        static_cast<arcane::ipc::feature_id>(feature), action, argument) ? 1 : 0;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        agent_module = module;
        ::DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
