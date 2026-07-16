#include <arcane/diagnostics/crash_diagnostics.hpp>

#include <DbgHelp.h>

#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace arcane::diagnostics {
namespace {

constexpr DWORD status_heap_corruption = 0xC0000374UL;
constexpr DWORD status_stack_buffer_overrun = 0xC0000409UL;
constexpr DWORD status_fail_fast_exception = 0xC0000602UL;
constexpr DWORD status_cpp_exception = 0xE06D7363UL;
constexpr DWORD status_sdk_fatal_message = 0xE0420001UL;
constexpr std::size_t maximum_stack_candidates = 32;
constexpr std::size_t maximum_stack_slots = 256;
constexpr LONGLONG maximum_log_size = 4LL * 1024LL * 1024LL;

alignas(4) volatile LONG initialization_state = 0;
alignas(4) volatile LONG report_in_progress = 0;
alignas(4) volatile LONG breadcrumb_lock = 0;
std::array<wchar_t, MAX_PATH> crash_directory{};
std::array<wchar_t, MAX_PATH> crash_log_path{};
std::array<char, 32> component_name{};
std::array<char, 80> expected_client_hash{};
std::array<char, MAX_PATH * 3> component_path{};
std::array<char, MAX_PATH * 3> process_path{};
std::array<char, 128> last_breadcrumb{};
std::uintptr_t component_base = 0;
std::size_t component_size = 0;
std::uintptr_t client_base = 0;
std::size_t client_size = 0;
LPTOP_LEVEL_EXCEPTION_FILTER previous_exception_filter = nullptr;

struct address_description final {
    std::uintptr_t base = 0;
    std::uintptr_t offset = 0;
    MEMORY_BASIC_INFORMATION memory{};
    std::array<char, MAX_PATH * 3> module{};
};

[[nodiscard]] std::size_t bounded_length(const char* value, std::size_t capacity) noexcept {
    if (value == nullptr) {
        return 0;
    }
    std::size_t length = 0;
    while (length < capacity && value[length] != '\0') {
        ++length;
    }
    return length;
}

template <std::size_t Size>
void copy_text(std::array<char, Size>& output, const char* value) noexcept {
    output.fill('\0');
    if (value == nullptr || Size == 0) {
        return;
    }
    const std::size_t length = bounded_length(value, Size - 1);
    if (length != 0) {
        std::memcpy(output.data(), value, length);
    }
}

[[nodiscard]] bool wide_to_utf8(
    const wchar_t* value,
    char* output,
    std::size_t capacity) noexcept {
    if (value == nullptr || output == nullptr || capacity == 0) {
        return false;
    }
    output[0] = '\0';
    const int written = ::WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        value,
        -1,
        output,
        static_cast<int>(capacity),
        nullptr,
        nullptr);
    return written > 0;
}

[[nodiscard]] const char* leaf_name(const char* path) noexcept {
    if (path == nullptr) {
        return "<unknown>";
    }
    const char* leaf = path;
    for (const char* cursor = path; *cursor != '\0'; ++cursor) {
        if (*cursor == '\\' || *cursor == '/') {
            leaf = cursor + 1;
        }
    }
    return *leaf != '\0' ? leaf : "<unknown>";
}

[[nodiscard]] std::size_t image_size(HMODULE module) noexcept {
    if (module == nullptr) {
        return 0;
    }
    const auto* base = reinterpret_cast<const std::byte*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return 0;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return 0;
    }
    return nt->OptionalHeader.SizeOfImage;
}

