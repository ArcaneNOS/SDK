#include <Windows.h>

#include <array>
#include <cwchar>

namespace {

using splash_function = void(__cdecl*)();
using agent_start_function = int(__cdecl*)(HMODULE);

HMODULE loader_module = nullptr;
HMODULE stock_module = nullptr;
HMODULE agent_module = nullptr;
splash_function stock_show = nullptr;
splash_function stock_free = nullptr;
agent_start_function agent_start = nullptr;
INIT_ONCE initialization = INIT_ONCE_STATIC_INIT;

bool sibling_path(const wchar_t* name, std::array<wchar_t, MAX_PATH>& output) noexcept {
    const DWORD length = ::GetModuleFileNameW(loader_module, output.data(), static_cast<DWORD>(output.size()));
    if (length == 0 || length >= output.size()) {
        return false;
    }
    wchar_t* separator = std::wcsrchr(output.data(), L'\\');
    if (separator == nullptr) {
        return false;
    }
    *(separator + 1) = L'\0';
    const std::size_t used = std::wcslen(output.data());
    const std::size_t required = std::wcslen(name);
    if (used + required + 1 > output.size()) {
        return false;
    }
    std::wmemcpy(output.data() + used, name, required + 1);
    return true;
}
BOOL CALLBACK initialize_modules(PINIT_ONCE, PVOID, PVOID*) noexcept {
    std::array<wchar_t, MAX_PATH> path{};
    if (sibling_path(L"arcane_sdk_dll.dll", path)) {
        agent_module = ::LoadLibraryW(path.data());
        if (agent_module != nullptr) {
            agent_start = reinterpret_cast<agent_start_function>(
                ::GetProcAddress(agent_module, "arcane_agent_start"));
        }
    }

    if (sibling_path(L"EWSF.stock", path)) {
        stock_module = ::LoadLibraryW(path.data());
        if (stock_module != nullptr) {
            stock_show = reinterpret_cast<splash_function>(
                ::GetProcAddress(stock_module, "ShowNostaleSplash"));
            stock_free = reinterpret_cast<splash_function>(
                ::GetProcAddress(stock_module, "FreeNostaleSplash"));
        }
    }
    return TRUE;
}

void ensure_initialized() noexcept {
    ::InitOnceExecuteOnce(&initialization, initialize_modules, nullptr, nullptr);
}

void show_impl() noexcept {
    ensure_initialized();
    if (agent_start != nullptr) {
        agent_start(agent_module);
    }
    if (stock_show != nullptr) {
        stock_show();
    }
}

void free_impl() noexcept {
    ensure_initialized();
    if (agent_start != nullptr) {
        agent_start(agent_module);
    }
    if (stock_free != nullptr) {
        stock_free();
    }
}

} // namespace

extern "C" __declspec(dllexport, naked) void ShowNostaleSplash() {
    __asm {
        pushad
        pushfd
        call show_impl
        popfd
        popad
        ret
    }
}

extern "C" __declspec(dllexport, naked) void FreeNostaleSplash() {
    __asm {
        pushad
        pushfd
        call free_impl
        popfd
        popad
        xor eax, eax
        ret
    }
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        loader_module = module;
        ::DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
