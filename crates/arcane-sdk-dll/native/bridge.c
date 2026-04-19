#include <Windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern void arcane_capture_sent_packet(const char* packet);
extern void arcane_capture_recv_packet(const char* packet);
extern void arcane_capture_nscli_list(void* list);
extern int arcane_handle_key_bind(unsigned short key_code, unsigned char modifier);
extern int arcane_handle_motion_dispatch_from_ptr(void* item_wrapper);
extern int arcane_handle_motion_skill_event_from_ptr(void* skill_struct);
extern void arcane_apply_battle_pass_row(uintptr_t widget_address, void* row, uintptr_t row_index);
extern void arcane_post_create_standard_info_widget(void* widget);
extern void arcane_post_update_character_create_widget(void* widget);
extern void arcane_apply_role_name_override(uint32_t frame_base, uint32_t player_object);
extern void arcane_draw_extra_left_reputation_icon(uint32_t layout_pointer, uint32_t player_object);
extern int arcane_resolve_wing_pre_override(int style_id, int level);
extern int arcane_resolve_wing_override(void* wing);

typedef struct ArcaneJumpHookHandle
{
    void* target;
    unsigned char* original_bytes;
    uint32_t len;
} ArcaneJumpHookHandle;

typedef struct ArcaneRawMotionList
{
    uint32_t vtable;
    void** items;
    uint32_t length;
    uint32_t capacity;
    unsigned char unknown[8];
} ArcaneRawMotionList;

typedef struct ArcaneIconDimensions
{
    uint16_t width;
    uint16_t height;
} ArcaneIconDimensions;

#define ARCANE_ROLE_PLAYER_NAME_ANSI_OFFSET 0x1F8u
#define ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_PTR_RVA 0x0038B290u
#define ARCANE_ROLE_REPUTATION_ICON_SHEET_VALUE_RVA 0x00386710u
#define ARCANE_ROLE_PACK_POINT_RVA 0x0005B5D8u
#define ARCANE_ROLE_BUILD_SCALED_ICON_TRANSFORM_RVA 0x0005B8C8u
#define ARCANE_ROLE_DRAW_SCALED_NAMEPLATE_ICON_RVA 0x00097A30u
#define ARCANE_ROLE_SETUP_ICON_SHEET_RVA 0x00091C18u
#define ARCANE_ROLE_LOADED_ICON_IMAGE_ID_OFFSET 0x00C8u
#define ARCANE_EXTRA_LEFT_NAMEPLATE_ICON_GAP_PIXELS 1
#define ARCANE_NO_IMAGE_OVERRIDE 0xFFFFu
#define ARCANE_CUSTOM_EMOTE_SETTER_RVA 0x003277E0u
#define ARCANE_CUSTOM_EMOTE_DISPATCH_TARGET_RVA 0x0031DEAFu
#define ARCANE_CUSTOM_EMOTE_DISPATCH_RETURN_RVA 0x0031E43Fu
#define ARCANE_CUSTOM_EMOTE_STRING_BUILD_RVA 0x00005534u
#define ARCANE_CUSTOM_EMOTE_EFFECT_CALL_RVA 0x0031F648u
#define ARCANE_CUSTOM_EMOTE_POST_REFRESH_A_RVA 0x001766A0u
#define ARCANE_CUSTOM_EMOTE_POST_REFRESH_B_RVA 0x00176784u
#define ARCANE_CUSTOM_EMOTE_CURRENT_ID_STORAGE_RVA 0x0038B214u
#define ARCANE_CUSTOM_EMOTE_ACTIVE_TARGET_STORAGE_RVA 0x0038D7E0u
#define ARCANE_CUSTOM_EMOTE_PRIMARY_DISPATCH_STORAGE_RVA 0x0038DD04u
#define ARCANE_CUSTOM_EMOTE_SECONDARY_DISPATCH_STORAGE_RVA 0x0038E344u
#define ARCANE_CUSTOM_EMOTE_STATUS_STORAGE_RVA 0x0038B474u
#define ARCANE_CUSTOM_EMOTE_LOCAL_ID 0x75u
#define ARCANE_CUSTOM_EMOTE_EFFECT_TOKEN 0x975u
static uintptr_t g_nscli_jump_back = 0;
static uintptr_t g_key_bind_original = 0;
static uintptr_t g_key_bind_release_original = 0;
static uintptr_t g_motion_dispatch_original = 0;
static uintptr_t g_motion_skill_event_jump_back = 0;
static uintptr_t g_custom_emote_dispatch_jump_back = 0;
static uintptr_t g_custom_emote_dispatch_return = 0;
static uintptr_t g_standard_info_ctor_original = 0;
static uintptr_t g_character_create_ctor_original = 0;
static uintptr_t g_character_create_update_original = 0;
static uintptr_t g_wing_pre_out_of_range = 0;
static uintptr_t g_wing_pre_jump_table = 0;
static uintptr_t g_wing_tail_success = 0;
static uintptr_t g_wing_tail_init_call = 0;
static uintptr_t g_wing_tail_continue = 0;
static uint32_t g_wing_pre_style_max = 0;
static uintptr_t g_key_bind_game_address = 0;
static uintptr_t g_key_bind_key_ptr = 0;
static uint8_t g_key_bind_handled = 0;
static uint16_t g_key_bind_key_code = 0;
static uint8_t g_key_bind_modifier = 0;
static uint16_t g_key_bind_release_key_code = 0;
static uint8_t g_key_bind_release_modifier = 0;
static uint8_t g_custom_emote_dispatch_handled = 0;
static uint8_t g_motion_dispatch_handled = 0;
static uintptr_t g_character_create_update_widget = 0;
static int32_t g_wing_pre_override_result = (int32_t)0x80000000u;
static int32_t g_wing_override_result = (int32_t)0x80000000u;