[[nodiscard]] bool build_crash_paths(HMODULE module) noexcept {
    std::array<wchar_t, MAX_PATH> module_path{};
    const DWORD length = ::GetModuleFileNameW(
        module,
        module_path.data(),
        static_cast<DWORD>(module_path.size()));
    if (length == 0 || length >= module_path.size()) {
        return false;
    }
    wchar_t* separator = std::wcsrchr(module_path.data(), L'\\');
    if (separator == nullptr) {
        return false;
    }
    const std::size_t directory_length =
        static_cast<std::size_t>(separator + 1 - module_path.data());
    constexpr wchar_t log_name[] = L"arcane-sdk-crash.log";
    constexpr std::size_t log_name_size = sizeof(log_name) / sizeof(log_name[0]);
    if (directory_length + log_name_size > crash_log_path.size()) {
        return false;
    }
    std::wmemcpy(crash_directory.data(), module_path.data(), directory_length);
    crash_directory[directory_length] = L'\0';
    std::wmemcpy(crash_log_path.data(), module_path.data(), directory_length);
    std::wmemcpy(crash_log_path.data() + directory_length, log_name, log_name_size);
    (void)wide_to_utf8(module_path.data(), component_path.data(), component_path.size());

    std::array<wchar_t, MAX_PATH> executable_path{};
    const DWORD executable_length = ::GetModuleFileNameW(
        nullptr,
        executable_path.data(),
        static_cast<DWORD>(executable_path.size()));
    if (executable_length != 0 && executable_length < executable_path.size()) {
        (void)wide_to_utf8(executable_path.data(), process_path.data(), process_path.size());
    }
    return true;
}

