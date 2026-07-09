#ifndef ARCANE_NATIVE_SAFETY_H
#define ARCANE_NATIVE_SAFETY_H

#include <stddef.h>
#include <stdint.h>

typedef struct ArcaneNativeLease {
    uintptr_t object;
    uintptr_t expected_vtable;
    uintptr_t owner;
    uintptr_t expected_owner_vtable;
    uintptr_t identity_address;
    uintptr_t identity_value;
    uint32_t generation;
    uint32_t ui_thread_id;
} ArcaneNativeLease;

int arcane_native_lease_validate(
    const ArcaneNativeLease* lease,
    uint32_t current_generation,
    uint32_t current_thread_id,
    size_t required_size,
    int require_write);
void arcane_native_lease_clear(ArcaneNativeLease* lease);
int arcane_native_memory_range_has_access(
    uintptr_t address,
    size_t size,
    int require_read,
    int require_write);
int arcane_native_memory_range_has_execute_access(uintptr_t address, size_t size);
void arcane_native_safety_set_context(
    uint32_t ui_thread_id,
    uint32_t screen_generation,
    uint32_t world_generation);
uint32_t arcane_native_ui_thread_id(void);
uint32_t arcane_native_screen_generation(void);
uint32_t arcane_native_world_generation(void);

#endif