static uintptr_t arcane_main_module_base(void)
{
    return (uintptr_t)GetModuleHandleW(NULL);
}

static uint8_t arcane_read_current_custom_emote_id(void)
{
    uintptr_t current_id_storage;
    uintptr_t current_id_ptr;

    current_id_storage = arcane_main_module_base() + ARCANE_CUSTOM_EMOTE_CURRENT_ID_STORAGE_RVA;
    if (current_id_storage == 0)
    {
        return 0;
    }

    __try
    {
        current_id_ptr = *(const uintptr_t*)current_id_storage;
        if (current_id_ptr == 0)
        {
            return 0;
        }

        return *(const uint8_t*)current_id_ptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static uint8_t* arcane_resolve_call_target(uint8_t* target, int backward_range, int forward_range)
{
    int offset;

    if (target == NULL)
    {
        return NULL;
    }

    if (*target == 0xE8)
    {
        return target;
    }

    for (offset = 1; offset <= backward_range; ++offset)
    {
        if (*(target - offset) == 0xE8)
        {
            return target - offset;
        }
    }

    for (offset = 1; offset <= forward_range; ++offset)
    {
        if (*(target + offset) == 0xE8)
        {
            return target + offset;
        }
    }

    return NULL;
}

static char* arcane_make_delphi_string(const char* value)
{
    uint32_t length;
    char* buffer;

    if (value == NULL)
    {
        return NULL;
    }

    length = (uint32_t)strlen(value);
    buffer = (char*)malloc(length + 0x08 + 1);
    if (buffer == NULL)
    {
        return NULL;
    }

    *(uint32_t*)(buffer + 0x00) = 1;
    *(uint32_t*)(buffer + 0x04) = length;
    if (length != 0)
    {
        memcpy(buffer + 0x08, value, length);
    }
    buffer[length + 0x08] = '\0';
    return buffer + 0x08;
}

static void arcane_free_delphi_string(char* value)
{
    if (value != NULL)
    {
        free(value - 0x08);
    }
}

static uint32_t arcane_pack_world_overlay_point(uintptr_t exe_base, int16_t x, int16_t y)
{
    uintptr_t fn;
    uint32_t packed_point;

    fn = exe_base + ARCANE_ROLE_PACK_POINT_RVA;
    packed_point = 0;
    __asm
    {
        movsx eax, x
        movsx edx, y
        mov ecx, fn
        call ecx
        mov packed_point, eax
    }
    return packed_point;
}

static const ArcaneIconDimensions* arcane_get_loaded_icon_dimensions(void* icon_object)
{
    const ArcaneIconDimensions* dimensions;

    if (icon_object == NULL)
    {
        return NULL;
    }

    dimensions = NULL;
    __asm
    {
        push esi
        mov eax, icon_object
        xor ecx, ecx
        xor edx, edx
        mov esi, [eax]
        call dword ptr [esi + 0x28]
        mov dimensions, eax
        pop esi
    }
    return dimensions;
}

static void arcane_draw_loaded_icon_unscaled(void* icon_object, uint32_t packed_point)
{
    if (icon_object == NULL)
    {
        return;
    }

    __asm
    {
        push edi
        mov eax, icon_object
        mov edx, packed_point
        mov cl, 0xFF
        mov edi, [eax]
        call dword ptr [edi + 0x14]
        pop edi
    }
}

static void arcane_draw_loaded_nameplate_icon_scaled(
    uintptr_t exe_base,
    void* icon_object,
    uint32_t packed_point,
    float scale_x,
    float scale_y)
{
    uintptr_t build_transform_fn;
    uintptr_t draw_fn;
    uint8_t transform[0x3C];
    uint32_t scale_x_bits;
    uint32_t scale_y_bits;

    if (icon_object == NULL)
    {
        return;
    }

    build_transform_fn = exe_base + ARCANE_ROLE_BUILD_SCALED_ICON_TRANSFORM_RVA;
    draw_fn = exe_base + ARCANE_ROLE_DRAW_SCALED_NAMEPLATE_ICON_RVA;
    memset(transform, 0, sizeof(transform));
    scale_x_bits = *(uint32_t*)&scale_x;
    scale_y_bits = *(uint32_t*)&scale_y;

    __asm
    {
        push ebx
        push 0xFF
        push packed_point
        sub esp, 4
        mov eax, scale_x_bits
        mov [esp], eax
        sub esp, 4
        mov eax, scale_y_bits
        mov [esp], eax
        lea eax, transform
        mov ebx, build_transform_fn
        call ebx
        lea ecx, transform
        mov eax, icon_object
        pop edx
        mov ebx, draw_fn
        call ebx
        pop ebx
    }
}

static void arcane_setup_loaded_icon_sheet(
    uintptr_t exe_base,
    void* icon_object,
    uint32_t icon_sheet)
{
    uintptr_t fn;

    if (icon_object == NULL)
    {
        return;
    }

    fn = exe_base + ARCANE_ROLE_SETUP_ICON_SHEET_RVA;
    __asm
    {
        mov eax, icon_object
        mov edx, icon_sheet
        mov ecx, fn
        call ecx
    }
}

static uint32_t arcane_pack_extra_left_nameplate_point(
    uintptr_t exe_base,
    uint16_t layout_width,
    uint16_t layout_height)
{
    int16_t center_x;
    int16_t center_y;

    center_x = (int16_t)((int)layout_width / 2 - ((int)layout_width + ARCANE_EXTRA_LEFT_NAMEPLATE_ICON_GAP_PIXELS));
    center_y = (int16_t)((int)layout_height / 2);
    return arcane_pack_world_overlay_point(exe_base, center_x, center_y);
}

void arcane_packet_send_hook(void)
{
    char* packet;

    __asm
    {
        mov packet, edx
    }

    arcane_capture_sent_packet(packet);
}

void arcane_packet_recv_hook(void)
{
    char* packet;

    __asm
    {
        mov packet, edx
    }

    arcane_capture_recv_packet(packet);
}

__declspec(dllexport) int arcane_native_packet_send(void* call_addr, void* packet_this, const char* packet)
{
    char* delphi_packet;

    if (call_addr == NULL || packet_this == NULL || packet == NULL)
    {
        return 0;
    }

    delphi_packet = arcane_make_delphi_string(packet);
    if (delphi_packet == NULL)
    {
        return 0;
    }

    __asm
    {
        mov eax, packet_this
        mov eax, dword ptr[eax]
        mov eax, dword ptr[eax]
        mov eax, dword ptr[eax]
        mov edx, delphi_packet
        call call_addr
    }

    arcane_free_delphi_string(delphi_packet);
    return 1;
}

__declspec(dllexport) int arcane_native_packet_recv(void* call_addr, void* packet_this, const char* packet)
{
    char* delphi_packet;

    if (call_addr == NULL || packet_this == NULL || packet == NULL)
    {
        return 0;
    }

    delphi_packet = arcane_make_delphi_string(packet);
    if (delphi_packet == NULL)
    {
        return 0;
    }

    __asm
    {
        mov eax, packet_this
        mov eax, dword ptr[eax]
        mov eax, dword ptr[eax]
        mov eax, dword ptr[eax]
        mov eax, dword ptr[eax + 0x34]
        mov edx, delphi_packet
        call call_addr
    }

    arcane_free_delphi_string(delphi_packet);
    return 1;
}

__declspec(dllexport) int arcane_native_assign_ansi_string(
    void* call_addr,
    uintptr_t destination,
    const char* delphi_text)
{
    if (call_addr == NULL || destination == 0 || delphi_text == NULL)
    {
        return 0;
    }

    __asm
    {
        mov eax, destination
        mov edx, delphi_text
        call call_addr
    }

    return 1;
}

__declspec(dllexport) int arcane_motion_list_push_back(void* list, void* item)
{
    ArcaneRawMotionList* motion_list = (ArcaneRawMotionList*)list;
    void** new_items;
    uint32_t index;
    uint32_t new_capacity;

    if (motion_list == NULL)
    {
        return 0;
    }

    if (motion_list->capacity <= motion_list->length)
    {
        new_capacity = motion_list->capacity == 0 ? 1u : motion_list->capacity * 2u;
        new_items = (void**)malloc(sizeof(void*) * new_capacity);
        if (new_items == NULL)
        {
            return 0;
        }

        for (index = 0; index < motion_list->length; ++index)
        {
            new_items[index] = motion_list->items[index];
        }

        motion_list->items = new_items;
        motion_list->capacity = new_capacity;
    }

    if (motion_list->items == NULL)
    {
        return 0;
    }

    motion_list->items[motion_list->length] = item;
    motion_list->length += 1;
    return 1;
}

__declspec(dllexport) int arcane_try_read_player_name_ansi(
    uint32_t player_object,
    const char** out_name_ptr,
    int* out_byte_length)
{
    if (out_name_ptr == NULL || out_byte_length == NULL || player_object == 0)
    {
        return 0;
    }

    *out_name_ptr = NULL;
    *out_byte_length = 0;

    __try
    {
        const char* ansi_name = *(const char**)(uintptr_t)(player_object + ARCANE_ROLE_PLAYER_NAME_ANSI_OFFSET);
        int byte_length;
        if (ansi_name == NULL)
        {
            return 0;
        }

        byte_length = *(const int*)(ansi_name - 4);
        if (byte_length <= 0 || byte_length > 512)
        {
            return 0;
        }

        *out_name_ptr = ansi_name;
        *out_byte_length = byte_length;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *out_name_ptr = NULL;
        *out_byte_length = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_try_read_nameplate_layout(
    uint32_t layout_pointer,
    uint16_t* out_width,
    uint16_t* out_height,
    uint16_t* out_top)
{
    if (layout_pointer == 0 || out_width == NULL || out_height == NULL || out_top == NULL)
    {
        return 0;
    }

    *out_width = 0;
    *out_height = 0;
    *out_top = 0;

    __try
    {
        *out_width = *(const uint16_t*)(uintptr_t)(layout_pointer + 0x12);
        *out_height = *(const uint16_t*)(uintptr_t)(layout_pointer + 0x14);
        *out_top = *(const uint16_t*)(uintptr_t)(layout_pointer + 0x0E);
        return *out_width != 0 && *out_height != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *out_width = 0;
        *out_height = 0;
        *out_top = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_try_get_visible_reputation_icon_renderer(
    uint32_t exe_base,
    void** out_icon_object,
    uint16_t** out_image_id_slot)
{
    uintptr_t renderer_storage;
    uintptr_t icon_object_address;

    if (exe_base == 0 || out_icon_object == NULL || out_image_id_slot == NULL)
    {
        return 0;
    }

    *out_icon_object = NULL;
    *out_image_id_slot = NULL;

    __try
    {
        renderer_storage = *(const uintptr_t*)(uintptr_t)(exe_base + ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_PTR_RVA);
        if (renderer_storage == 0)
        {
            return 0;
        }

        icon_object_address = *(const uintptr_t*)renderer_storage;
        if (icon_object_address == 0)
        {
            return 0;
        }

        *out_icon_object = (void*)icon_object_address;
        *out_image_id_slot = (uint16_t*)(icon_object_address + ARCANE_ROLE_LOADED_ICON_IMAGE_ID_OFFSET);
        return *out_image_id_slot != NULL;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *out_icon_object = NULL;
        *out_image_id_slot = NULL;
        return 0;
    }
}

__declspec(dllexport) int arcane_try_read_reputation_icon_sheet(
    uint32_t exe_base,
    uint32_t* out_icon_sheet)
{
    if (exe_base == 0 || out_icon_sheet == NULL)
    {
        return 0;
    }

    *out_icon_sheet = 0;

    __try
    {
        *out_icon_sheet = *(const uint32_t*)(uintptr_t)(exe_base + ARCANE_ROLE_REPUTATION_ICON_SHEET_VALUE_RVA);
        return *out_icon_sheet != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *out_icon_sheet = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_draw_extra_left_nameplate_icon(
    uint32_t exe_base,
    void* icon_object,
    uint16_t* image_id_slot,
    uint32_t icon_sheet,
    uint16_t layout_width,
    uint16_t layout_height,
    uint16_t override_image_id,
    int allow_unscaled_fallback)
{
    uint16_t original_image_id;
    int image_override_active;
    uint32_t packed_point;
    const ArcaneIconDimensions* dimensions;
    float scale_x;
    float scale_y;

    if (exe_base == 0 || icon_object == NULL || layout_width == 0 || layout_height == 0)
    {
        return 0;
    }

    original_image_id = 0;
    image_override_active = 0;

    __try
    {
        if (override_image_id != ARCANE_NO_IMAGE_OVERRIDE && image_id_slot != NULL)
        {
            original_image_id = *image_id_slot;
            *image_id_slot = override_image_id;
            image_override_active = 1;
        }

        if (icon_sheet != 0)
        {
            arcane_setup_loaded_icon_sheet(exe_base, icon_object, icon_sheet);
        }

        packed_point = arcane_pack_extra_left_nameplate_point(exe_base, layout_width, layout_height);
        dimensions = arcane_get_loaded_icon_dimensions(icon_object);
        if (dimensions != NULL && dimensions->width != 0 && dimensions->height != 0)
        {
            scale_x = (float)layout_width / (float)dimensions->width;
            scale_y = (float)layout_height / (float)dimensions->height;
            arcane_draw_loaded_nameplate_icon_scaled(exe_base, icon_object, packed_point, scale_x, scale_y);
            if (image_override_active)
            {
                *image_id_slot = original_image_id;
            }
            return 1;
        }

        if (!allow_unscaled_fallback)
        {
            if (image_override_active)
            {
                *image_id_slot = original_image_id;
            }
            return 0;
        }

        arcane_draw_loaded_icon_unscaled(icon_object, packed_point);
        if (image_override_active)
        {
            *image_id_slot = original_image_id;
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (image_override_active && image_id_slot != NULL)
        {
            __try
            {
                *image_id_slot = original_image_id;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
            }
        }
        return 0;
    }
}

__declspec(dllexport) int arcane_activate_native_emote(unsigned char local_id)
{
    uintptr_t exe_base;
    uintptr_t setter_fn;
    uintptr_t status_storage;
    uintptr_t post_refresh_a_fn;
    uintptr_t post_refresh_b_fn;
    int handled;

    if (local_id == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    setter_fn = exe_base + ARCANE_CUSTOM_EMOTE_SETTER_RVA;
    post_refresh_a_fn = exe_base + ARCANE_CUSTOM_EMOTE_POST_REFRESH_A_RVA;
    post_refresh_b_fn = exe_base + ARCANE_CUSTOM_EMOTE_POST_REFRESH_B_RVA;
    handled = 0;

    __try
    {
        __asm
        {
            push 0
            xor ecx, ecx
            xor edx, edx
            mov al, local_id
            call setter_fn
            mov handled, eax
        }

        if (!handled)
        {
            return 0;
        }

        status_storage = exe_base + ARCANE_CUSTOM_EMOTE_STATUS_STORAGE_RVA;
        __asm
        {
            mov eax, dword ptr [status_storage]
            mov eax, dword ptr [eax]
            call post_refresh_a_fn

            mov eax, dword ptr [status_storage]
            mov eax, dword ptr [eax]
            call post_refresh_b_fn

            mov eax, dword ptr [status_storage]
            mov eax, dword ptr [eax]
            inc byte ptr [eax + 0xA8]

            mov eax, dword ptr [status_storage]
            mov eax, dword ptr [eax]
            inc byte ptr [eax + 0xAC]
        }

        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void __stdcall arcane_dispatch_nscli_list(void* list)
{
    arcane_capture_nscli_list(list);
}

static void __stdcall arcane_dispatch_battle_pass_row(
    uintptr_t widget_address,
    void* row,
    uintptr_t row_index)
{
    __try
    {
        arcane_apply_battle_pass_row(widget_address, row, row_index);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_role_name_override(
    uint32_t frame_base,
    uint32_t player_object)
{
    __try
    {
        arcane_apply_role_name_override(frame_base, player_object);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_reputation_icon_draw(
    uint32_t layout_pointer,
    uint32_t player_object)
{
    __try
    {
        arcane_draw_extra_left_reputation_icon(layout_pointer, player_object);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static int __cdecl arcane_dispatch_key_bind(void)
{
    return arcane_handle_key_bind(g_key_bind_key_code, g_key_bind_modifier);
}

static void __cdecl arcane_dispatch_key_bind_release(void)
{
    (void)g_key_bind_release_key_code;
    (void)g_key_bind_release_modifier;
}

static int __cdecl arcane_dispatch_motion_click(void* item_wrapper)
{
    return arcane_handle_motion_dispatch_from_ptr(item_wrapper);
}

static void __cdecl arcane_dispatch_standard_info_created(void* widget)
{
    arcane_post_create_standard_info_widget(widget);
}

static void __cdecl arcane_dispatch_character_create_updated(void* widget)
{
    arcane_post_update_character_create_widget(widget);
}

static void __cdecl arcane_dispatch_motion_skill_event(void* skill_struct)
{
    (void)arcane_handle_motion_skill_event_from_ptr(skill_struct);
}

static int __cdecl arcane_try_handle_custom_emote_dispatch(
    uintptr_t frame_base,
    uintptr_t effect_owner,
    uintptr_t build_context)
{
    uintptr_t exe_base;
    uintptr_t build_fn;
    uintptr_t effect_fn;
    uintptr_t dispatch_storage;
    uintptr_t text_storage;
    uint32_t build_seed;

    if (frame_base == 0 || effect_owner == 0 || build_context == 0)
    {
        return 0;
    }

    if (arcane_read_current_custom_emote_id() != ARCANE_CUSTOM_EMOTE_LOCAL_ID)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    build_fn = exe_base + ARCANE_CUSTOM_EMOTE_STRING_BUILD_RVA;
    effect_fn = exe_base + ARCANE_CUSTOM_EMOTE_EFFECT_CALL_RVA;
    dispatch_storage = exe_base + ARCANE_CUSTOM_EMOTE_PRIMARY_DISPATCH_STORAGE_RVA;
    text_storage = frame_base - 0x6C;
    build_seed = ARCANE_CUSTOM_EMOTE_EFFECT_TOKEN;

    __try
    {
        __asm
        {
            push -2
            push 0x1388
            push build_seed
            mov eax, text_storage
            mov ecx, build_context
            mov edx, dword ptr [frame_base - 8]
            call build_fn

            mov ecx, dword ptr [text_storage]
            mov edx, dword ptr [dispatch_storage]
            mov edx, dword ptr [edx]
            mov eax, effect_owner
            call effect_fn
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    return 1;
}

static int __cdecl arcane_dispatch_wing_override(void* wing)
{
    return arcane_resolve_wing_override(wing);
}

static int __cdecl arcane_dispatch_wing_pre_override(void* wing, int style_id, int level)
{
    (void)wing;
    return arcane_resolve_wing_pre_override(style_id, level);
}

__declspec(naked) void arcane_nscli_capture_hook(void)
{
    __asm
    {
        push ebx
        push esi
        push edi
        mov ebx, eax

        pushad
        pushfd

        push eax
        call arcane_dispatch_nscli_list

        popfd
        popad

        jmp dword ptr[g_nscli_jump_back]
    }
}

__declspec(naked) void arcane_battle_pass_row_render_hook(void)
{
    __asm
    {
        push ebx
        push edi
        push esi
        call arcane_dispatch_battle_pass_row
        ret
    }
}

__declspec(naked) void arcane_player_name_draw_hook(void)
{
    __asm
    {
        mov eax, [esp + 0x10]
        mov edx, [esp + 0x18]
        push edx
        push eax
        call arcane_dispatch_role_name_override
        ret
    }
}

__declspec(naked) void arcane_player_reputation_icon_draw_hook(void)
{
    __asm
    {
        mov eax, [esp + 0x18]
        push eax
        mov eax, [esp + 0x10]
        push eax
        call arcane_dispatch_reputation_icon_draw
        ret
    }
}

__declspec(naked) void arcane_key_bind_hook(void)
{
    __asm
    {
        mov g_key_bind_game_address, eax
        mov g_key_bind_key_ptr, edx
        mov g_key_bind_modifier, cl
        mov ax, word ptr[edx]
        mov g_key_bind_key_code, ax

    dispatch:

        pushad
        pushfd

        call arcane_dispatch_key_bind
        mov g_key_bind_handled, al

        popfd
        popad

        cmp g_key_bind_handled, 0
        jne handled
        mov eax, dword ptr [g_key_bind_game_address]
        mov edx, dword ptr [g_key_bind_key_ptr]
        mov cl, byte ptr [g_key_bind_modifier]
        call dword ptr[g_key_bind_original]
        ret

    handled:
        ret
    }
}

__declspec(naked) void arcane_key_bind_release_hook(void)
{
    __asm
    {
        push ebp
        mov ebp, esp
        cmp byte ptr [eax + 0x2FE], 0
        je finish
        mov dx, word ptr [ecx]
        cmp dx, word ptr [eax + 0x2FC]
        jne finish

        mov g_key_bind_release_key_code, dx
        mov dl, byte ptr [ebp + 8]
        mov g_key_bind_release_modifier, dl

        pushad
        pushfd
        call arcane_dispatch_key_bind_release
        popfd
        popad

        mov word ptr [eax + 0x2FC], 0FFFFh
        mov byte ptr [eax + 0x2FE], 0
        mov edx, ecx
        mov eax, dword ptr [eax + 0x2F8]
        mov cl, byte ptr [ebp + 8]
        call dword ptr [g_key_bind_release_original]

    finish:
        pop ebp
        ret 4
    }
}

__declspec(naked) void arcane_motion_dispatch_hook(void)
{
    __asm
    {
        pushad
        pushfd

        push edx
        call arcane_dispatch_motion_click
        add esp, 4
        mov g_motion_dispatch_handled, al

        popfd
        popad

        cmp g_motion_dispatch_handled, 0
        jne handled
        jmp dword ptr[g_motion_dispatch_original]

    handled:
        ret
    }
}

__declspec(naked) void arcane_standard_info_ctor_hook(void)
{
    __asm
    {
        call dword ptr[g_standard_info_ctor_original]

        pushad
        pushfd

        push eax
        call arcane_dispatch_standard_info_created
        add esp, 4

        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_character_create_ctor_hook(void)
{
    __asm
    {
        call dword ptr[g_character_create_ctor_original]

        pushad
        pushfd

        push eax
        call arcane_dispatch_character_create_updated
        add esp, 4

        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_character_create_update_hook(void)
{
    __asm
    {
        mov g_character_create_update_widget, eax
        call dword ptr[g_character_create_update_original]

        pushad
        pushfd

        push dword ptr[g_character_create_update_widget]
        call arcane_dispatch_character_create_updated
        add esp, 4

        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_motion_skill_event_hook(void)
{
    __asm
    {
        push ebp
        mov ebp, esp
        push ecx
        mov ecx, 0x9

        pushad
        pushfd

        push ebx
        call arcane_dispatch_motion_skill_event
        add esp, 4

        popfd
        popad

        jmp dword ptr[g_motion_skill_event_jump_back]
    }
}

__declspec(naked) void arcane_custom_emote_dispatch_hook(void)
{
    __asm
    {
        pushad
        pushfd

        push edi
        push ebx
        push ebp
        call arcane_try_handle_custom_emote_dispatch
        add esp, 12
        mov g_custom_emote_dispatch_handled, al

        popfd
        popad

        cmp g_custom_emote_dispatch_handled, 0
        jne handled

        mov eax, dword ptr [0x78B214]
        movzx eax, byte ptr [eax]
        jmp dword ptr [g_custom_emote_dispatch_jump_back]

    handled:
        jmp dword ptr [g_custom_emote_dispatch_return]
    }
}

__declspec(naked) void arcane_wing_display_hook(void)
{
    __asm
    {
        pushad
        pushfd

        push ebx
        call arcane_dispatch_wing_override
        add esp, 4
        mov g_wing_override_result, eax

        popfd
        popad

        cmp dword ptr [g_wing_override_result], 0x80000000
        je continue_init

        mov eax, ebx
        mov edx, dword ptr [g_wing_override_result]
        mov dword ptr [eax + 0x10], edx
        cmp edx, -1
        jne continue_init
        mov dword ptr [eax + 0x0C], -1

    continue_init:
        push -1
        xor ecx, ecx
        xor edx, edx
        mov eax, ebx
        call dword ptr [g_wing_tail_init_call]
        jmp dword ptr [g_wing_tail_continue]
    }
}

__declspec(naked) void arcane_wing_pre_resolve_hook(void)
{
    __asm
    {
        pushad
        pushfd

        push ecx
        push eax
        push ebx
        call arcane_dispatch_wing_pre_override
        add esp, 12
        mov g_wing_pre_override_result, eax

        popfd
        popad

        cmp dword ptr [g_wing_pre_override_result], 0x80000000
        je dispatch_original

        mov edx, dword ptr [g_wing_pre_override_result]
        mov dword ptr [ebx + 0x10], edx
        cmp edx, -1
        jne dispatch_tail
        mov dword ptr [ebx + 0x0C], -1

    dispatch_tail:
        jmp dword ptr [g_wing_tail_success]

    dispatch_original:
        mov edx, eax
        cmp edx, dword ptr [g_wing_pre_style_max]
        ja dispatch_out_of_range
        mov eax, dword ptr [g_wing_pre_jump_table]
        jmp dword ptr [eax + edx * 4]

    dispatch_out_of_range:
        jmp dword ptr [g_wing_pre_out_of_range]
    }
}

static ArcaneJumpHookHandle* arcane_install_jump_hook(void* target, const void* hook, uint32_t len)
{
    ArcaneJumpHookHandle* handle;
    DWORD old_protect;
    uint32_t relative_address;

    if (target == NULL || hook == NULL || len < 5)
    {
        return NULL;
    }

    handle = (ArcaneJumpHookHandle*)HeapAlloc(
        GetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(ArcaneJumpHookHandle));
    if (handle == NULL)
    {
        return NULL;
    }

    handle->original_bytes = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, len);
    if (handle->original_bytes == NULL)
    {
        HeapFree(GetProcessHeap(), 0, handle);
        return NULL;
    }

    memcpy(handle->original_bytes, target, len);
    handle->target = target;
    handle->len = len;

    if (!VirtualProtect(target, len, PAGE_EXECUTE_READWRITE, &old_protect))
    {
        HeapFree(GetProcessHeap(), 0, handle->original_bytes);
        HeapFree(GetProcessHeap(), 0, handle);
        return NULL;
    }

    memset(target, 0x90, len);
    *(BYTE*)target = 0xE9;
    relative_address = (uint32_t)hook - (uint32_t)target - 5;
    *(DWORD*)((uint32_t)target + 1) = relative_address;
    FlushInstructionCache(GetCurrentProcess(), target, len);
    VirtualProtect(target, len, old_protect, &old_protect);
    return handle;
}

static ArcaneJumpHookHandle* arcane_install_call_hook(void* target, const void* hook, uint32_t len)
{
    ArcaneJumpHookHandle* handle;
    DWORD old_protect;
    uint32_t relative_address;

    if (target == NULL || hook == NULL || len < 5)
    {
        return NULL;
    }

    handle = (ArcaneJumpHookHandle*)HeapAlloc(
        GetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(ArcaneJumpHookHandle));
    if (handle == NULL)
    {
        return NULL;
    }

    handle->original_bytes = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, len);
    if (handle->original_bytes == NULL)
    {
        HeapFree(GetProcessHeap(), 0, handle);
        return NULL;
    }

    memcpy(handle->original_bytes, target, len);
    handle->target = target;
    handle->len = len;

    if (!VirtualProtect(target, len, PAGE_EXECUTE_READWRITE, &old_protect))
    {
        HeapFree(GetProcessHeap(), 0, handle->original_bytes);
        HeapFree(GetProcessHeap(), 0, handle);
        return NULL;
    }

    memset(target, 0x90, len);
    *(BYTE*)target = 0xE8;
    relative_address = (uint32_t)hook - (uint32_t)target - 5;
    *(DWORD*)((uint32_t)target + 1) = relative_address;
    FlushInstructionCache(GetCurrentProcess(), target, len);
    VirtualProtect(target, len, old_protect, &old_protect);
    return handle;
}

ArcaneJumpHookHandle* arcane_install_nscli_capture_hook(void* target)
{
    g_nscli_jump_back = (uintptr_t)target + 5;
    return arcane_install_jump_hook(target, arcane_nscli_capture_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_key_bind_hook(void* target)
{
    int32_t relative_address;
    uint8_t* callsite;

    if (target == NULL)
    {
        return NULL;
    }

    callsite = arcane_resolve_call_target((uint8_t*)target, 0, 16);
    if (callsite == NULL)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)callsite + 1);
    g_key_bind_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_key_bind_original == 0)
    {
        return NULL;
    }

    return arcane_install_call_hook(callsite, arcane_key_bind_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_key_bind_release_hook(void* target, void* callsite_target)
{
    int32_t relative_address;
    uint8_t* callsite;

    if (target == NULL || callsite_target == NULL)
    {
        return NULL;
    }

    callsite = arcane_resolve_call_target((uint8_t*)callsite_target, 0, 16);
    if (callsite == NULL)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)callsite + 1);
    g_key_bind_release_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_key_bind_release_original == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_key_bind_release_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_motion_dispatch_hook(void* target)
{
    int32_t relative_address;
    uint8_t* callsite;

    if (target == NULL)
    {
        return NULL;
    }

    callsite = arcane_resolve_call_target((uint8_t*)target, 0, 16);
    if (callsite == NULL)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)callsite + 1);
    g_motion_dispatch_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_motion_dispatch_original == 0)
    {
        return NULL;
    }

    return arcane_install_call_hook(callsite, arcane_motion_dispatch_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_standard_info_ctor_hook(void* target)
{
    int32_t relative_address;
    uint8_t* callsite;

    if (target == NULL)
    {
        return NULL;
    }

    callsite = arcane_resolve_call_target((uint8_t*)target, 0, 0);
    if (callsite == NULL)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)callsite + 1);
    g_standard_info_ctor_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_standard_info_ctor_original == 0)
    {
        return NULL;
    }

    return arcane_install_call_hook(callsite, arcane_standard_info_ctor_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_character_create_ctor_hook(void* target)
{
    int32_t relative_address;
    uint8_t* callsite;

    if (target == NULL)
    {
        return NULL;
    }

    callsite = arcane_resolve_call_target((uint8_t*)target, 0, 0);
    if (callsite == NULL)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)callsite + 1);
    g_character_create_ctor_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_character_create_ctor_original == 0)
    {
        return NULL;
    }

    return arcane_install_call_hook(callsite, arcane_character_create_ctor_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_character_create_update_hook(void* target)
{
    int32_t relative_address;
    uint8_t* callsite;

    if (target == NULL)
    {
        return NULL;
    }

    callsite = arcane_resolve_call_target((uint8_t*)target, 0, 0);
    if (callsite == NULL)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)callsite + 1);
    g_character_create_update_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_character_create_update_original == 0)
    {
        return NULL;
    }

    return arcane_install_call_hook(callsite, arcane_character_create_update_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_motion_skill_event_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    g_motion_skill_event_jump_back = (uintptr_t)target + 9;
    return arcane_install_jump_hook(target, arcane_motion_skill_event_hook, 9);
}

ArcaneJumpHookHandle* arcane_install_emote_dispatch_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    g_custom_emote_dispatch_jump_back = (uintptr_t)target + 8;
    g_custom_emote_dispatch_return = arcane_main_module_base() + ARCANE_CUSTOM_EMOTE_DISPATCH_RETURN_RVA;
    if (g_custom_emote_dispatch_jump_back == 0 || g_custom_emote_dispatch_return == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_custom_emote_dispatch_hook, 8);
}

ArcaneJumpHookHandle* arcane_install_wing_display_hook(void* target)
{
    int32_t relative_address;

    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target + 8) != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uint32_t)target + 9);
    g_wing_tail_init_call = (uintptr_t)target + 13 + relative_address;
    g_wing_tail_continue = (uintptr_t)target + 13;
    if (g_wing_tail_init_call == 0 || g_wing_tail_continue == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_wing_display_hook, 13);
}

ArcaneJumpHookHandle* arcane_install_wing_pre_resolve_hook(void* target, void* wing_tail_success)
{
    int32_t out_of_range_rel32;

    if (target == NULL || wing_tail_success == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target + 5) != 0x0F ||
        *(uint8_t*)((uint32_t)target + 6) != 0x87 ||
        *(uint8_t*)((uint32_t)target + 11) != 0xFF ||
        *(uint8_t*)((uint32_t)target + 12) != 0x24 ||
        *(uint8_t*)((uint32_t)target + 13) != 0x95)
    {
        return NULL;
    }

    g_wing_pre_style_max = *(uint8_t*)((uint32_t)target + 4);
    out_of_range_rel32 = *(int32_t*)((uint32_t)target + 7);
    g_wing_pre_out_of_range = (uintptr_t)target + 11 + out_of_range_rel32;
    g_wing_pre_jump_table = *(uint32_t*)((uint32_t)target + 14);
    g_wing_tail_success = (uintptr_t)wing_tail_success;

    if (g_wing_pre_out_of_range == 0 || g_wing_pre_jump_table == 0 || g_wing_tail_success == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_wing_pre_resolve_hook, 18);
}

int arcane_remove_jump_hook(ArcaneJumpHookHandle* handle)
{
    DWORD old_protect;
    int ok = 1;

    if (handle == NULL)
    {
        return 1;
    }

    if (!VirtualProtect(handle->target, handle->len, PAGE_EXECUTE_READWRITE, &old_protect))
    {
        ok = 0;
    }
    else
    {
        memcpy(handle->target, handle->original_bytes, handle->len);
        FlushInstructionCache(GetCurrentProcess(), handle->target, handle->len);
        VirtualProtect(handle->target, handle->len, old_protect, &old_protect);
    }

    HeapFree(GetProcessHeap(), 0, handle->original_bytes);
    HeapFree(GetProcessHeap(), 0, handle);
    return ok;
}