void bound_existing_log() noexcept {
    HANDLE file = ::CreateFileW(
        crash_log_path.data(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    LARGE_INTEGER size{};
    if (::GetFileSizeEx(file, &size) != FALSE && size.QuadPart > maximum_log_size) {
        LARGE_INTEGER beginning{};
        if (::SetFilePointerEx(file, beginning, nullptr, FILE_BEGIN) != FALSE) {
            (void)::SetEndOfFile(file);
        }
    }
    ::CloseHandle(file);
}

void append_format(HANDLE file, const char* format, ...) noexcept {
    if (file == INVALID_HANDLE_VALUE || format == nullptr) {
        return;
    }
    std::array<char, 1024> output{};
    va_list arguments;
    va_start(arguments, format);
    const int formatted = std::vsnprintf(output.data(), output.size(), format, arguments);
    va_end(arguments);
    std::size_t length = formatted > 0
        ? static_cast<std::size_t>(formatted)
        : bounded_length(output.data(), output.size());
    if (length >= output.size()) {
        length = output.size() - 1;
    }
    if (length == 0) {
        return;
    }
    DWORD written = 0;
    (void)::WriteFile(file, output.data(), static_cast<DWORD>(length), &written, nullptr);
}

[[nodiscard]] const char* exception_name(DWORD code) noexcept {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "access_violation";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array_bounds_exceeded";
    case EXCEPTION_BREAKPOINT: return "breakpoint";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "datatype_misalignment";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "float_divide_by_zero";
    case EXCEPTION_FLT_INVALID_OPERATION: return "float_invalid_operation";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal_instruction";
    case EXCEPTION_IN_PAGE_ERROR: return "in_page_error";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer_divide_by_zero";
    case EXCEPTION_INT_OVERFLOW: return "integer_overflow";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "noncontinuable_exception";
    case EXCEPTION_PRIV_INSTRUCTION: return "privileged_instruction";
    case EXCEPTION_STACK_OVERFLOW: return "stack_overflow";
    case status_heap_corruption: return "heap_corruption";
    case status_stack_buffer_overrun: return "stack_buffer_overrun";
    case status_fail_fast_exception: return "fail_fast";
    case status_cpp_exception: return "cpp_exception";
    case status_sdk_fatal_message: return "sdk_fatal_message";
    default: return "unknown";
    }
}

[[nodiscard]] const char* protection_name(DWORD protection) noexcept {
    switch (protection & 0xFFU) {
    case PAGE_NOACCESS: return "no_access";
    case PAGE_READONLY: return "read_only";
    case PAGE_READWRITE: return "read_write";
    case PAGE_WRITECOPY: return "write_copy";
    case PAGE_EXECUTE: return "execute";
    case PAGE_EXECUTE_READ: return "execute_read";
    case PAGE_EXECUTE_READWRITE: return "execute_read_write";
    case PAGE_EXECUTE_WRITECOPY: return "execute_write_copy";
    default: return "unknown";
    }
}

[[nodiscard]] bool address_in_range(
    std::uintptr_t address,
    std::uintptr_t base,
    std::size_t size) noexcept {
    return base != 0 && size != 0 && address >= base && address - base < size;
}

[[nodiscard]] bool describe_address(
    std::uintptr_t address,
    address_description& output) noexcept {
    output = {};
    if (address == 0 || ::VirtualQuery(
            reinterpret_cast<const void*>(address),
            &output.memory,
            sizeof(output.memory)) != sizeof(output.memory)) {
        copy_text(output.module, "<unmapped>");
        return false;
    }
    output.base = reinterpret_cast<std::uintptr_t>(output.memory.AllocationBase);
    output.offset = output.base != 0 && address >= output.base ? address - output.base : 0;

    if (address_in_range(address, component_base, component_size)) {
        copy_text(output.module, leaf_name(component_path.data()));
        output.base = component_base;
        output.offset = address - component_base;
        return true;
    }
    if (address_in_range(address, client_base, client_size)) {
        copy_text(output.module, leaf_name(process_path.data()));
        output.base = client_base;
        output.offset = address - client_base;
        return true;
    }
    if (output.memory.Type == MEM_IMAGE && output.memory.AllocationBase != nullptr) {
        std::array<wchar_t, MAX_PATH> path{};
        const DWORD length = ::GetModuleFileNameW(
            static_cast<HMODULE>(output.memory.AllocationBase),
            path.data(),
            static_cast<DWORD>(path.size()));
        if (length != 0 && length < path.size()) {
            std::array<char, MAX_PATH * 3> utf8{};
            if (wide_to_utf8(path.data(), utf8.data(), utf8.size())) {
                copy_text(output.module, leaf_name(utf8.data()));
                return true;
            }
        }
        copy_text(output.module, "<image>");
        return true;
    }
    copy_text(
        output.module,
        output.memory.Type == MEM_PRIVATE ? "<private>" :
        output.memory.Type == MEM_MAPPED ? "<mapped>" : "<unknown>");
    return true;
}

void write_address(HANDLE file, const char* label, std::uintptr_t address) noexcept {
    address_description description{};
    (void)describe_address(address, description);
    append_format(
        file,
        "%s=0x%llX module=%s base=0x%llX offset=0x%llX state=0x%lX protect=0x%lX(%s) type=0x%lX\r\n",
        label,
        static_cast<unsigned long long>(address),
        description.module.data(),
        static_cast<unsigned long long>(description.base),
        static_cast<unsigned long long>(description.offset),
        description.memory.State,
        description.memory.Protect,
        protection_name(description.memory.Protect),
        description.memory.Type);
}

[[nodiscard]] std::uintptr_t context_instruction_pointer(const CONTEXT& context) noexcept {
#if defined(_M_IX86)
    return context.Eip;
#elif defined(_M_X64)
    return context.Rip;
#else
    return 0;
#endif
}

[[nodiscard]] std::uintptr_t context_stack_pointer(const CONTEXT& context) noexcept {
#if defined(_M_IX86)
    return context.Esp;
#elif defined(_M_X64)
    return context.Rsp;
#else
    return 0;
#endif
}

void write_registers(HANDLE file, const CONTEXT& context) noexcept {
#if defined(_M_IX86)
    append_format(
        file,
        "registers eax=%08lX ebx=%08lX ecx=%08lX edx=%08lX esi=%08lX edi=%08lX\r\n",
        context.Eax, context.Ebx, context.Ecx, context.Edx, context.Esi, context.Edi);
    append_format(
        file,
        "registers eip=%08lX esp=%08lX ebp=%08lX eflags=%08lX\r\n",
        context.Eip, context.Esp, context.Ebp, context.EFlags);
#elif defined(_M_X64)
    append_format(
        file,
        "registers rax=%016llX rbx=%016llX rcx=%016llX rdx=%016llX\r\n",
        context.Rax, context.Rbx, context.Rcx, context.Rdx);
    append_format(
        file,
        "registers rsi=%016llX rdi=%016llX r8=%016llX r9=%016llX r10=%016llX r11=%016llX\r\n",
        context.Rsi, context.Rdi, context.R8, context.R9, context.R10, context.R11);
    append_format(
        file,
        "registers r12=%016llX r13=%016llX r14=%016llX r15=%016llX\r\n",
        context.R12, context.R13, context.R14, context.R15);
    append_format(
        file,
        "registers rip=%016llX rsp=%016llX rbp=%016llX eflags=%08lX\r\n",
        context.Rip, context.Rsp, context.Rbp, context.EFlags);
#endif
}

[[nodiscard]] bool executable_address(std::uintptr_t address) noexcept {
    MEMORY_BASIC_INFORMATION memory{};
    if (address == 0 || ::VirtualQuery(
            reinterpret_cast<const void*>(address),
            &memory,
            sizeof(memory)) != sizeof(memory) ||
        memory.State != MEM_COMMIT ||
        (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return false;
    }
    const DWORD protection = memory.Protect & 0xFFU;
    return protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
}

void write_stack_candidates(HANDLE file, const CONTEXT& context) noexcept {
    append_format(file, "stack_candidates (executable pointers found on the captured stack):\r\n");
    const std::uintptr_t instruction = context_instruction_pointer(context);
    write_address(file, "  #00", instruction);

    const std::uintptr_t stack = context_stack_pointer(context);
    if (stack == 0) {
        append_format(file, "  <stack pointer unavailable>\r\n");
        return;
    }
    HANDLE process = ::GetCurrentProcess();
    std::size_t found = 1;
    std::uintptr_t previous = instruction;
    for (std::size_t slot = 0;
         slot < maximum_stack_slots && found < maximum_stack_candidates;
         ++slot) {
        std::uintptr_t candidate = 0;
        SIZE_T read = 0;
        const std::uintptr_t address = stack + slot * sizeof(std::uintptr_t);
        if (address < stack || ::ReadProcessMemory(
                process,
                reinterpret_cast<const void*>(address),
                &candidate,
                sizeof(candidate),
                &read) == FALSE || read != sizeof(candidate)) {
            break;
        }
        if (candidate == previous || !executable_address(candidate)) {
            continue;
        }
        char label[32]{};
        const int formatted = std::snprintf(
            label, sizeof(label), "  #%02u", static_cast<unsigned>(found));
        if (formatted <= 0) {
            break;
        }
        write_address(file, label, candidate);
        previous = candidate;
        ++found;
    }
    if (found == 1) {
        append_format(file, "  <no additional executable pointers found>\r\n");
    }
}

[[nodiscard]] bool build_dump_path(
    const SYSTEMTIME& now,
    wchar_t* output,
    std::size_t capacity) noexcept {
    if (output == nullptr || capacity == 0) {
        return false;
    }
    const int formatted = std::swprintf(
        output,
        capacity,
        L"%sarcane-sdk-crash-%04u%02u%02u-%02u%02u%02u-%03u-p%lu-t%lu.dmp",
        crash_directory.data(),
        static_cast<unsigned>(now.wYear),
        static_cast<unsigned>(now.wMonth),
        static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour),
        static_cast<unsigned>(now.wMinute),
        static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds),
        ::GetCurrentProcessId(),
        ::GetCurrentThreadId());
    return formatted > 0 && static_cast<std::size_t>(formatted) < capacity;
}

