#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::agent::native_memory {

[[nodiscard]] bool has_access(
    std::uintptr_t address,
    std::size_t size,
    bool write,
    bool execute = false) noexcept;

[[nodiscard]] bool read_pointer(
    std::uintptr_t address,
    std::uintptr_t& value) noexcept;

// True when the address falls inside the loaded client image.
//
// This is what separates a live Delphi object from a plausible-looking corpse.
// has_access only reports what the page allocator knows, and a heap block the
// client freed stays committed and writable long after the object is gone - so a
// destroyed widget passes every page-level test. Its first field is its class
// pointer, which for a real object always points into the image; once the block
// is reused for something else that field becomes a length, a refcount or a heap
// pointer, none of which land here.
[[nodiscard]] bool client_image_contains(std::uintptr_t address) noexcept;

} // namespace arcane::agent::native_memory
