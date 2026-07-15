#include "login_attestation.hpp"

#include <Windows.h>
#include <bcrypt.h>
#include <intrin.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

namespace arcane::agent {
namespace {

constexpr std::string_view attestation_scheme = "arcane-nos0577-v1";
constexpr std::string_view machine_scheme = "arcane-machine-v1";
constexpr std::string_view secret_environment_variable = "ARCANE_NOS0577_SECRET";
constexpr char unit_separator = '\x1f';
constexpr std::size_t maximum_secret_size = 512;
constexpr std::size_t maximum_message_size = 4352;

constexpr std::array<std::uint8_t, 47> obfuscated_default_secret{
    0x95, 0xE1, 0xCD, 0x24, 0x0E, 0x5A, 0xF7, 0x9F, 0xE3, 0xD8, 0x76, 0x28,
    0x0F, 0xE0, 0xDF, 0xE8, 0xD0, 0x37, 0x7B, 0x46, 0xA4, 0x8E, 0xFE, 0xC8,
    0x13, 0x75, 0x1B, 0xA9, 0x8D, 0xF1, 0x8F, 0x0A, 0x71, 0x50, 0xBC, 0x80,
    0xF4, 0x72, 0x08, 0x7E, 0x58, 0xAA, 0x92, 0xD8, 0x75, 0x1A, 0x77,
};

class bcrypt_algorithm final {
public:
    bcrypt_algorithm() noexcept = default;
    ~bcrypt_algorithm() noexcept {
        if (handle_ != nullptr) {
            (void)::BCryptCloseAlgorithmProvider(handle_, 0);
        }
    }

    bcrypt_algorithm(const bcrypt_algorithm&) = delete;
    bcrypt_algorithm& operator=(const bcrypt_algorithm&) = delete;

    [[nodiscard]] bool open_hmac_sha256() noexcept {
        return BCRYPT_SUCCESS(::BCryptOpenAlgorithmProvider(
            &handle_, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG));
    }

    [[nodiscard]] BCRYPT_ALG_HANDLE get() const noexcept { return handle_; }

private:
    BCRYPT_ALG_HANDLE handle_ = nullptr;
};

class bcrypt_hash final {
public:
    bcrypt_hash() noexcept = default;
    ~bcrypt_hash() noexcept {
        if (handle_ != nullptr) {
            (void)::BCryptDestroyHash(handle_);
        }
    }

    bcrypt_hash(const bcrypt_hash&) = delete;
    bcrypt_hash& operator=(const bcrypt_hash&) = delete;

    [[nodiscard]] BCRYPT_HASH_HANDLE* address() noexcept { return &handle_; }
    [[nodiscard]] BCRYPT_HASH_HANDLE get() const noexcept { return handle_; }

private:
    BCRYPT_HASH_HANDLE handle_ = nullptr;
};

class secure_heap_buffer final {
public:
    explicit secure_heap_buffer(std::size_t size) noexcept : size_(size) {
        if (size_ != 0) {
            data_ = static_cast<std::uint8_t*>(
                ::HeapAlloc(::GetProcessHeap(), HEAP_ZERO_MEMORY, size_));
        }
    }

    ~secure_heap_buffer() noexcept {
        if (data_ != nullptr) {
            ::SecureZeroMemory(data_, size_);
            (void)::HeapFree(::GetProcessHeap(), 0, data_);
        }
    }

    secure_heap_buffer(const secure_heap_buffer&) = delete;
    secure_heap_buffer& operator=(const secure_heap_buffer&) = delete;