void write_minidump(
    HANDLE log,
    EXCEPTION_POINTERS* exception,
    const SYSTEMTIME& now) noexcept {
    std::array<wchar_t, MAX_PATH> dump_path{};
    if (!build_dump_path(now, dump_path.data(), dump_path.size())) {
        append_format(log, "minidump_status=failed error=path_too_long\r\n");
        return;
    }
    std::array<char, MAX_PATH * 3> dump_path_utf8{};
    (void)wide_to_utf8(dump_path.data(), dump_path_utf8.data(), dump_path_utf8.size());
    HANDLE dump = ::CreateFileW(
        dump_path.data(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
        nullptr);
    if (dump == INVALID_HANDLE_VALUE) {
        append_format(
            log,
            "minidump=%s status=create_failed error=%lu\r\n",
            dump_path_utf8.data(),
            ::GetLastError());
        return;
    }

    MINIDUMP_EXCEPTION_INFORMATION information{};
    information.ThreadId = ::GetCurrentThreadId();
    information.ExceptionPointers = exception;
    information.ClientPointers = FALSE;
    const auto detailed_type = static_cast<MINIDUMP_TYPE>(
        MiniDumpWithDataSegs |
        MiniDumpWithUnloadedModules |
        MiniDumpWithIndirectlyReferencedMemory |
        MiniDumpScanMemory |
        MiniDumpWithProcessThreadData |
        MiniDumpWithThreadInfo |
        MiniDumpWithFullMemoryInfo |
        MiniDumpWithCodeSegs);
    BOOL written = ::MiniDumpWriteDump(
        ::GetCurrentProcess(),
        ::GetCurrentProcessId(),
        dump,
        detailed_type,
        &information,
        nullptr,
        nullptr);
    DWORD error = written != FALSE ? ERROR_SUCCESS : ::GetLastError();
    if (written == FALSE && error == ERROR_INVALID_PARAMETER) {
        LARGE_INTEGER beginning{};
        (void)::SetFilePointerEx(dump, beginning, nullptr, FILE_BEGIN);
        (void)::SetEndOfFile(dump);
        const auto compatible_type = static_cast<MINIDUMP_TYPE>(
            MiniDumpNormal |
            MiniDumpWithDataSegs |
            MiniDumpWithIndirectlyReferencedMemory |
            MiniDumpScanMemory);
        written = ::MiniDumpWriteDump(
            ::GetCurrentProcess(),
            ::GetCurrentProcessId(),
            dump,
            compatible_type,
            &information,
            nullptr,
            nullptr);
        error = written != FALSE ? ERROR_SUCCESS : ::GetLastError();
    }
    (void)::FlushFileBuffers(dump);
    ::CloseHandle(dump);
    append_format(
        log,
        "minidump=%s status=%s error=%lu\r\n",
        dump_path_utf8.data(),
        written != FALSE ? "written" : "failed",
        error);
}

void copy_breadcrumb(std::array<char, 128>& output) noexcept {
    output.fill('\0');
    if (::InterlockedCompareExchange(&breadcrumb_lock, 1, 0) != 0) {
        copy_text(output, "<breadcrumb update in progress>");
        return;
    }
    std::memcpy(output.data(), last_breadcrumb.data(), output.size());
    output.back() = '\0';
    ::InterlockedExchange(&breadcrumb_lock, 0);
}

void write_report(EXCEPTION_POINTERS* exception, const char* reason) noexcept {
    if (exception == nullptr || exception->ExceptionRecord == nullptr ||
        exception->ContextRecord == nullptr || crash_log_path[0] == L'\0' ||
        ::InterlockedCompareExchange(&report_in_progress, 1, 0) != 0) {
        return;
    }

    HANDLE log = ::CreateFileW(
        crash_log_path.data(),
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
        nullptr);
    if (log == INVALID_HANDLE_VALUE) {
        ::InterlockedExchange(&report_in_progress, 0);
        return;
    }

    SYSTEMTIME now{};
    ::GetSystemTime(&now);
    std::array<char, 128> breadcrumb{};
    copy_breadcrumb(breadcrumb);
    const EXCEPTION_RECORD& record = *exception->ExceptionRecord;
    const CONTEXT& context = *exception->ContextRecord;

    append_format(log, "\r\n================================================================\r\n");
    append_format(
        log,
        "Arcane SDK fatal report utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ\r\n",
        static_cast<unsigned>(now.wYear),
        static_cast<unsigned>(now.wMonth),
        static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour),
        static_cast<unsigned>(now.wMinute),
        static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds));
    append_format(
        log,
        "component=%s pid=%lu tid=%lu process=%s module=%s\r\n",
        component_name.data(),
        ::GetCurrentProcessId(),
        ::GetCurrentThreadId(),
        process_path.data(),
        component_path.data());
    append_format(
        log,
        "expected_client_sha256=%s breadcrumb=%s\r\n",
        expected_client_hash.data(),
        breadcrumb.data());
    append_format(
        log,
        "exception=0x%08lX(%s) flags=0x%08lX parameters=%lu reason=%s\r\n",
        record.ExceptionCode,
        exception_name(record.ExceptionCode),
        record.ExceptionFlags,
        record.NumberParameters,
        reason != nullptr ? reason : "<none>");
    write_address(
        log,
        "instruction",
        reinterpret_cast<std::uintptr_t>(record.ExceptionAddress));

    if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
         record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        record.NumberParameters >= 2) {
        const ULONG_PTR operation = record.ExceptionInformation[0];
        const char* operation_name = operation == 0 ? "read" :
            operation == 1 ? "write" : operation == 8 ? "execute" : "unknown";
        append_format(log, "memory_operation=%s\r\n", operation_name);
        write_address(log, "memory_address", record.ExceptionInformation[1]);
        if (record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR &&
            record.NumberParameters >= 3) {
            append_format(
                log,
                "in_page_status=0x%08llX\r\n",
                static_cast<unsigned long long>(record.ExceptionInformation[2]));
        }
    }

    write_registers(log, context);
    write_stack_candidates(log, context);
    write_minidump(log, exception, now);
    append_format(log, "================================================================\r\n");
    (void)::FlushFileBuffers(log);
    ::CloseHandle(log);
    ::InterlockedExchange(&report_in_progress, 0);
}

