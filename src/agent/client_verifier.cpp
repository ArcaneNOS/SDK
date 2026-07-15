#include "client_verifier.hpp"

#include <bcrypt.h>

#include <array>
#include <cwchar>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/memory/unique_handle.hpp>

namespace arcane::agent {
namespace {

class algorithm_handle final {
public:
    ~algorithm_handle() noexcept {
        if (value != nullptr) {
            ::BCryptCloseAlgorithmProvider(value, 0);
        }
    }
    BCRYPT_ALG_HANDLE value = nullptr;
};

class hash_handle final {
public:
    ~hash_handle() noexcept {
        if (value != nullptr) {
            ::BCryptDestroyHash(value);
        }
    }
    BCRYPT_HASH_HANDLE value = nullptr;
};

bool parse_expected_hash(std::array<std::byte, 32>& output) noexcept {
    constexpr auto text = contracts::sha256_hex;
    if (text.size() != output.size() * 2) {
        return false;
    }
    auto nibble = [](char value) noexcept -> int {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        return -1;
    };
    for (std::size_t index = 0; index < output.size(); ++index) {
        const int high = nibble(text[index * 2]);
        const int low = nibble(text[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        output[index] = static_cast<std::byte>((high << 4) | low);
    }
    return true;
}

bool hash_file(HANDLE file, std::array<std::byte, 32>& output) noexcept {
    algorithm_handle algorithm;
    if (::BCryptOpenAlgorithmProvider(&algorithm.value, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
        return false;
    }

    DWORD object_length = 0;
    DWORD copied = 0;
    if (::BCryptGetProperty(
            algorithm.value,
            BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&object_length),
            sizeof(object_length),
            &copied,
            0) < 0 || object_length == 0) {
        return false;
    }

    auto* object = static_cast<PUCHAR>(::HeapAlloc(::GetProcessHeap(), HEAP_ZERO_MEMORY, object_length));
    if (object == nullptr) {
        return false;
    }

    hash_handle hash;
    const NTSTATUS create_status = ::BCryptCreateHash(
        algorithm.value, &hash.value, object, object_length, nullptr, 0, 0);
    if (create_status < 0) {
        ::HeapFree(::GetProcessHeap(), 0, object);
        return false;
    }

    std::array<UCHAR, 64 * 1024> buffer{};
    bool success = true;
    for (;;) {
        DWORD read = 0;
        if (::ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) == FALSE) {
            success = false;
            break;
        }
        if (read == 0) {
            break;
        }
        if (::BCryptHashData(hash.value, buffer.data(), read, 0) < 0) {
            success = false;
            break;
        }
    }
    if (success && ::BCryptFinishHash(
            hash.value,
            reinterpret_cast<PUCHAR>(output.data()),
            static_cast<ULONG>(output.size()),
            0) < 0) {
        success = false;
    }

    ::SecureZeroMemory(object, object_length);
    ::HeapFree(::GetProcessHeap(), 0, object);
    return success;
}

} // namespace

client_verification verify_current_client() noexcept {
    client_verification result{};
    std::array<wchar_t, MAX_PATH> path{};
    const DWORD length = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        result.error = ::GetLastError();
        return result;
    }

    const wchar_t* name = std::wcsrchr(path.data(), L'\\');
    name = name == nullptr ? path.data() : name + 1;
    if (_wcsicmp(name, L"Arcane.exe") != 0) {
        result.error = ERROR_BAD_EXE_FORMAT;
        return result;
    }

    memory::unique_handle file(::CreateFileW(
        path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!file) {
        result.error = ::GetLastError();
        return result;
    }

    LARGE_INTEGER size{};
    if (::GetFileSizeEx(file.get(), &size) == FALSE ||
        size.QuadPart != static_cast<LONGLONG>(contracts::disk_size)) {
        result.error = ERROR_FILE_INVALID;
        return result;
    }
    if (!hash_file(file.get(), result.sha256)) {
        result.error = ERROR_CRC;
        return result;
    }

    std::array<std::byte, 32> expected{};
    if (!parse_expected_hash(expected) || result.sha256 != expected) {
        result.error = ERROR_REVISION_MISMATCH;
        return result;
    }
    result.valid = true;
    return result;
}

} // namespace arcane::agent