    [[nodiscard]] std::uint8_t* data() noexcept { return data_; }
    [[nodiscard]] bool valid() const noexcept { return size_ == 0 || data_ != nullptr; }

private:
    std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
};

template <std::size_t Capacity>
[[nodiscard]] bool append(
    std::array<char, Capacity>& destination,
    std::size_t& size,
    std::string_view value) noexcept {
    if (value.size() > destination.size() - size) {
        return false;
    }
    std::copy(value.begin(), value.end(), destination.begin() + size);
    size += value.size();
    return true;
}

template <std::size_t Capacity>
[[nodiscard]] bool append_byte(
    std::array<char, Capacity>& destination,
    std::size_t& size,
    char value) noexcept {
    if (size == destination.size()) {
        return false;
    }
    destination[size++] = value;
    return true;
}

[[nodiscard]] constexpr bool is_hex(char value) noexcept {
    return (value >= '0' && value <= '9') ||
        (value >= 'a' && value <= 'f') ||
        (value >= 'A' && value <= 'F');
}

template <std::size_t OutputSize>
void encode_lower_hex(
    std::span<const std::uint8_t> input,
    std::array<char, OutputSize>& output) noexcept {
    constexpr std::string_view digits = "0123456789abcdef";
    std::size_t cursor = 0;
    for (std::uint8_t value : input) {
        output[cursor++] = digits[value >> 4U];
        output[cursor++] = digits[value & 0x0FU];
    }
    output[cursor] = '\0';
}

[[nodiscard]] bool hmac_sha256(
    std::string_view secret,
    std::span<const char> message,
    std::array<std::uint8_t, 32>& output) noexcept {
    if (secret.empty() ||
        secret.size() > std::numeric_limits<ULONG>::max() ||
        message.size() > std::numeric_limits<ULONG>::max()) {
        return false;
    }

    bcrypt_algorithm algorithm;
    if (!algorithm.open_hmac_sha256()) {
        return false;
    }

    DWORD object_size = 0;
    DWORD copied = 0;
    if (!BCRYPT_SUCCESS(::BCryptGetProperty(
            algorithm.get(),
            BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&object_size),
            sizeof(object_size),
            &copied,
            0)) ||
        copied != sizeof(object_size) || object_size == 0) {
        return false;
    }

    secure_heap_buffer object(object_size);
    if (!object.valid()) {
        return false;
    }