LONG WINAPI unhandled_exception_filter(EXCEPTION_POINTERS* exception) noexcept {
    write_report(exception, nullptr);
    const auto previous = previous_exception_filter;
    if (previous != nullptr && previous != unhandled_exception_filter) {
        return previous(exception);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

bool initialize_crash_diagnostics(
    HMODULE module,
    const char* component,
    const char* expected_client_sha256) noexcept {
    const LONG previous_state = ::InterlockedCompareExchange(&initialization_state, 1, 0);
    if (previous_state != 0) {
        while (::InterlockedCompareExchange(&initialization_state, 2, 2) == 1) {
            ::SwitchToThread();
        }
        return crash_log_path[0] != L'\0';
    }

    component_base = reinterpret_cast<std::uintptr_t>(module);
    component_size = image_size(module);
    HMODULE executable = ::GetModuleHandleW(nullptr);
    client_base = reinterpret_cast<std::uintptr_t>(executable);
    client_size = image_size(executable);
    copy_text(component_name, component != nullptr ? component : "unknown");
    copy_text(
        expected_client_hash,
        expected_client_sha256 != nullptr ? expected_client_sha256 : "unknown");

    const bool paths_ready = module != nullptr && build_crash_paths(module);
    if (paths_ready) {
        bound_existing_log();
        record_crash_breadcrumb("crash-reporter.initialized");
        previous_exception_filter = ::SetUnhandledExceptionFilter(unhandled_exception_filter);
        prepare_crash_reporting_for_current_thread();
    }
    ::InterlockedExchange(&initialization_state, 2);
    return paths_ready;
}

void prepare_crash_reporting_for_current_thread() noexcept {
    ULONG stack_guarantee = 64U * 1024U;
    (void)::SetThreadStackGuarantee(&stack_guarantee);
}

void record_crash_breadcrumb(const char* value) noexcept {
    if (value == nullptr || ::InterlockedCompareExchange(&breadcrumb_lock, 1, 0) != 0) {
        return;
    }
    copy_text(last_breadcrumb, value);
    ::InterlockedExchange(&breadcrumb_lock, 0);
}

void record_fatal_message(const char* reason) noexcept {
    CONTEXT context{};
    ::RtlCaptureContext(&context);
    EXCEPTION_RECORD record{};
    record.ExceptionCode = status_sdk_fatal_message;
    record.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
    record.ExceptionAddress = reinterpret_cast<void*>(context_instruction_pointer(context));
    EXCEPTION_POINTERS exception{&record, &context};
    write_report(&exception, reason != nullptr ? reason : "fatal SDK error");
}

} // namespace arcane::diagnostics