    bcrypt_hash hash;
    if (!BCRYPT_SUCCESS(::BCryptCreateHash(
            algorithm.get(),
            hash.address(),
            object.data(),
            object_size,
            reinterpret_cast<PUCHAR>(const_cast<char*>(secret.data())),
            static_cast<ULONG>(secret.size()),
            0)) ||
        !BCRYPT_SUCCESS(::BCryptHashData(
            hash.get(),
            reinterpret_cast<PUCHAR>(const_cast<char*>(message.data())),
            static_cast<ULONG>(message.size()),
            0)) ||
        !BCRYPT_SUCCESS(::BCryptFinishHash(
            hash.get(), output.data(), static_cast<ULONG>(output.size()), 0))) {
        ::SecureZeroMemory(output.data(), output.size());
        return false;
    }
    return true;
}

[[nodiscard]] constexpr std::uint8_t secret_mask(std::size_t index) noexcept {
    return static_cast<std::uint8_t>(
        0x5DU ^ static_cast<std::uint8_t>((index * 37U + 0xA9U) & 0xFFU));
}

[[nodiscard]] bool load_secret(
    std::array<char, maximum_secret_size>& secret,
    std::size_t& secret_size) noexcept {
    secret_size = 0;
    const DWORD length = ::GetEnvironmentVariableA(
        secret_environment_variable.data(), secret.data(), static_cast<DWORD>(secret.size()));
    if (length != 0) {
        if (length >= secret.size()) {
            ::SecureZeroMemory(secret.data(), secret.size());
            return false;
        }
        secret_size = length;
        return true;
    }

    for (std::size_t index = 0; index < obfuscated_default_secret.size(); ++index) {
        secret[index] = static_cast<char>(obfuscated_default_secret[index] ^ secret_mask(index));
    }
    secret_size = obfuscated_default_secret.size();
    return true;
}

template <std::size_t Capacity>
void append_register(
    std::array<char, Capacity>& output,
    std::size_t& size,
    int value) noexcept {
    static_assert(sizeof(value) == 4);
    if (size + sizeof(value) <= output.size()) {
        std::memcpy(output.data() + size, &value, sizeof(value));
        size += sizeof(value);
    }
}

[[nodiscard]] std::string_view cpu_identity(
    std::array<char, 96>& output,
    std::size_t& output_size) noexcept {
    output_size = 0;
    std::array<int, 4> registers{};
    __cpuid(registers.data(), 0);
    append_register(output, output_size, registers[1]);
    append_register(output, output_size, registers[3]);
    append_register(output, output_size, registers[2]);

    __cpuid(registers.data(), 1);
    for (int value : registers) {
        append_register(output, output_size, value);
    }

    __cpuid(registers.data(), static_cast<int>(0x80000000U));
    const std::uint32_t maximum_extended = static_cast<std::uint32_t>(registers[0]);
    if (maximum_extended >= 0x80000004U) {
        for (std::uint32_t leaf = 0x80000002U; leaf <= 0x80000004U; ++leaf) {
            __cpuid(registers.data(), static_cast<int>(leaf));
            for (int value : registers) {
                append_register(output, output_size, value);
            }
        }
    }

    std::size_t begin = 0;
    while (begin < output_size &&
           (output[begin] == '\0' || output[begin] == ' ' || output[begin] == '\t' ||
            output[begin] == '\r' || output[begin] == '\n')) {
        ++begin;
    }
    while (output_size > begin &&
           (output[output_size - 1] == '\0' || output[output_size - 1] == ' ' ||
            output[output_size - 1] == '\t' || output[output_size - 1] == '\r' ||
            output[output_size - 1] == '\n')) {
        --output_size;
    }
    return std::string_view(output.data() + begin, output_size - begin);
}

[[nodiscard]] DWORD system_volume_serial() noexcept {
    std::array<wchar_t, MAX_PATH> root{};
    DWORD length = ::GetEnvironmentVariableW(
        L"SystemDrive", root.data(), static_cast<DWORD>(root.size()));
    if (length == 0 || length >= root.size()) {
        root[0] = L'C';
        root[1] = L':';
        length = 2;
    }
    if (root[length - 1] != L'\\') {
        if (length + 1 >= root.size()) {
            return 0;
        }
        root[length++] = L'\\';
        root[length] = L'\0';
    }

    DWORD serial = 0;
    if (::GetVolumeInformationW(
            root.data(), nullptr, 0, &serial, nullptr, nullptr, nullptr, 0) == FALSE) {
        return 0;
    }
    return serial;
}

[[nodiscard]] std::string_view hypervisor_identity(
    std::array<char, 15>& output,
    std::size_t& output_size) noexcept {
    output_size = 0;
    std::array<int, 4> registers{};
    __cpuid(registers.data(), 1);
    if ((static_cast<std::uint32_t>(registers[2]) & (1U << 31U)) == 0) {
        constexpr std::string_view none = "hv:none";
        std::copy(none.begin(), none.end(), output.begin());
        output_size = none.size();
        return std::string_view(output.data(), output_size);
    }

    __cpuid(registers.data(), static_cast<int>(0x40000000U));
    constexpr std::string_view prefix = "hv:";
    std::copy(prefix.begin(), prefix.end(), output.begin());
    output_size = prefix.size();
    append_register(output, output_size, registers[1]);
    append_register(output, output_size, registers[2]);
    append_register(output, output_size, registers[3]);
    while (output_size > prefix.size() &&
           (output[output_size - 1] == '\0' || output[output_size - 1] == ' ' ||
            output[output_size - 1] == '\t' || output[output_size - 1] == '\r' ||
            output[output_size - 1] == '\n')) {
        --output_size;
    }
    if (output_size == prefix.size()) {
        constexpr std::string_view none = "hv:none";
        std::copy(none.begin(), none.end(), output.begin());
        output_size = none.size();
    }
    return std::string_view(output.data(), output_size);
}

[[nodiscard]] bool compute_machine_tag(
    std::string_view secret,
    std::array<char, machine_tag_hex_size + 1>& output) noexcept {
    std::array<char, 256> components{};
    std::size_t component_size = 0;
    std::array<char, 96> cpu{};
    std::size_t cpu_size = 0;
    std::array<char, 15> hypervisor{};
    std::size_t hypervisor_size = 0;
    std::array<char, 16> number{};

    const std::string_view cpu_value = cpu_identity(cpu, cpu_size);
    const DWORD volume_serial = system_volume_serial();
    const DWORD parallelism = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    const std::string_view hypervisor_value =
        hypervisor_identity(hypervisor, hypervisor_size);

    if (!append(components, component_size, machine_scheme) ||
        !append_byte(components, component_size, unit_separator) ||
        !append(components, component_size, cpu_value) ||
        !append_byte(components, component_size, unit_separator)) {
        return false;
    }
    auto conversion = std::to_chars(number.data(), number.data() + number.size(), volume_serial);
    if (conversion.ec != std::errc{} ||
        !append(components, component_size,
            std::string_view(number.data(), static_cast<std::size_t>(conversion.ptr - number.data()))) ||
        !append_byte(components, component_size, unit_separator)) {
        return false;
    }
    conversion = std::to_chars(number.data(), number.data() + number.size(), parallelism);
    if (conversion.ec != std::errc{} ||
        !append(components, component_size,
            std::string_view(number.data(), static_cast<std::size_t>(conversion.ptr - number.data()))) ||
        !append_byte(components, component_size, unit_separator) ||
        !append(components, component_size, hypervisor_value)) {
        return false;
    }

    std::array<std::uint8_t, 32> digest{};
    const bool success = hmac_sha256(
        secret,
        std::span<const char>(components.data(), component_size),
        digest);
    if (success) {
        encode_lower_hex(
            std::span<const std::uint8_t>(digest.data(), machine_tag_hex_size / 2), output);
    }
    ::SecureZeroMemory(components.data(), components.size());
    ::SecureZeroMemory(digest.data(), digest.size());
    return success;
}

} // namespace

bool login_attestation::compute_proof(
    const std::array<std::string_view, login_field_count>& fields,
    std::string_view machine_tag,
    std::string_view secret,
    std::array<char, attestation_proof_hex_size + 1>& output) noexcept {
    output = {};
    if (machine_tag.size() != machine_tag_hex_size || secret.empty() ||
        !std::all_of(machine_tag.begin(), machine_tag.end(), is_hex)) {
        return false;
    }

    std::array<char, maximum_message_size> message{};
    std::size_t message_size = 0;
    if (!append(message, message_size, attestation_scheme) ||
        !append_byte(message, message_size, unit_separator) ||
        !append(message, message_size, machine_tag)) {
        return false;
    }
    for (std::string_view field : fields) {
        if (!append_byte(message, message_size, unit_separator) ||
            !append(message, message_size, field)) {
            ::SecureZeroMemory(message.data(), message.size());
            return false;
        }
    }

    std::array<std::uint8_t, 32> digest{};
    const bool success = hmac_sha256(
        secret,
        std::span<const char>(message.data(), message_size),
        digest);
    if (success) {
        encode_lower_hex(
            std::span<const std::uint8_t>(digest.data(), attestation_proof_hex_size / 2), output);
    }
    ::SecureZeroMemory(message.data(), message.size());
    ::SecureZeroMemory(digest.data(), digest.size());
    return success;
}

bool login_attestation::create_packed(
    const std::array<std::string_view, login_field_count>& fields,
    std::array<char, packed_attestation_hex_size + 1>& output) noexcept {
    output = {};
    std::array<char, maximum_secret_size> secret{};
    std::size_t secret_size = 0;
    if (!load_secret(secret, secret_size)) {
        return false;
    }

    std::array<char, machine_tag_hex_size + 1> machine_tag{};
    std::array<char, attestation_proof_hex_size + 1> proof{};
    const std::string_view secret_view(secret.data(), secret_size);
    const bool success = compute_machine_tag(secret_view, machine_tag) &&
        compute_proof(
            fields,
            std::string_view(machine_tag.data(), machine_tag_hex_size),
            secret_view,
            proof);
    if (success) {
        std::copy_n(machine_tag.begin(), machine_tag_hex_size, output.begin());
        std::copy_n(
            proof.begin(), attestation_proof_hex_size, output.begin() + machine_tag_hex_size);
        output[packed_attestation_hex_size] = '\0';
    }

    ::SecureZeroMemory(secret.data(), secret.size());
    ::SecureZeroMemory(machine_tag.data(), machine_tag.size());
    ::SecureZeroMemory(proof.data(), proof.size());
    return success;
}

} // namespace arcane::agent
