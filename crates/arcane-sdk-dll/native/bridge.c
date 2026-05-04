#include <Windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

extern void arcane_capture_sent_packet(const char* packet);
extern void arcane_capture_recv_packet(const char* packet);
extern int arcane_rewrite_sent_packet(char* packet);
extern char* arcane_rewrite_sent_packet_alloc(const char* packet);
extern void arcane_free_rust_c_string(char* value);
extern void arcane_capture_nscli_list(void* list);
extern int arcane_handle_key_bind(unsigned short key_code, unsigned char modifier);
extern int arcane_handle_motion_dispatch_from_ptr(void* item_wrapper);
extern int arcane_handle_motion_skill_event_from_ptr(void* skill_struct);
extern void arcane_apply_battle_pass_row(uintptr_t widget_address, void* row, uintptr_t row_index);
extern void arcane_post_create_standard_info_widget(void* widget);
extern void arcane_apply_role_name_override(uint32_t frame_base, uint32_t player_object);
extern void arcane_draw_extra_left_reputation_icon(uint32_t layout_pointer, uint32_t player_object);
extern int arcane_resolve_wing_pre_override(int style_id, int level);
extern int arcane_resolve_wing_override(void* wing);
extern void arcane_community_quest_native_button_clicked(void);
extern void arcane_community_quest_native_window_closed(void);
extern void arcane_community_quest_native_tab_changed(uint32_t tab_index);
extern void arcane_channel_native_button_clicked(void);
extern void arcane_channel_native_window_closed(void);
extern void arcane_channel_native_channel_selected(uint32_t channel_id);
extern void arcane_gold_eater_native_spin_clicked(void);
extern void arcane_gold_eater_native_window_closed(void);

void arcane_community_quest_button_click_handler(void);
void arcane_community_quest_button_noop_handler(void);
void arcane_community_quest_window_close_handler(void);
void arcane_channel_button_click_handler(void);
void arcane_channel_window_close_handler(void);
void arcane_gold_eater_window_close_handler(void);
__declspec(dllexport) int arcane_set_community_quest_window_tab(uint32_t tab_index);
static void __stdcall arcane_dispatch_community_quest_window_closed(void);
static void __stdcall arcane_dispatch_channel_window_closed(void);
static void __stdcall arcane_dispatch_gold_eater_window_closed(void);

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
#define ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA 0x0032F0C8u
#define ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA 0x00366C00u
#define ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA 0x0007C888u
#define ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA 0x000A536Cu
#define ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA 0x000A4D44u
#define ARCANE_COMMUNITY_QUEST_SET_IMAGE_SIZE_RVA 0x000A1468u
#define ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA 0x0007CA1Cu
#define ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA 0x0007CA0Cu
#define ARCANE_COMMUNITY_QUEST_GET_MOUSE_POSITION_RVA 0x0007A874u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA 0x0051D32Cu
#define ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET 0xC8u
#define ARCANE_COMMUNITY_QUEST_BUTTON_LEFT 32
#define ARCANE_COMMUNITY_QUEST_BUTTON_TOP 1
#define ARCANE_COMMUNITY_QUEST_BUTTON_SIZE 30
#define ARCANE_COMMUNITY_QUEST_BUTTON_IMAGE_SHEET 0x5F000108u
#define ARCANE_CHANNEL_BUTTON_SLOT_INDEX 2
#define ARCANE_CHANNEL_WINDOW_LEFT 90
#define ARCANE_CHANNEL_WINDOW_TOP 55
#define ARCANE_CHANNEL_WINDOW_WIDTH 190
#define ARCANE_CHANNEL_WINDOW_HEIGHT 244
#define ARCANE_CHANNEL_WINDOW_DRAG_HEIGHT 28
#define ARCANE_CHANNEL_ROW_COUNT 7u
#define ARCANE_CHANNEL_ROW_LEFT 12
#define ARCANE_CHANNEL_ROW_TOP 38
#define ARCANE_CHANNEL_ROW_WIDTH 166
#define ARCANE_CHANNEL_ROW_HEIGHT 24
#define ARCANE_CHANNEL_ROW_GAP 5
#define ARCANE_CHANNEL_ACTIVE_TEXT_COLOR 0xFF84A2FFu
#define ARCANE_CHANNEL_INACTIVE_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_TEW_ANSI_ASSIGN_RVA 0x00005AF4u
#define ARCANE_TEW_PANEL_CLASS_RVA 0x0009E528u
#define ARCANE_TEW_PANEL_CTOR_RVA 0x000A47C8u
#define ARCANE_TEW_LABELS_CLASS_RVA 0x0009DF70u
#define ARCANE_TEW_LABELS_CTOR_RVA 0x000A1CD4u
#define ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA 0x0009E7DCu
#define ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA 0x000A57C0u
#define ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA 0x0032DB8Cu
#define ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA 0x00337BD8u
#define ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA 0x00337CFCu
#define ARCANE_COMMUNITY_QUEST_PANEL_SET_MODE_RVA 0x000A4D98u
#define ARCANE_COMMUNITY_QUEST_PANEL_SET_STRETCH_RVA 0x000A5344u
#define ARCANE_COMMUNITY_QUEST_FRAME_SHEET 0x5F000039u
#define ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA 0x0038E4B4u
#define ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA 0x0038BBC4u
#define ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA 0x0038D020u
#define ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA 0x0038C068u
#define ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA 0x0038D5A4u
#define ARCANE_COMMUNITY_QUEST_HEADER_DESC_PTR_RVA 0x0038C47Cu
#define ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA 0x0038E550u
#define ARCANE_COMMUNITY_QUEST_CLOSE_DESC_PTR_RVA 0x0038E92Cu
#define ARCANE_COMMUNITY_QUEST_WINDOW_LEFT 70
#define ARCANE_COMMUNITY_QUEST_WINDOW_TOP 40
#define ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH 520
#define ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT 250
#define ARCANE_COMMUNITY_QUEST_WINDOW_DRAG_HEIGHT 28
#define ARCANE_COMMUNITY_QUEST_TASK_TAB_LEFT 11
#define ARCANE_COMMUNITY_QUEST_TASK_TAB_RIGHT 103
#define ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_LEFT 106
#define ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_RIGHT 218
#define ARCANE_COMMUNITY_QUEST_TAB_TOP 33
#define ARCANE_COMMUNITY_QUEST_TAB_BOTTOM 60
#define ARCANE_COMMUNITY_QUEST_ROW_COUNT 3u
#define ARCANE_COMMUNITY_QUEST_TAB_ACTIVE_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR 0xFFE5D7B7u
#define ARCANE_COMMUNITY_QUEST_LABEL_TEXT_FIELD_OFFSET 0x88u
#define ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET 0x72u
#define ARCANE_COMMUNITY_QUEST_LABEL_TEXT_RECT_OFFSET 0x80u
#define ARCANE_MAP_BOSS_MINIMAP_WIDGET_GLOBAL_RVA 0x0051D17Cu
#define ARCANE_MAP_BOSS_WIDGET_WIDTH 260
#define ARCANE_MAP_BOSS_WIDGET_HEIGHT 32
#define ARCANE_MAP_BOSS_WIDGET_GAP 6
#define ARCANE_MAP_BOSS_WIDGET_TOP_INSET 3
#define ARCANE_MAP_BOSS_WIDGET_MIN_LEFT 4
#define ARCANE_MAP_BOSS_LABEL_PADDING_X 7
#define ARCANE_MAP_BOSS_LABEL_PADDING_Y 5
#define ARCANE_MAP_BOSS_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_COMMUNITY_QUEST_CARD_DATA_LIST_RVA 0x0038C188u
#define ARCANE_COMMUNITY_QUEST_CARD_LOOKUP_RVA 0x000D3ACCu
#define ARCANE_COMMUNITY_QUEST_CARD_INFO_DURATION_OFFSET 0x0Cu
#define ARCANE_COMMUNITY_QUEST_SLOT_CONTEXT_PTR_RVA 0x000CBD2Cu
#define ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA 0x000CE944u
#define ARCANE_COMMUNITY_QUEST_SLOT_RELEASE_RVA 0x000072FCu
#define ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET 0xB0u
#define ARCANE_COMMUNITY_QUEST_INFO_MANAGER_PTR_RVA 0x0038CCB4u
#define ARCANE_COMMUNITY_QUEST_SHOW_INFO_RVA 0x00354184u
#define ARCANE_COMMUNITY_QUEST_HOVER_INFO_MANAGER_GLOBAL_RVA 0x0051D5ACu
#define ARCANE_COMMUNITY_QUEST_SLOT_MANAGER_GLOBAL_RVA 0x0051D5B0u
#define ARCANE_COMMUNITY_QUEST_SHOW_HOVER_INFO_RVA 0x00339B50u
#define ARCANE_COMMUNITY_QUEST_HIDE_HOVER_INFO_RVA 0x0033AA2Cu
#define ARCANE_COMMUNITY_QUEST_REFRESH_WIDGET_RVA 0x0007CDACu
#define ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW 0xFFFFFFFFu
#define ARCANE_GOLD_EATER_ITEM_DATA_LIST_RVA 0x0038BA54u
#define ARCANE_GOLD_EATER_ITEM_LOOKUP_RVA 0x000D277Cu
#define ARCANE_GOLD_EATER_WINDOW_LEFT 120
#define ARCANE_GOLD_EATER_WINDOW_TOP 55
#define ARCANE_GOLD_EATER_WINDOW_WIDTH 380
#define ARCANE_GOLD_EATER_WINDOW_HEIGHT 395
#define ARCANE_GOLD_EATER_MODAL_FILTER_FALLBACK_WIDTH 1024
#define ARCANE_GOLD_EATER_MODAL_FILTER_FALLBACK_HEIGHT 768
#define ARCANE_GOLD_EATER_MODAL_FILTER_TINT 0xAA000000u
#define ARCANE_GOLD_EATER_WINDOW_DRAG_HEIGHT 28
#define ARCANE_GOLD_EATER_REWARD_COUNT 10u
#define ARCANE_GOLD_EATER_NO_REWARD_INDEX 0xFFFFFFFFu
#define ARCANE_GOLD_EATER_REWARD_SLOT_KIND 0x0Du
#define ARCANE_GOLD_EATER_WHEEL_SHEET 0x5F00010Cu
#define ARCANE_GOLD_EATER_WHEEL_CLEAR_SHEET 0x5F000138u
#define ARCANE_GOLD_EATER_WHEEL_HIGHLIGHT_SHEET_BASE 0x5F000110u
#define ARCANE_GOLD_EATER_WHEEL_LEFT 22
#define ARCANE_GOLD_EATER_WHEEL_TOP 26
#define ARCANE_GOLD_EATER_WHEEL_SIZE 320
#define ARCANE_GOLD_EATER_SPIN_LEFT 118
#define ARCANE_GOLD_EATER_SPIN_TOP 122
#define ARCANE_GOLD_EATER_SPIN_RIGHT 246
#define ARCANE_GOLD_EATER_SPIN_BOTTOM 250
#define ARCANE_GOLD_EATER_WIDGET_LIST_SANITY_LIMIT 4096u
static uintptr_t g_nscli_jump_back = 0;
static uintptr_t g_key_bind_original = 0;
static uintptr_t g_key_bind_release_original = 0;
static uintptr_t g_motion_dispatch_original = 0;
static uintptr_t g_motion_skill_event_jump_back = 0;
static uintptr_t g_custom_emote_dispatch_jump_back = 0;
static uintptr_t g_custom_emote_dispatch_return = 0;
static uintptr_t g_standard_info_ctor_original = 0;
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
static int32_t g_wing_pre_override_result = (int32_t)0x80000000u;
static int32_t g_wing_override_result = (int32_t)0x80000000u;
static uintptr_t g_community_quest_button = 0;
static uintptr_t g_community_quest_button_root = 0;
static uintptr_t g_channel_button = 0;
static uintptr_t g_channel_button_root = 0;
static uintptr_t g_channel_window = 0;
static uintptr_t g_channel_window_root = 0;
static uintptr_t g_channel_window_title = 0;
static uintptr_t g_channel_window_close_button = 0;
static uintptr_t g_channel_rows[ARCANE_CHANNEL_ROW_COUNT];
static uintptr_t g_channel_row_labels[ARCANE_CHANNEL_ROW_COUNT];
static uintptr_t g_community_quest_window = 0;
static uintptr_t g_community_quest_window_root = 0;
static uintptr_t g_community_quest_window_title = 0;
static uintptr_t g_community_quest_window_header = 0;
static uintptr_t g_community_quest_window_task_tab_panel = 0;
static uintptr_t g_community_quest_window_personal_tab_panel = 0;
static uintptr_t g_community_quest_window_header_label = 0;
static uintptr_t g_community_quest_window_personal_tab_label = 0;
static uintptr_t g_community_quest_window_body = 0;
static uintptr_t g_community_quest_window_close_button = 0;
static uint8_t g_community_quest_window_dragging = 0;
static int16_t g_community_quest_window_drag_offset_x = 0;
static int16_t g_community_quest_window_drag_offset_y = 0;
static uint32_t g_community_quest_active_tab = 0;
static uint32_t g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
static const uint16_t g_community_quest_button_descriptors[3][4] = {
    {400, 454, 30, 30},
    {430, 454, 30, 30},
    {460, 454, 30, 30},
};
typedef struct ArcaneCommunityQuestRowWidgets
{
    uintptr_t panel;
    uintptr_t title_label;
    uintptr_t category_label;
    uintptr_t progress_label;
    uintptr_t reward_slot;
    uintptr_t reward_slot_data;
    uint32_t reward_buff_card_id;
    uint8_t visible;
} ArcaneCommunityQuestRowWidgets;

static ArcaneCommunityQuestRowWidgets g_community_quest_rows[ARCANE_COMMUNITY_QUEST_ROW_COUNT];

static void arcane_community_quest_clear_reward_buff_hover_info(void);

static uintptr_t g_map_boss_widget = 0;
static uintptr_t g_map_boss_widget_root = 0;
static uintptr_t g_map_boss_widget_label = 0;

typedef struct ArcaneGoldEaterRewardSlot
{
    uintptr_t slice_panel;
    uintptr_t slot;
    uintptr_t slot_data;
    uint32_t item_vnum;
    uint32_t amount;
    uint32_t tier;
    uint8_t visible;
    uint8_t selected;
} ArcaneGoldEaterRewardSlot;

static uintptr_t g_gold_eater_window = 0;
static uintptr_t g_gold_eater_window_root = 0;
static uintptr_t g_gold_eater_modal_filter_panel = 0;
static uintptr_t g_gold_eater_modal_filter_root = 0;
static uintptr_t g_gold_eater_window_title = 0;
static uintptr_t g_gold_eater_window_body = 0;
static uintptr_t g_gold_eater_window_close_button = 0;
static uintptr_t g_gold_eater_wheel_base_panel = 0;
static uintptr_t g_gold_eater_wheel_highlight_panels[ARCANE_GOLD_EATER_REWARD_COUNT];
static uintptr_t g_gold_eater_spin_panel = 0;
static uintptr_t g_gold_eater_status_label = 0;
static uintptr_t g_gold_eater_cost_label = 0;
static uint8_t g_gold_eater_window_dragging = 0;
static int16_t g_gold_eater_window_drag_offset_x = 0;
static int16_t g_gold_eater_window_drag_offset_y = 0;
static uint32_t g_gold_eater_selected_index = ARCANE_GOLD_EATER_NO_REWARD_INDEX;
static ArcaneGoldEaterRewardSlot g_gold_eater_rewards[ARCANE_GOLD_EATER_REWARD_COUNT];
static const uint16_t g_gold_eater_wheel_image_descriptor[4] = {
    0,
    0,
    ARCANE_GOLD_EATER_WHEEL_SIZE,
    ARCANE_GOLD_EATER_WHEEL_SIZE,
};

static void arcane_gold_eater_format_gold(uint32_t cost, char* buffer, size_t buffer_size)
{
    char digits[16];
    char grouped[24];
    int digit_count;
    int source_index;
    int target_index;

    if (buffer == NULL || buffer_size == 0)
    {
        return;
    }

    snprintf(digits, sizeof(digits), "%u", cost);
    digits[sizeof(digits) - 1] = '\0';
    digit_count = (int)strlen(digits);
    target_index = 0;
    for (source_index = 0; source_index < digit_count && target_index < (int)sizeof(grouped) - 1; ++source_index)
    {
        if (source_index != 0 && ((digit_count - source_index) % 3) == 0 && target_index < (int)sizeof(grouped) - 1)
        {
            grouped[target_index++] = ',';
        }
        grouped[target_index++] = digits[source_index];
    }
    grouped[target_index] = '\0';

    snprintf(buffer, buffer_size, "Spin Cost: %s Gold", grouped);
    buffer[buffer_size - 1] = '\0';
}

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

static char* arcane_prepare_sent_packet(char* packet)
{
    char* rewritten;
    char* delphi_packet;

    if (packet == NULL)
    {
        return NULL;
    }

    rewritten = arcane_rewrite_sent_packet_alloc(packet);
    if (rewritten != NULL)
    {
        delphi_packet = arcane_make_delphi_string(rewritten);
        arcane_free_rust_c_string(rewritten);
        if (delphi_packet != NULL)
        {
            arcane_capture_sent_packet(delphi_packet);
            return delphi_packet;
        }
    }

    arcane_rewrite_sent_packet(packet);
    arcane_capture_sent_packet(packet);
    return NULL;
}

__declspec(naked) void arcane_packet_send_hook(void)
{
    __asm
    {
        mov eax, dword ptr[esp + 28]
        push eax
        call arcane_prepare_sent_packet
        add esp, 4
        test eax, eax
        jz done
        mov dword ptr[esp + 28], eax
    done:
        ret
    }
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

static void arcane_native_set_widget_visible(uintptr_t set_visible_fn, uintptr_t widget, uint8_t visible)
{
    if (set_visible_fn == 0 || widget == 0)
    {
        return;
    }

    __asm
    {
        mov dl, visible
        mov eax, widget
        call set_visible_fn
    }
}

static void arcane_community_quest_pack_rect(
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom,
    uint32_t* rect)
{
    rect[0] = ((uint32_t)(uint16_t)left) | ((uint32_t)(uint16_t)top << 16);
    rect[1] = ((uint32_t)(uint16_t)right) | ((uint32_t)(uint16_t)bottom << 16);
}

static uint8_t arcane_community_quest_read_widget_local_rect(
    uintptr_t widget,
    int32_t* left,
    int32_t* top,
    int32_t* right,
    int32_t* bottom)
{
    uint32_t rect_start;
    uint32_t rect_end;

    if (widget == 0 || left == NULL || top == NULL || right == NULL || bottom == NULL)
    {
        return 0;
    }

    rect_start = *(uint32_t*)(widget + 0x10);
    rect_end = *(uint32_t*)(widget + 0x14);
    *left = (int32_t)(int16_t)(rect_start & 0xFFFFu);
    *top = (int32_t)(int16_t)(rect_start >> 16);
    *right = (int32_t)(int16_t)(rect_end & 0xFFFFu);
    *bottom = (int32_t)(int16_t)(rect_end >> 16);
    return *right > *left && *bottom > *top;
}

static uint8_t arcane_community_quest_read_widget_absolute_rect(
    uintptr_t widget,
    int32_t* left,
    int32_t* top,
    int32_t* right,
    int32_t* bottom)
{
    uintptr_t parent;
    uintptr_t current;
    uint32_t depth;
    int32_t local_left;
    int32_t local_top;
    int32_t local_right;
    int32_t local_bottom;
    int32_t absolute_left;
    int32_t absolute_top;
    int32_t width;
    int32_t height;

    if (!arcane_community_quest_read_widget_local_rect(widget, &local_left, &local_top, &local_right, &local_bottom))
    {
        return 0;
    }

    absolute_left = local_left;
    absolute_top = local_top;
    width = local_right - local_left;
    height = local_bottom - local_top;
    current = widget;
    parent = *(uintptr_t*)(current + 0x08);
    depth = 0;
    while (parent != 0 && parent != current && depth < 16)
    {
        if (!arcane_community_quest_read_widget_local_rect(parent, &local_left, &local_top, &local_right, &local_bottom))
        {
            break;
        }

        absolute_left += local_left;
        absolute_top += local_top;
        current = parent;
        parent = *(uintptr_t*)(current + 0x08);
        ++depth;
    }

    *left = absolute_left;
    *top = absolute_top;
    *right = absolute_left + width;
    *bottom = absolute_top + height;
    return *right > *left && *bottom > *top;
}

static uint8_t arcane_community_quest_read_widget_parent_absolute_origin(
    uintptr_t widget,
    int32_t* left,
    int32_t* top)
{
    uintptr_t parent;
    int32_t parent_left;
    int32_t parent_top;
    int32_t parent_right;
    int32_t parent_bottom;

    if (left == NULL || top == NULL)
    {
        return 0;
    }

    *left = 0;
    *top = 0;
    if (widget == 0)
    {
        return 0;
    }

    parent = *(uintptr_t*)(widget + 0x08);
    if (parent == 0)
    {
        return 1;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(parent, &parent_left, &parent_top, &parent_right, &parent_bottom))
    {
        return 0;
    }

    *left = parent_left;
    *top = parent_top;
    return 1;
}

static uint8_t arcane_community_quest_read_native_mouse_position(int32_t* mouse_x, int32_t* mouse_y)
{
    uintptr_t exe_base;
    uintptr_t get_mouse_position_fn;
    uint32_t packed_position;

    if (mouse_x == NULL || mouse_y == NULL)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    get_mouse_position_fn = exe_base + ARCANE_COMMUNITY_QUEST_GET_MOUSE_POSITION_RVA;
    packed_position = 0;
    __asm
    {
        call get_mouse_position_fn
        mov packed_position, eax
    }

    *mouse_x = (int32_t)(int16_t)(packed_position & 0xFFFFu);
    *mouse_y = (int32_t)(int16_t)(packed_position >> 16);
    return 1;
}

static void arcane_community_quest_set_bounds(uintptr_t widget, int16_t left, int16_t top, int16_t right, int16_t bottom)
{
    uintptr_t exe_base;
    uintptr_t set_bounds_fn;
    uint32_t rect[2];

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || widget == 0)
    {
        return;
    }

    arcane_community_quest_pack_rect(left, top, right, bottom, rect);
    set_bounds_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA;
    __asm
    {
        mov eax, widget
        lea edx, rect
        call set_bounds_fn
    }
}

static uintptr_t arcane_community_quest_construct_widget(uintptr_t class_rva, uintptr_t ctor_rva, uintptr_t parent_widget)
{
    uintptr_t exe_base;
    uintptr_t class_ptr;
    uintptr_t ctor_fn;
    uintptr_t widget;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || parent_widget == 0)
    {
        return 0;
    }

    class_ptr = *(uintptr_t*)(exe_base + class_rva);
    ctor_fn = exe_base + ctor_rva;
    widget = 0;
    if (class_ptr == 0 || ctor_fn == 0)
    {
        return 0;
    }

    __asm
    {
        mov ecx, parent_widget
        mov dl, 1
        mov eax, class_ptr
        call ctor_fn
        mov widget, eax
    }

    return widget;
}

static void arcane_community_quest_apply_panel_skin(
    uintptr_t panel,
    uint32_t sheet,
    uintptr_t descriptor_ptr_rva,
    uintptr_t stretch_ptr_rva)
{
    uintptr_t exe_base;
    uintptr_t set_mode_fn;
    uintptr_t set_image_fn;
    uintptr_t set_stretch_fn;
    uintptr_t descriptor;
    uintptr_t stretch_descriptor;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || panel == 0)
    {
        return;
    }

    set_mode_fn = exe_base + ARCANE_COMMUNITY_QUEST_PANEL_SET_MODE_RVA;
    set_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    set_stretch_fn = exe_base + ARCANE_COMMUNITY_QUEST_PANEL_SET_STRETCH_RVA;
    descriptor = *(uintptr_t*)(exe_base + descriptor_ptr_rva);
    stretch_descriptor = *(uintptr_t*)(exe_base + stretch_ptr_rva);

    *(uint32_t*)(panel + 0x51) = sheet;
    if (descriptor != 0)
    {
        __asm
        {
            mov ecx, descriptor
            xor edx, edx
            mov eax, panel
            call set_image_fn
        }
    }

    __asm
    {
        mov dl, 5
        mov eax, panel
        call set_mode_fn
    }

    if (stretch_descriptor != 0)
    {
        __asm
        {
            mov edx, stretch_descriptor
            mov eax, panel
            call set_stretch_fn
        }
    }
}

static void arcane_community_quest_assign_label_text(uintptr_t label, const char* text)
{
    uintptr_t exe_base;
    char* delphi_text;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || label == 0)
    {
        return;
    }

    delphi_text = arcane_make_delphi_string(text != NULL ? text : "");
    if (delphi_text == NULL)
    {
        return;
    }

    arcane_native_assign_ansi_string(
        (void*)(exe_base + ARCANE_TEW_ANSI_ASSIGN_RVA),
        label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_FIELD_OFFSET,
        delphi_text);
}

static uintptr_t arcane_community_quest_create_panel(
    uintptr_t parent_widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom,
    uintptr_t descriptor_ptr_rva,
    uintptr_t stretch_ptr_rva)
{
    uintptr_t panel;
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    panel = arcane_community_quest_construct_widget(
        ARCANE_TEW_PANEL_CLASS_RVA,
        ARCANE_TEW_PANEL_CTOR_RVA,
        parent_widget);
    if (panel == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(panel, left, top, right, bottom);
    arcane_community_quest_apply_panel_skin(
        panel,
        ARCANE_COMMUNITY_QUEST_FRAME_SHEET,
        descriptor_ptr_rva,
        stretch_ptr_rva);

    exe_base = arcane_main_module_base();
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, panel, 1);
    return panel;
}

static void arcane_gold_eater_apply_image_panel(uintptr_t panel, uint32_t sheet)
{
    uintptr_t exe_base;
    uintptr_t set_mode_fn;
    uintptr_t set_state_count_fn;
    uintptr_t set_image_fn;
    uintptr_t set_image_size_fn;
    uintptr_t descriptor;
    uint32_t image_size;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || panel == 0)
    {
        return;
    }

    set_mode_fn = exe_base + ARCANE_COMMUNITY_QUEST_PANEL_SET_MODE_RVA;
    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    set_image_size_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_IMAGE_SIZE_RVA;
    descriptor = (uintptr_t)&g_gold_eater_wheel_image_descriptor[0];
    image_size = (ARCANE_GOLD_EATER_WHEEL_SIZE << 16) | ARCANE_GOLD_EATER_WHEEL_SIZE;

    *(uint32_t*)(panel + 0x51) = sheet;
    *(uint32_t*)(panel + 0x41) = 0xFFFFFFFFu;

    __asm
    {
        mov edx, image_size
        mov eax, panel
        call set_image_size_fn
    }

    __asm
    {
        xor edx, edx
        mov dx, 1
        mov eax, panel
        call set_state_count_fn
    }

    __asm
    {
        xor edx, edx
        mov eax, panel
        call set_mode_fn
    }

    __asm
    {
        mov ecx, descriptor
        xor edx, edx
        mov eax, panel
        call set_image_fn
    }
}

static uintptr_t arcane_gold_eater_create_image_panel(
    uintptr_t parent_widget,
    uint32_t sheet)
{
    uintptr_t panel;
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    panel = arcane_community_quest_construct_widget(
        ARCANE_TEW_PANEL_CLASS_RVA,
        ARCANE_TEW_PANEL_CTOR_RVA,
        parent_widget);
    if (panel == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(
        panel,
        ARCANE_GOLD_EATER_WHEEL_LEFT,
        ARCANE_GOLD_EATER_WHEEL_TOP,
        ARCANE_GOLD_EATER_WHEEL_LEFT + ARCANE_GOLD_EATER_WHEEL_SIZE,
        ARCANE_GOLD_EATER_WHEEL_TOP + ARCANE_GOLD_EATER_WHEEL_SIZE);
    arcane_gold_eater_apply_image_panel(panel, sheet);

    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, panel, 1);
    }
    return panel;
}

static void arcane_gold_eater_read_modal_area(
    uintptr_t parent_widget,
    int16_t* width,
    int16_t* height)
{
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;

    if (width == NULL || height == NULL)
    {
        return;
    }

    *width = ARCANE_GOLD_EATER_MODAL_FILTER_FALLBACK_WIDTH;
    *height = ARCANE_GOLD_EATER_MODAL_FILTER_FALLBACK_HEIGHT;
    if (parent_widget == 0)
    {
        return;
    }

    if (arcane_community_quest_read_widget_local_rect(parent_widget, &left, &top, &right, &bottom) &&
        right > left &&
        bottom > top)
    {
        *width = (int16_t)(right - left);
        *height = (int16_t)(bottom - top);
    }
}

static void arcane_gold_eater_center_window(
    uintptr_t parent_widget,
    int16_t* left,
    int16_t* top,
    int16_t* right,
    int16_t* bottom)
{
    int16_t modal_width;
    int16_t modal_height;
    int32_t centered_left;
    int32_t centered_top;

    if (left == NULL || top == NULL || right == NULL || bottom == NULL)
    {
        return;
    }

    arcane_gold_eater_read_modal_area(parent_widget, &modal_width, &modal_height);
    centered_left = ((int32_t)modal_width - ARCANE_GOLD_EATER_WINDOW_WIDTH) / 2;
    centered_top = ((int32_t)modal_height - ARCANE_GOLD_EATER_WINDOW_HEIGHT) / 2;
    if (centered_left < 0)
    {
        centered_left = 0;
    }
    if (centered_top < 0)
    {
        centered_top = 0;
    }

    *left = (int16_t)centered_left;
    *top = (int16_t)centered_top;
    *right = (int16_t)(centered_left + ARCANE_GOLD_EATER_WINDOW_WIDTH);
    *bottom = (int16_t)(centered_top + ARCANE_GOLD_EATER_WINDOW_HEIGHT);
}

static uintptr_t arcane_gold_eater_create_modal_filter(uintptr_t root_widget, uintptr_t parent_widget)
{
    uintptr_t panel;
    int16_t modal_width;
    int16_t modal_height;

    if (root_widget == 0 || parent_widget == 0)
    {
        return 0;
    }
    if (g_gold_eater_modal_filter_panel != 0 && g_gold_eater_modal_filter_root == root_widget)
    {
        return g_gold_eater_modal_filter_panel;
    }

    arcane_gold_eater_read_modal_area(parent_widget, &modal_width, &modal_height);
    panel = arcane_community_quest_create_panel(
        parent_widget,
        0,
        0,
        modal_width,
        modal_height,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    if (panel == 0)
    {
        return 0;
    }

    *(uint32_t*)(panel + 0x41) = ARCANE_GOLD_EATER_MODAL_FILTER_TINT;
    g_gold_eater_modal_filter_panel = panel;
    g_gold_eater_modal_filter_root = root_widget;
    return panel;
}

static void arcane_gold_eater_set_modal_filter_visible(uintptr_t set_visible_fn, uint8_t visible)
{
    uintptr_t parent_widget;
    int16_t modal_width;
    int16_t modal_height;

    if (g_gold_eater_modal_filter_panel == 0)
    {
        return;
    }

    parent_widget = *(uintptr_t*)(g_gold_eater_modal_filter_panel + 0x08);
    if (parent_widget != 0)
    {
        arcane_gold_eater_read_modal_area(parent_widget, &modal_width, &modal_height);
        arcane_community_quest_set_bounds(
            g_gold_eater_modal_filter_panel,
            0,
            0,
            modal_width,
            modal_height);
    }
    arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_modal_filter_panel, visible);
}

static uint8_t arcane_community_quest_read_window_rect(
    int16_t* left,
    int16_t* top,
    int16_t* right,
    int16_t* bottom)
{
    int32_t absolute_left;
    int32_t absolute_top;
    int32_t absolute_right;
    int32_t absolute_bottom;

    if (g_community_quest_window == 0 || left == NULL || top == NULL || right == NULL || bottom == NULL)
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(
        g_community_quest_window,
        &absolute_left,
        &absolute_top,
        &absolute_right,
        &absolute_bottom))
    {
        return 0;
    }

    *left = (int16_t)absolute_left;
    *top = (int16_t)absolute_top;
    *right = (int16_t)absolute_right;
    *bottom = (int16_t)absolute_bottom;
    return *right > *left && *bottom > *top;
}

static uintptr_t arcane_community_quest_create_label(
    uintptr_t parent_widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom,
    uint32_t color,
    const char* text)
{
    uintptr_t label;
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint8_t* style;
    uint16_t* text_rect;
    int16_t width;
    int16_t height;

    label = arcane_community_quest_construct_widget(
        ARCANE_TEW_LABELS_CLASS_RVA,
        ARCANE_TEW_LABELS_CTOR_RVA,
        parent_widget);
    if (label == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(label, left, top, right, bottom);
    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = 1;
    style[1] = 0xFF;
    *(uint32_t*)(style + 2) = color;
    *(uint32_t*)(style + 6) = 0xFF292523u;
    style[10] = 1;

    width = (int16_t)(right - left);
    height = (int16_t)(bottom - top);
    text_rect = (uint16_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_RECT_OFFSET);
    text_rect[0] = 1;
    text_rect[1] = 1;
    text_rect[2] = (uint16_t)(width > 2 ? width - 2 : width);
    text_rect[3] = (uint16_t)(height > 2 ? height - 2 : height);
    *(uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_RECT_OFFSET + 0x0C) = 1;

    arcane_community_quest_assign_label_text(label, text);
    exe_base = arcane_main_module_base();
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, label, 1);
    return label;
}

static void arcane_community_quest_set_label_color(uintptr_t label, uint32_t color)
{
    uint8_t* style;

    if (label == 0)
    {
        return;
    }

    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    *(uint32_t*)(style + 2) = color;
}

static uint8_t arcane_map_boss_read_minimap_anchor(
    uintptr_t* out_parent,
    int16_t* out_left,
    int16_t* out_top,
    int16_t* out_right,
    int16_t* out_bottom)
{
    uintptr_t exe_base;
    uintptr_t minimap;
    uintptr_t parent;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;

    if (out_parent == NULL || out_left == NULL || out_top == NULL || out_right == NULL || out_bottom == NULL)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    minimap = *(uintptr_t*)(exe_base + ARCANE_MAP_BOSS_MINIMAP_WIDGET_GLOBAL_RVA);
    if (minimap == 0 || *(uint8_t*)(minimap + 0x18) == 0)
    {
        return 0;
    }

    parent = *(uintptr_t*)(minimap + 0x08);
    if (parent == 0)
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_local_rect(minimap, &left, &top, &right, &bottom))
    {
        return 0;
    }
    if (right <= left || bottom <= top)
    {
        return 0;
    }

    *out_parent = parent;
    *out_left = (int16_t)left;
    *out_top = (int16_t)top;
    *out_right = (int16_t)right;
    *out_bottom = (int16_t)bottom;
    return 1;
}

static void arcane_map_boss_set_cached_widget_visible(uint8_t visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, g_map_boss_widget, visible);
    arcane_native_set_widget_visible(set_visible_fn, g_map_boss_widget_label, visible);
}

static uintptr_t arcane_create_map_boss_widget(uintptr_t parent_widget)
{
    uintptr_t panel;
    uintptr_t label;

    if (parent_widget == 0)
    {
        return 0;
    }
    if (g_map_boss_widget != 0 && g_map_boss_widget_root == parent_widget)
    {
        return g_map_boss_widget;
    }

    if (g_map_boss_widget != 0)
    {
        arcane_map_boss_set_cached_widget_visible(0);
    }
    g_map_boss_widget = 0;
    g_map_boss_widget_root = 0;
    g_map_boss_widget_label = 0;

    panel = arcane_community_quest_create_panel(
        parent_widget,
        0,
        0,
        ARCANE_MAP_BOSS_WIDGET_WIDTH,
        ARCANE_MAP_BOSS_WIDGET_HEIGHT,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    if (panel == 0)
    {
        return 0;
    }

    label = arcane_community_quest_create_label(
        panel,
        ARCANE_MAP_BOSS_LABEL_PADDING_X,
        ARCANE_MAP_BOSS_LABEL_PADDING_Y,
        ARCANE_MAP_BOSS_WIDGET_WIDTH - ARCANE_MAP_BOSS_LABEL_PADDING_X,
        ARCANE_MAP_BOSS_WIDGET_HEIGHT - ARCANE_MAP_BOSS_LABEL_PADDING_Y,
        ARCANE_MAP_BOSS_TEXT_COLOR,
        "");
    if (label == 0)
    {
        arcane_native_set_widget_visible(
            arcane_main_module_base() + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA,
            panel,
            0);
        return 0;
    }

    g_map_boss_widget = panel;
    g_map_boss_widget_root = parent_widget;
    g_map_boss_widget_label = label;
    arcane_map_boss_set_cached_widget_visible(0);
    return panel;
}

static uint8_t arcane_sync_map_boss_widget_bounds(void)
{
    uintptr_t parent_widget;
    int16_t minimap_left;
    int16_t minimap_top;
    int16_t minimap_right;
    int16_t minimap_bottom;
    int16_t widget_left;
    int16_t widget_top;
    int16_t widget_right;
    int16_t widget_bottom;

    if (!arcane_map_boss_read_minimap_anchor(
            &parent_widget,
            &minimap_left,
            &minimap_top,
            &minimap_right,
            &minimap_bottom))
    {
        return 0;
    }

    if (arcane_create_map_boss_widget(parent_widget) == 0)
    {
        return 0;
    }

    widget_right = (int16_t)(minimap_left - ARCANE_MAP_BOSS_WIDGET_GAP);
    widget_left = (int16_t)(widget_right - ARCANE_MAP_BOSS_WIDGET_WIDTH);
    if (widget_left < ARCANE_MAP_BOSS_WIDGET_MIN_LEFT)
    {
        widget_left = ARCANE_MAP_BOSS_WIDGET_MIN_LEFT;
        widget_right = (int16_t)(widget_left + ARCANE_MAP_BOSS_WIDGET_WIDTH);
    }

    widget_top = (int16_t)(minimap_top + ARCANE_MAP_BOSS_WIDGET_TOP_INSET);
    widget_bottom = (int16_t)(widget_top + ARCANE_MAP_BOSS_WIDGET_HEIGHT);
    arcane_community_quest_set_bounds(
        g_map_boss_widget,
        widget_left,
        widget_top,
        widget_right,
        widget_bottom);
    return 1;
}

__declspec(dllexport) int arcane_hide_map_boss_widget(void)
{
    __try
    {
        arcane_map_boss_set_cached_widget_visible(0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_map_boss_widget_text(const char* text, int visible)
{
    __try
    {
        if (visible == 0 || text == NULL || text[0] == '\0')
        {
            return arcane_hide_map_boss_widget();
        }

        if (!arcane_sync_map_boss_widget_bounds())
        {
            return 0;
        }

        arcane_community_quest_assign_label_text(g_map_boss_widget_label, text);
        arcane_map_boss_set_cached_widget_visible(1);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static uintptr_t arcane_community_quest_create_reward_slot(
    uintptr_t parent_widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    uintptr_t slot;
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    slot = arcane_community_quest_construct_widget(
        ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA,
        ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA,
        parent_widget);
    if (slot == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(slot, left, top, right, bottom);
    exe_base = arcane_main_module_base();
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    *(uint32_t*)(slot + 0x41) = 0xFFFFFFFFu;
    *(uint32_t*)(slot + 0x60) = 0;
    *(uint8_t*)(slot + 0x8C) = 1;
    arcane_native_set_widget_visible(set_visible_fn, slot, 1);
    return slot;
}

static uintptr_t arcane_community_quest_lookup_card_from(
    uintptr_t data_list_rva,
    uintptr_t lookup_rva,
    uint32_t card_id)
{
    uintptr_t exe_base;
    uintptr_t lookup_fn;
    uintptr_t card_list_holder;
    uintptr_t card_list;
    uintptr_t card_data;

    if (card_id == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    __try
    {
        lookup_fn = exe_base + lookup_rva;
        card_list_holder = *(const uintptr_t*)(exe_base + data_list_rva);
        card_list = card_list_holder != 0 ? *(const uintptr_t*)card_list_holder : 0;
        if (lookup_fn == 0 || card_list == 0)
        {
            return 0;
        }

        card_data = 0;
        __asm
        {
            mov eax, card_list
            mov edx, card_id
            call lookup_fn
            mov card_data, eax
        }

        return card_data;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static uintptr_t arcane_community_quest_lookup_buff_card(uint32_t buff_card_id)
{
    return arcane_community_quest_lookup_card_from(
        ARCANE_COMMUNITY_QUEST_CARD_DATA_LIST_RVA,
        ARCANE_COMMUNITY_QUEST_CARD_LOOKUP_RVA,
        buff_card_id);
}

static void arcane_community_quest_patch_custom_buff_card_info(uintptr_t card_data)
{
    uint16_t card_id;

    if (card_data == 0)
    {
        return;
    }

    card_id = *(uint16_t*)card_data;
    if (card_id != 5023u && card_id != 5024u && card_id != 5025u)
    {
        return;
    }

    /*
     * The stock information panel uses a signed 16-bit seconds field here,
     * so it cannot render a 24-hour community reward duration correctly.
     * Hide that stock line; the custom description and live buff packet carry
     * the day/until-reset duration.
     */
    *(uint16_t*)(card_data + ARCANE_COMMUNITY_QUEST_CARD_INFO_DURATION_OFFSET) = 0;
}

static uint32_t arcane_community_quest_stock_fallback_buff_card_id(uint32_t buff_card_id)
{
    switch (buff_card_id)
    {
    case 5023:
        return 360;
    case 5024:
        return 4267;
    case 5025:
        return 4265;
    default:
        return 0;
    }
}

static void arcane_community_quest_release_reward_slot(uintptr_t slot_data)
{
    uintptr_t exe_base;
    uintptr_t release_fn;

    if (slot_data == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    release_fn = exe_base + ARCANE_COMMUNITY_QUEST_SLOT_RELEASE_RVA;
    __asm
    {
        push slot_data
        call release_fn
        pop ecx
    }
}

static void arcane_community_quest_clear_reward_buff_slot(ArcaneCommunityQuestRowWidgets* row)
{
    uintptr_t exe_base;
    uintptr_t reward_slot;
    uintptr_t set_interactive_fn;
    uintptr_t slot_data;
    uint8_t* slot;

    if (row == NULL || row->reward_slot == 0)
    {
        return;
    }

    reward_slot = row->reward_slot;
    slot = (uint8_t*)(reward_slot + ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET);
    slot_data = *(uintptr_t*)slot;
    if (slot_data != 0)
    {
        arcane_community_quest_release_reward_slot(slot_data);
    }

    memset(slot, 0, 0x20);
    row->reward_slot_data = 0;
    row->reward_buff_card_id = 0;

    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
        __asm
        {
            xor edx, edx
            mov eax, reward_slot
            call set_interactive_fn
        }
    }

    *(uint32_t*)(reward_slot + 0x41) = 0xFFFFFFFFu;
    *(uint8_t*)(reward_slot + 0x8C) = 0;
    *(uint8_t*)(reward_slot + 0xD0) = 0;
    *(uint8_t*)(reward_slot + 0x19) = 0;
}

static int arcane_community_quest_configure_reward_buff_slot(
    ArcaneCommunityQuestRowWidgets* row,
    uint32_t reward_buff_card_id)
{
    uintptr_t exe_base;
    uintptr_t card_data;
    uintptr_t reward_slot;
    uintptr_t slot_context;
    uintptr_t init_slot_fn;
    uintptr_t set_interactive_fn;
    uintptr_t slot_data;
    uint8_t* slot;
    uint32_t slot_aux;
    uint32_t fallback_buff_card_id;

    if (row == NULL || row->reward_slot == 0 || reward_buff_card_id == 0)
    {
        arcane_community_quest_clear_reward_buff_slot(row);
        return 0;
    }

    arcane_community_quest_clear_reward_buff_slot(row);

    card_data = arcane_community_quest_lookup_buff_card(reward_buff_card_id);
    if (card_data == 0)
    {
        fallback_buff_card_id = arcane_community_quest_stock_fallback_buff_card_id(reward_buff_card_id);
        if (fallback_buff_card_id != 0)
        {
            card_data = arcane_community_quest_lookup_buff_card(fallback_buff_card_id);
            if (card_data != 0)
            {
                reward_buff_card_id = fallback_buff_card_id;
            }
        }
        if (card_data == 0)
        {
            return 0;
        }
    }
    arcane_community_quest_patch_custom_buff_card_info(card_data);

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    slot_context = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_SLOT_CONTEXT_PTR_RVA);
    if (slot_context == 0)
    {
        return 0;
    }

    reward_slot = row->reward_slot;
    slot = (uint8_t*)(reward_slot + ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET);
    *(uint32_t*)(reward_slot + 0x60) = 0;
    *(uint8_t*)(reward_slot + 0xB4) = 9;
    *(uint16_t*)(reward_slot + 0xB6) = 0;
    *(uint16_t*)(reward_slot + 0xB8) = *(uint16_t*)card_data;

    init_slot_fn = exe_base + ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA;
    slot_aux = *(uint16_t*)(card_data + 0xB0);
    __asm
    {
        push slot_aux
        mov edx, slot
        mov ecx, card_data
        mov eax, slot_context
        call init_slot_fn
    }

    slot_data = *(uintptr_t*)slot;
    if (slot_data == 0)
    {
        return 0;
    }

    *(uint16_t*)(slot_data + 0x20) = 0xFFFFu;
    *(uint8_t*)(slot_data + 0x36) = 10;
    *(uint32_t*)(reward_slot + 0x41) = 0xFFFFFFFFu;
    *(uint32_t*)(reward_slot + 0xC0) = *(uint32_t*)(reward_slot + 0xBC);

    set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
    __asm
    {
        mov edx, 1
        mov eax, reward_slot
        call set_interactive_fn
    }

    row->reward_slot_data = slot_data;
    row->reward_buff_card_id = reward_buff_card_id;
    *(uint8_t*)(reward_slot + 0x8C) = 1;
    *(uint8_t*)(reward_slot + 0xD0) = 0;
    *(uint8_t*)(reward_slot + 0x19) = 1;
    return 1;
}

static void arcane_community_quest_configure_close_button(uintptr_t button)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t descriptor_base;
    uint16_t state_index;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
    {
        return;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    descriptor_base = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_CLOSE_DESC_PTR_RVA);
    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_FRAME_SHEET;
    __asm
    {
        mov dx, 3
        mov eax, button
        call set_state_count_fn
    }

    if (descriptor_base != 0)
    {
        for (state_index = 0; state_index < 3; ++state_index)
        {
            __asm
            {
                mov ecx, descriptor_base
                mov dx, state_index
                mov eax, button
                call set_state_image_fn
            }
            descriptor_base += 8;
        }
    }

    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
    *(uintptr_t*)(button + 0xBC) = g_community_quest_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_community_quest_window_close_handler;
}

static uintptr_t arcane_create_community_quest_window(uintptr_t root_widget)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t set_visible_fn;
    uintptr_t close_button;
    uint32_t row_index;
    int16_t row_top;
    ArcaneCommunityQuestRowWidgets* row;

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_community_quest_window != 0 && g_community_quest_window_root == root_widget)
    {
        return g_community_quest_window;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    parent_widget = *(uintptr_t*)(root_widget + 0x08);
    if (parent_widget == 0)
    {
        parent_widget = root_widget;
    }

    g_community_quest_window = arcane_community_quest_create_panel(
        parent_widget,
        ARCANE_COMMUNITY_QUEST_WINDOW_LEFT,
        ARCANE_COMMUNITY_QUEST_WINDOW_TOP,
        ARCANE_COMMUNITY_QUEST_WINDOW_LEFT + ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH,
        ARCANE_COMMUNITY_QUEST_WINDOW_TOP + ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT,
        ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA);
    if (g_community_quest_window == 0)
    {
        return 0;
    }
    g_community_quest_window_root = root_widget;

    g_community_quest_window_title = arcane_community_quest_create_label(
        g_community_quest_window,
        8,
        5,
        ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 34,
        24,
        0xFFFFFFFFu,
        "Community mission");

    close_button = arcane_community_quest_construct_widget(
        ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
        ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA,
        g_community_quest_window);
    g_community_quest_window_close_button = close_button;
    if (close_button != 0)
    {
        arcane_community_quest_set_bounds(
            close_button,
            ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 24,
            4,
            ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 4,
            24);
        arcane_community_quest_configure_close_button(close_button);
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, close_button, 1);
    }

    g_community_quest_window_header = arcane_community_quest_create_panel(
        g_community_quest_window,
        8,
        31,
        ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 8,
        60,
        ARCANE_COMMUNITY_QUEST_HEADER_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    g_community_quest_window_task_tab_panel = arcane_community_quest_create_panel(
        g_community_quest_window,
        ARCANE_COMMUNITY_QUEST_TASK_TAB_LEFT,
        ARCANE_COMMUNITY_QUEST_TAB_TOP,
        ARCANE_COMMUNITY_QUEST_TASK_TAB_RIGHT,
        58,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    g_community_quest_window_personal_tab_panel = arcane_community_quest_create_panel(
        g_community_quest_window,
        ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_LEFT,
        36,
        ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_RIGHT,
        58,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    g_community_quest_window_header_label = arcane_community_quest_create_label(
        g_community_quest_window_task_tab_panel != 0 ? g_community_quest_window_task_tab_panel : g_community_quest_window,
        g_community_quest_window_task_tab_panel != 0 ? 8 : 16,
        g_community_quest_window_task_tab_panel != 0 ? 4 : 37,
        g_community_quest_window_task_tab_panel != 0 ? 84 : 98,
        g_community_quest_window_task_tab_panel != 0 ? 22 : 56,
        ARCANE_COMMUNITY_QUEST_TAB_ACTIVE_TEXT_COLOR,
        "Task List");
    g_community_quest_window_personal_tab_label = arcane_community_quest_create_label(
        g_community_quest_window_personal_tab_panel != 0 ? g_community_quest_window_personal_tab_panel : g_community_quest_window,
        g_community_quest_window_personal_tab_panel != 0 ? 9 : 110,
        g_community_quest_window_personal_tab_panel != 0 ? 4 : 37,
        g_community_quest_window_personal_tab_panel != 0 ? 104 : 220,
        g_community_quest_window_personal_tab_panel != 0 ? 22 : 56,
        ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR,
        "My Progress");

    g_community_quest_window_body = arcane_community_quest_create_panel(
        g_community_quest_window,
        8,
        63,
        ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 8,
        ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT - 8,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    if (g_community_quest_window_body != 0)
    {
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_body, 1);
    }

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row_top = (int16_t)(8 + row_index * 55);
        row = &g_community_quest_rows[row_index];
        row->visible = 0;
        row->reward_buff_card_id = 0;
        row->panel = arcane_community_quest_create_panel(
            g_community_quest_window_body != 0 ? g_community_quest_window_body : g_community_quest_window,
            8,
            row_top,
            ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 34,
            (int16_t)(row_top + 50),
            ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
        row->title_label = arcane_community_quest_create_label(
            row->panel,
            12,
            5,
            390,
            22,
            0xFFFFFFFFu,
            "");
        row->category_label = arcane_community_quest_create_label(
            row->panel,
            12,
            21,
            240,
            37,
            0xFFA28A84u,
            "Daily Tasks");
        row->progress_label = arcane_community_quest_create_label(
            row->panel,
            12,
            35,
            410,
            49,
            0xFF84A2FFu,
            "");
        row->reward_slot = arcane_community_quest_create_reward_slot(
            row->panel,
            ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 82,
            10,
            ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 52,
            40);
    }

    arcane_set_community_quest_window_tab(g_community_quest_active_tab);
    arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, g_community_quest_window, 0);
    return g_community_quest_window;
}

static void arcane_gold_eater_configure_close_button(uintptr_t button)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t descriptor_base;
    uint16_t state_index;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
    {
        return;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    descriptor_base = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_CLOSE_DESC_PTR_RVA);
    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_FRAME_SHEET;
    __asm
    {
        mov dx, 3
        mov eax, button
        call set_state_count_fn
    }

    if (descriptor_base != 0)
    {
        for (state_index = 0; state_index < 3; ++state_index)
        {
            __asm
            {
                mov ecx, descriptor_base
                mov dx, state_index
                mov eax, button
                call set_state_image_fn
            }
            descriptor_base += 8;
        }
    }

    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
    *(uintptr_t*)(button + 0xBC) = g_gold_eater_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_gold_eater_window_close_handler;
}

static uintptr_t arcane_gold_eater_lookup_item(uint32_t item_vnum)
{
    uintptr_t exe_base;
    uintptr_t lookup_fn;
    uintptr_t item_list_holder;
    uintptr_t item_list;
    uintptr_t item_data;

    if (item_vnum == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    __try
    {
        lookup_fn = exe_base + ARCANE_GOLD_EATER_ITEM_LOOKUP_RVA;
        item_list_holder = *(uintptr_t*)(exe_base + ARCANE_GOLD_EATER_ITEM_DATA_LIST_RVA);
        item_list = item_list_holder != 0 ? *(uintptr_t*)item_list_holder : 0;
        if (lookup_fn == 0 || item_list == 0)
        {
            return 0;
        }

        item_data = 0;
        __asm
        {
            mov eax, item_list
            mov edx, item_vnum
            call lookup_fn
            mov item_data, eax
        }

        return item_data;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void arcane_gold_eater_clear_reward_slot(ArcaneGoldEaterRewardSlot* reward)
{
    uintptr_t exe_base;
    uintptr_t set_interactive_fn;
    uintptr_t set_visible_fn;
    uintptr_t slot_widget;
    uintptr_t slot_data;
    uintptr_t slice_panel;
    uint8_t* slot;

    if (reward == NULL || reward->slot == 0)
    {
        return;
    }

    slot_widget = reward->slot;
    slot = (uint8_t*)(slot_widget + ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET);
    slot_data = *(uintptr_t*)slot;
    if (slot_data != 0)
    {
        arcane_community_quest_release_reward_slot(slot_data);
    }

    memset(slot, 0, 0x20);
    *(uint8_t*)(slot_widget + 0xB4) = 0;
    *(uint16_t*)(slot_widget + 0xB6) = 0;
    *(uint16_t*)(slot_widget + 0xB8) = 0;
    *(uint32_t*)(slot_widget + 0xC0) = 0;
    reward->slot_data = 0;
    reward->item_vnum = 0;
    reward->amount = 0;
    reward->tier = 0;
    reward->visible = 0;
    reward->selected = 0;

    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
        __asm
        {
            xor edx, edx
            mov eax, slot_widget
            call set_interactive_fn
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, slot_widget, 0);

        slice_panel = reward->slice_panel;
        if (slice_panel != 0)
        {
            *(uint32_t*)(slice_panel + 0x41) = 0xFFE5D7B7u;
            arcane_native_set_widget_visible(set_visible_fn, slice_panel, 0);
        }
    }

    *(uint32_t*)(slot_widget + 0x41) = 0xFFFFFFFFu;
    *(uint8_t*)(slot_widget + 0x8C) = 0;
    *(uint8_t*)(slot_widget + 0xD0) = 0;
    *(uint8_t*)(slot_widget + 0x19) = 0;
}

static int arcane_gold_eater_configure_reward_slot(
    uint32_t reward_index,
    uint32_t item_vnum,
    uint32_t amount,
    uint32_t tier,
    int selected,
    int visible)
{
    uintptr_t exe_base;
    uintptr_t item_data;
    uintptr_t slot_context;
    uintptr_t init_slot_fn;
    uintptr_t set_interactive_fn;
    uintptr_t set_visible_fn;
    uintptr_t slot_widget;
    uintptr_t slot_data;
    uint8_t* slot;
    uint32_t slot_aux;
    uint16_t display_amount;
    ArcaneGoldEaterRewardSlot* reward;

    if (reward_index >= ARCANE_GOLD_EATER_REWARD_COUNT)
    {
        return 0;
    }

    reward = &g_gold_eater_rewards[reward_index];
    if (reward->slot == 0)
    {
        return 0;
    }

    arcane_gold_eater_clear_reward_slot(reward);
    if (visible == 0 || item_vnum == 0)
    {
        return 1;
    }

    item_data = arcane_gold_eater_lookup_item(item_vnum);
    exe_base = arcane_main_module_base();
    if (exe_base == 0 || item_data == 0)
    {
        return 0;
    }

    slot_context = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_SLOT_CONTEXT_PTR_RVA);
    if (slot_context == 0)
    {
        return 0;
    }

    slot_widget = reward->slot;
    slot = (uint8_t*)(slot_widget + ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET);
    *(uint32_t*)(slot_widget + 0x60) = 0;
    *(uint8_t*)(slot_widget + 0xB4) = ARCANE_GOLD_EATER_REWARD_SLOT_KIND;
    *(uint16_t*)(slot_widget + 0xB6) = *(uint16_t*)(item_data + 0x5Cu);
    *(uint16_t*)(slot_widget + 0xB8) = (uint16_t)item_vnum;

    init_slot_fn = exe_base + ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA;
    slot_aux = *(uint16_t*)(item_data + 0x4Au);
    __asm
    {
        push slot_aux
        mov edx, slot
        mov ecx, item_data
        mov eax, slot_context
        call init_slot_fn
    }

    slot_data = *(uintptr_t*)slot;
    if (slot_data == 0)
    {
        return 0;
    }

    display_amount = amount > 1u ? (amount > 65535u ? 65535u : (uint16_t)amount) : 0xFFFFu;
    *(uint16_t*)(slot_data + 0x20) = display_amount;
    *(uint8_t*)(slot_widget + 0xB4) = ARCANE_GOLD_EATER_REWARD_SLOT_KIND;
    *(uint32_t*)(slot_widget + 0x41) = selected != 0 ? 0xFFFFC95Au : 0xFFFFFFFFu;
    *(uint32_t*)(slot_widget + 0xC0) = *(uint32_t*)(slot_widget + 0xBC);

    set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
    __asm
    {
        mov edx, 1
        mov eax, slot_widget
        call set_interactive_fn
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, slot_widget, 1);

    reward->slot_data = slot_data;
    reward->item_vnum = item_vnum;
    reward->amount = amount;
    reward->tier = tier;
    reward->visible = 1;
    reward->selected = selected != 0 ? 1 : 0;
    *(uint8_t*)(slot_widget + 0x8C) = 1;
    *(uint8_t*)(slot_widget + 0xD0) = 0;
    *(uint8_t*)(slot_widget + 0x19) = 1;
    return 1;
}

static void arcane_gold_eater_set_wheel_highlight(uint32_t selected_index)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t reward_index;

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        uintptr_t panel = g_gold_eater_wheel_highlight_panels[reward_index];
        if (panel == 0)
        {
            continue;
        }

        arcane_native_set_widget_visible(
            set_visible_fn,
            panel,
            reward_index == selected_index ? 1 : 0);
    }
}

static void arcane_gold_eater_set_reward_highlight(uint32_t selected_index)
{
    uint32_t reward_index;

    arcane_gold_eater_set_wheel_highlight(selected_index);
    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        ArcaneGoldEaterRewardSlot* reward = &g_gold_eater_rewards[reward_index];
        uint32_t color = reward_index == selected_index ? 0xFFFFC95Au : 0xFFFFFFFFu;

        reward->selected = reward_index == selected_index ? 1 : 0;
        if (reward->slot != 0)
        {
            *(uint32_t*)(reward->slot + 0x41) = color;
        }
    }
    g_gold_eater_selected_index = selected_index;
}

static uint8_t arcane_gold_eater_rects_intersect(
    int32_t left_a,
    int32_t top_a,
    int32_t right_a,
    int32_t bottom_a,
    int32_t left_b,
    int32_t top_b,
    int32_t right_b,
    int32_t bottom_b)
{
    return left_a < right_b && right_a > left_b && top_a < bottom_b && bottom_a > top_b ? 1 : 0;
}

static uint8_t arcane_gold_eater_point_in_rect(
    int32_t x,
    int32_t y,
    int32_t left,
    int32_t top,
    int32_t right,
    int32_t bottom)
{
    return x >= left && x < right && y >= top && y < bottom ? 1 : 0;
}

static uint8_t arcane_gold_eater_circle_contains_point(
    int32_t mouse_x,
    int32_t mouse_y,
    int32_t left,
    int32_t top,
    int32_t right,
    int32_t bottom)
{
    int32_t center_x = (left + right) / 2;
    int32_t center_y = (top + bottom) / 2;
    int32_t radius = (right - left) / 2;
    int32_t dx = mouse_x - center_x;
    int32_t dy = mouse_y - center_y;

    return dx * dx + dy * dy <= radius * radius ? 1 : 0;
}

static uint8_t arcane_gold_eater_widget_visible_chain(uintptr_t widget)
{
    uint32_t depth = 0;

    while (widget != 0 && depth < 16)
    {
        if (*(uint8_t*)(widget + 0x18) == 0)
        {
            return 0;
        }

        widget = *(uintptr_t*)(widget + 0x08);
        ++depth;
    }

    return depth != 0 ? 1 : 0;
}

static uint8_t arcane_gold_eater_front_widget_overlaps_rect(
    int32_t target_left,
    int32_t target_top,
    int32_t target_right,
    int32_t target_bottom)
{
    uintptr_t parent;
    uintptr_t active_child;
    uintptr_t child_list;
    uintptr_t child_items;
    uintptr_t child;
    uint32_t child_count;
    int32_t gold_index;
    uint32_t child_index;
    int32_t child_left;
    int32_t child_top;
    int32_t child_right;
    int32_t child_bottom;

    if (g_gold_eater_window == 0)
    {
        return 0;
    }

    parent = *(uintptr_t*)(g_gold_eater_window + 0x08);
    if (parent == 0)
    {
        return 0;
    }

    active_child = *(uintptr_t*)(parent + 0x0C);
    if (active_child != 0 &&
        active_child != g_gold_eater_window &&
        arcane_gold_eater_widget_visible_chain(active_child) &&
        arcane_community_quest_read_widget_absolute_rect(
            active_child,
            &child_left,
            &child_top,
            &child_right,
            &child_bottom) &&
        arcane_gold_eater_rects_intersect(
            target_left,
            target_top,
            target_right,
            target_bottom,
            child_left,
            child_top,
            child_right,
            child_bottom))
    {
        return 1;
    }

    child_list = *(uintptr_t*)(parent + 0x20);
    if (child_list == 0)
    {
        return 0;
    }

    child_items = *(uintptr_t*)(child_list + 0x04);
    child_count = *(uint32_t*)(child_list + 0x08);
    if (child_items == 0 || child_count == 0 || child_count > ARCANE_GOLD_EATER_WIDGET_LIST_SANITY_LIMIT)
    {
        return 0;
    }

    gold_index = -1;
    for (child_index = 0; child_index < child_count; ++child_index)
    {
        if (*(uintptr_t*)(child_items + child_index * sizeof(uintptr_t)) == g_gold_eater_window)
        {
            gold_index = (int32_t)child_index;
            break;
        }
    }

    if (gold_index < 0)
    {
        return 0;
    }

    for (child_index = (int32_t)child_count - 1; child_index > gold_index; --child_index)
    {
        child = *(uintptr_t*)(child_items + child_index * sizeof(uintptr_t));
        if (child == 0 || child == g_gold_eater_window || !arcane_gold_eater_widget_visible_chain(child))
        {
            continue;
        }

        if (!arcane_community_quest_read_widget_absolute_rect(
            child,
            &child_left,
            &child_top,
            &child_right,
            &child_bottom))
        {
            continue;
        }

        if (arcane_gold_eater_rects_intersect(
            target_left,
            target_top,
            target_right,
            target_bottom,
            child_left,
            child_top,
            child_right,
            child_bottom))
        {
            return 1;
        }
    }

    return 0;
}

static uintptr_t arcane_create_gold_eater_window(uintptr_t root_widget)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t set_visible_fn;
    uintptr_t close_button;
    uint32_t reward_index;
    int16_t window_left;
    int16_t window_top;
    int16_t window_right;
    int16_t window_bottom;
    static const int16_t reward_positions[ARCANE_GOLD_EATER_REWARD_COUNT][2] = {
        {165, 67}, {225, 87}, {262, 138}, {262, 201}, {225, 252},
        {165, 271}, {105, 252}, {68, 201}, {68, 138}, {105, 87}
    };

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_gold_eater_window != 0 && g_gold_eater_window_root == root_widget)
    {
        return g_gold_eater_window;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    parent_widget = *(uintptr_t*)(root_widget + 0x08);
    if (parent_widget == 0)
    {
        parent_widget = root_widget;
    }

    arcane_gold_eater_create_modal_filter(root_widget, parent_widget);
    arcane_gold_eater_center_window(
        parent_widget,
        &window_left,
        &window_top,
        &window_right,
        &window_bottom);
    g_gold_eater_window = arcane_community_quest_create_panel(
        parent_widget,
        window_left,
        window_top,
        window_right,
        window_bottom,
        ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA);
    if (g_gold_eater_window == 0)
    {
        return 0;
    }
    g_gold_eater_window_root = root_widget;

    g_gold_eater_window_title = arcane_community_quest_create_label(
        g_gold_eater_window,
        8,
        5,
        ARCANE_GOLD_EATER_WINDOW_WIDTH - 34,
        24,
        0xFFFFFFFFu,
        "Fortuna's Wheel");

    close_button = arcane_community_quest_construct_widget(
        ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
        ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA,
        g_gold_eater_window);
    g_gold_eater_window_close_button = close_button;
    if (close_button != 0)
    {
        arcane_community_quest_set_bounds(
            close_button,
            ARCANE_GOLD_EATER_WINDOW_WIDTH - 24,
            4,
            ARCANE_GOLD_EATER_WINDOW_WIDTH - 4,
            24);
        arcane_gold_eater_configure_close_button(close_button);
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, close_button, 1);
    }

    g_gold_eater_window_body = arcane_community_quest_create_panel(
        g_gold_eater_window,
        8,
        31,
        ARCANE_GOLD_EATER_WINDOW_WIDTH - 8,
        ARCANE_GOLD_EATER_WINDOW_HEIGHT - 8,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    if (g_gold_eater_window_body != 0)
    {
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_window_body, 1);
    }

    g_gold_eater_status_label = 0;
    g_gold_eater_cost_label = arcane_community_quest_create_label(
        g_gold_eater_window_body != 0 ? g_gold_eater_window_body : g_gold_eater_window,
        16,
        10,
        350,
        28,
        0xFFFFD46Au,
        "");

    g_gold_eater_wheel_base_panel = arcane_gold_eater_create_image_panel(
        g_gold_eater_window_body != 0 ? g_gold_eater_window_body : g_gold_eater_window,
        ARCANE_GOLD_EATER_WHEEL_SHEET);

    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        g_gold_eater_wheel_highlight_panels[reward_index] = arcane_gold_eater_create_image_panel(
            g_gold_eater_window_body != 0 ? g_gold_eater_window_body : g_gold_eater_window,
            ARCANE_GOLD_EATER_WHEEL_HIGHLIGHT_SHEET_BASE + reward_index * 4u);
        if (g_gold_eater_wheel_highlight_panels[reward_index] != 0)
        {
            set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
            arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_wheel_highlight_panels[reward_index], 0);
        }
    }

    g_gold_eater_spin_panel = arcane_community_quest_create_panel(
        g_gold_eater_window_body != 0 ? g_gold_eater_window_body : g_gold_eater_window,
        ARCANE_GOLD_EATER_SPIN_LEFT,
        ARCANE_GOLD_EATER_SPIN_TOP,
        ARCANE_GOLD_EATER_SPIN_RIGHT,
        ARCANE_GOLD_EATER_SPIN_BOTTOM,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    if (g_gold_eater_spin_panel != 0)
    {
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_spin_panel, 0);
    }

    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        int16_t left = reward_positions[reward_index][0];
        int16_t top = reward_positions[reward_index][1];
        g_gold_eater_rewards[reward_index].slice_panel = 0;
        g_gold_eater_rewards[reward_index].slot = arcane_community_quest_create_reward_slot(
            g_gold_eater_window_body != 0 ? g_gold_eater_window_body : g_gold_eater_window,
            left,
            top,
            (int16_t)(left + 34),
            (int16_t)(top + 34));
        arcane_gold_eater_clear_reward_slot(&g_gold_eater_rewards[reward_index]);
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_window, 0);
    arcane_gold_eater_set_modal_filter_visible(set_visible_fn, 0);
    return g_gold_eater_window;
}

__declspec(dllexport) int arcane_set_gold_eater_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t parent_widget;
    uintptr_t set_visible_fn;
    int16_t window_left;
    int16_t window_top;
    int16_t window_right;
    int16_t window_bottom;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_gold_eater_window(root_widget) == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (visible == 0)
        {
            arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_window, 0);
            arcane_gold_eater_set_modal_filter_visible(set_visible_fn, 0);
            g_gold_eater_window_dragging = 0;
        }
        else
        {
            parent_widget = *(uintptr_t*)(g_gold_eater_window + 0x08);
            if (parent_widget != 0)
            {
                arcane_gold_eater_center_window(
                    parent_widget,
                    &window_left,
                    &window_top,
                    &window_right,
                    &window_bottom);
                arcane_community_quest_set_bounds(
                    g_gold_eater_window,
                    window_left,
                    window_top,
                    window_right,
                    window_bottom);
            }
            arcane_gold_eater_set_modal_filter_visible(set_visible_fn, 1);
            arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_window, 1);
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_hide_existing_gold_eater_window(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        if (g_gold_eater_window != 0)
        {
            set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
            arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_window, 0);
            arcane_gold_eater_set_modal_filter_visible(set_visible_fn, 0);
        }
        g_gold_eater_window_dragging = 0;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_gold_eater_window_dragging = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_clear_gold_eater_rewards(void)
{
    uint32_t reward_index;

    __try
    {
        for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
        {
            arcane_gold_eater_clear_reward_slot(&g_gold_eater_rewards[reward_index]);
        }
        arcane_gold_eater_set_wheel_highlight(ARCANE_GOLD_EATER_NO_REWARD_INDEX);
        g_gold_eater_selected_index = ARCANE_GOLD_EATER_NO_REWARD_INDEX;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_action_mode(int clear_mode)
{
    __try
    {
        if (g_gold_eater_wheel_base_panel == 0)
        {
            return 0;
        }
        arcane_gold_eater_apply_image_panel(
            g_gold_eater_wheel_base_panel,
            clear_mode != 0 ? ARCANE_GOLD_EATER_WHEEL_CLEAR_SHEET : ARCANE_GOLD_EATER_WHEEL_SHEET);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_update_gold_eater_reward(
    uint32_t reward_index,
    uint32_t item_vnum,
    uint32_t amount,
    uint32_t tier,
    int selected,
    int visible)
{
    __try
    {
        if (selected != 0)
        {
            g_gold_eater_selected_index = reward_index;
        }
        return arcane_gold_eater_configure_reward_slot(
            reward_index,
            item_vnum,
            amount,
            tier,
            selected,
            visible);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_highlight_index(uint32_t reward_index)
{
    __try
    {
        if (reward_index >= ARCANE_GOLD_EATER_REWARD_COUNT)
        {
            return 0;
        }
        arcane_gold_eater_set_reward_highlight(reward_index);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_status(const char* status)
{
    __try
    {
        if (g_gold_eater_status_label == 0)
        {
            return 1;
        }
        arcane_community_quest_assign_label_text(g_gold_eater_status_label, status != NULL ? status : "");
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_spin_cost(uint32_t cost)
{
    char buffer[96];

    __try
    {
        if (g_gold_eater_cost_label == 0)
        {
            return 0;
        }
        arcane_gold_eater_format_gold(cost, buffer, sizeof(buffer));
        arcane_community_quest_assign_label_text(g_gold_eater_cost_label, buffer);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_handle_gold_eater_window_key_message(
    uint32_t message,
    uint32_t virtual_key)
{
    __try
    {
        if (message != 0x0100u && message != 0x0104u)
        {
            return 0;
        }
        if (g_gold_eater_window == 0 || *(uint8_t*)(g_gold_eater_window + 0x18) == 0)
        {
            return 0;
        }

        if (virtual_key == 0x1Bu)
        {
            arcane_set_gold_eater_window_visible(0);
            arcane_dispatch_gold_eater_window_closed();
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_handle_gold_eater_window_mouse_message(
    uint32_t message,
    int32_t mouse_x,
    int32_t mouse_y)
{
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int16_t next_left;
    int16_t next_top;
    int32_t parent_left;
    int32_t parent_top;
    int32_t spin_left;
    int32_t spin_top;
    int32_t spin_right;
    int32_t spin_bottom;

    __try
    {
        if (g_gold_eater_window == 0 || *(uint8_t*)(g_gold_eater_window + 0x18) == 0)
        {
            g_gold_eater_window_dragging = 0;
            return 0;
        }
        if (!arcane_community_quest_read_widget_absolute_rect(
            g_gold_eater_window,
            &left,
            &top,
            &right,
            &bottom))
        {
            g_gold_eater_window_dragging = 0;
            return 0;
        }
        if (g_gold_eater_window_dragging == 0 &&
            !arcane_gold_eater_point_in_rect(mouse_x, mouse_y, left, top, right, bottom))
        {
            return 1;
        }

        if (message == 0x0201u && g_gold_eater_spin_panel != 0)
        {
            if (arcane_community_quest_read_widget_absolute_rect(
                g_gold_eater_spin_panel,
                &spin_left,
                &spin_top,
                &spin_right,
                &spin_bottom) &&
                mouse_x >= spin_left &&
                mouse_x < spin_right &&
                mouse_y >= spin_top &&
                mouse_y < spin_bottom &&
                arcane_gold_eater_circle_contains_point(
                    mouse_x,
                    mouse_y,
                    spin_left,
                    spin_top,
                    spin_right,
                    spin_bottom) &&
                !arcane_gold_eater_front_widget_overlaps_rect(
                    spin_left,
                    spin_top,
                    spin_right,
                    spin_bottom))
            {
                arcane_gold_eater_native_spin_clicked();
                return 1;
            }
        }

        if (message == 0x0201u)
        {
            if (mouse_x >= left &&
                mouse_x < right - 28 &&
                mouse_y >= top &&
                mouse_y < top + ARCANE_GOLD_EATER_WINDOW_DRAG_HEIGHT)
            {
                if (arcane_gold_eater_front_widget_overlaps_rect(
                    left,
                    top,
                    right,
                    top + ARCANE_GOLD_EATER_WINDOW_DRAG_HEIGHT))
                {
                    g_gold_eater_window_dragging = 0;
                    return 0;
                }

                g_gold_eater_window_dragging = 1;
                g_gold_eater_window_drag_offset_x = (int16_t)(mouse_x - left);
                g_gold_eater_window_drag_offset_y = (int16_t)(mouse_y - top);
                return 1;
            }
            return 0;
        }

        if (message == 0x0202u)
        {
            if (g_gold_eater_window_dragging != 0)
            {
                g_gold_eater_window_dragging = 0;
                return 1;
            }
            return 0;
        }

        if (message == 0x0200u && g_gold_eater_window_dragging != 0)
        {
            parent_left = 0;
            parent_top = 0;
            arcane_community_quest_read_widget_parent_absolute_origin(
                g_gold_eater_window,
                &parent_left,
                &parent_top);
            next_left = (int16_t)(mouse_x - g_gold_eater_window_drag_offset_x - parent_left);
            next_top = (int16_t)(mouse_y - g_gold_eater_window_drag_offset_y - parent_top);
            arcane_community_quest_set_bounds(
                g_gold_eater_window,
                next_left,
                next_top,
                (int16_t)(next_left + ARCANE_GOLD_EATER_WINDOW_WIDTH),
                (int16_t)(next_top + ARCANE_GOLD_EATER_WINDOW_HEIGHT));
            return 1;
        }

        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_gold_eater_window_dragging = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_set_community_quest_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_community_quest_window(root_widget) == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window, visible != 0 ? 1 : 0);
        if (visible == 0)
        {
            arcane_community_quest_clear_reward_buff_hover_info();
            g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_hide_existing_community_quest_window(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_window == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window, 0);
        arcane_community_quest_clear_reward_buff_hover_info();
        g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        g_community_quest_window_dragging = 0;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_community_quest_window_dragging = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_set_community_quest_window_tab(uint32_t tab_index)
{
    __try
    {
        g_community_quest_active_tab = tab_index != 0 ? 1 : 0;
        arcane_community_quest_set_label_color(
            g_community_quest_window_header_label,
            g_community_quest_active_tab == 0 ? ARCANE_COMMUNITY_QUEST_TAB_ACTIVE_TEXT_COLOR : ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR);
        arcane_community_quest_set_label_color(
            g_community_quest_window_personal_tab_label,
            g_community_quest_active_tab == 1 ? ARCANE_COMMUNITY_QUEST_TAB_ACTIVE_TEXT_COLOR : ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR);
        arcane_community_quest_set_bounds(
            g_community_quest_window_task_tab_panel,
            ARCANE_COMMUNITY_QUEST_TASK_TAB_LEFT,
            g_community_quest_active_tab == 0 ? ARCANE_COMMUNITY_QUEST_TAB_TOP : 36,
            ARCANE_COMMUNITY_QUEST_TASK_TAB_RIGHT,
            58);
        arcane_community_quest_set_bounds(
            g_community_quest_window_personal_tab_panel,
            ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_LEFT,
            g_community_quest_active_tab == 1 ? ARCANE_COMMUNITY_QUEST_TAB_TOP : 36,
            ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_RIGHT,
            58);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_handle_community_quest_window_key_message(
    uint32_t message,
    uint32_t virtual_key)
{
    __try
    {
        if ((message != 0x0100u && message != 0x0104u) || virtual_key != 0x1Bu)
        {
            return 0;
        }
        if (g_community_quest_window == 0 || *(uint8_t*)(g_community_quest_window + 0x18) == 0)
        {
            return 0;
        }

        arcane_set_community_quest_window_visible(0);
        arcane_dispatch_community_quest_window_closed();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_clear_community_quest_window_rows(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t row_index;
    ArcaneCommunityQuestRowWidgets* row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_window == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_community_quest_clear_reward_buff_hover_info();
        g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
        {
            row = &g_community_quest_rows[row_index];
            arcane_native_set_widget_visible(set_visible_fn, row->panel, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->title_label, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->category_label, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->progress_label, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->reward_slot, 0);
            row->visible = 0;
            arcane_community_quest_clear_reward_buff_slot(row);
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_update_community_quest_window_row(
    uint32_t row_index,
    const char* title,
    const char* progress,
    uint32_t reward_buff_card_id,
    int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t set_visible_fn;
    ArcaneCommunityQuestRowWidgets* row;
    int has_reward_slot;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
        {
            return 0;
        }

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_community_quest_window(root_widget) == 0)
        {
            return 0;
        }

        row = &g_community_quest_rows[row_index];
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (visible == 0)
        {
            arcane_native_set_widget_visible(set_visible_fn, row->panel, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->title_label, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->category_label, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->progress_label, 0);
            arcane_native_set_widget_visible(set_visible_fn, row->reward_slot, 0);
            row->visible = 0;
            arcane_community_quest_clear_reward_buff_slot(row);
            return 1;
        }

        arcane_community_quest_assign_label_text(row->title_label, title);
        arcane_community_quest_assign_label_text(
            row->category_label,
            g_community_quest_active_tab == 1 ? "Your Contribution" : "Daily Tasks");
        arcane_community_quest_assign_label_text(row->progress_label, progress);
        has_reward_slot = arcane_community_quest_configure_reward_buff_slot(row, reward_buff_card_id);

        arcane_native_set_widget_visible(set_visible_fn, row->panel, 1);
        arcane_native_set_widget_visible(set_visible_fn, row->title_label, 1);
        arcane_native_set_widget_visible(set_visible_fn, row->category_label, 1);
        arcane_native_set_widget_visible(set_visible_fn, row->progress_label, 1);
        arcane_native_set_widget_visible(set_visible_fn, row->reward_slot, has_reward_slot != 0 ? 1 : 0);
        row->visible = 1;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static uint32_t arcane_community_quest_hit_test_reward_slot(
    int32_t mouse_x,
    int32_t mouse_y,
    int32_t* out_left,
    int32_t* out_top)
{
    uint32_t row_index;
    int32_t reward_left;
    int32_t reward_top;
    int32_t reward_right;
    int32_t reward_bottom;
    ArcaneCommunityQuestRowWidgets* row;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row = &g_community_quest_rows[row_index];
        if (row->visible == 0 || row->reward_slot == 0 || row->reward_slot_data == 0)
        {
            continue;
        }

        if (!arcane_community_quest_read_widget_absolute_rect(
            row->reward_slot,
            &reward_left,
            &reward_top,
            &reward_right,
            &reward_bottom))
        {
            continue;
        }

        if (mouse_x >= reward_left &&
            mouse_x < reward_right &&
            mouse_y >= reward_top &&
            mouse_y < reward_bottom)
        {
            if (out_left != NULL)
            {
                *out_left = reward_left;
            }
            if (out_top != NULL)
            {
                *out_top = reward_top;
            }
            return row_index;
        }
    }

    return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
}

static void arcane_community_quest_show_reward_buff_info(uint32_t row_index)
{
    uintptr_t exe_base;
    uintptr_t slot_mouse_fn;
    uintptr_t reward_slot;
    ArcaneCommunityQuestRowWidgets* row;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
    {
        return;
    }

    row = &g_community_quest_rows[row_index];
    if (row->visible == 0 || row->reward_slot == 0 || row->reward_slot_data == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    reward_slot = row->reward_slot;
    slot_mouse_fn = exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA;
    __asm
    {
        push 0
        xor ecx, ecx
        xor edx, edx
        mov dl, 0x10
        mov eax, reward_slot
        call slot_mouse_fn
    }
}

static void arcane_community_quest_show_reward_buff_hover_info(uint32_t row_index)
{
    uintptr_t exe_base;
    uintptr_t hover_info_manager;
    uintptr_t set_visible_fn;
    uintptr_t show_hover_info_fn;
    uintptr_t reward_slot;
    ArcaneCommunityQuestRowWidgets* row;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
    {
        return;
    }

    row = &g_community_quest_rows[row_index];
    if (row->visible == 0 || row->reward_slot == 0 || row->reward_slot_data == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    hover_info_manager = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_HOVER_INFO_MANAGER_GLOBAL_RVA);
    if (hover_info_manager == 0)
    {
        return;
    }

    reward_slot = row->reward_slot;
    show_hover_info_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHOW_HOVER_INFO_RVA;
    __asm
    {
        mov eax, hover_info_manager
        mov edx, reward_slot
        mov cl, 1
        call show_hover_info_fn
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, hover_info_manager, 0);
}

static void arcane_community_quest_clear_reward_buff_hover_info(void)
{
    uintptr_t exe_base;
    uintptr_t hover_info_manager;
    uintptr_t slot_manager;
    uintptr_t hide_hover_info_fn;
    uintptr_t refresh_widget_fn;

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    hover_info_manager = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_HOVER_INFO_MANAGER_GLOBAL_RVA);
    if (hover_info_manager != 0)
    {
        hide_hover_info_fn = exe_base + ARCANE_COMMUNITY_QUEST_HIDE_HOVER_INFO_RVA;
        *(uint32_t*)(hover_info_manager + 0x60) = 0;
        *(uint8_t*)(hover_info_manager + 0xE0) = 0;
        *(uint8_t*)(hover_info_manager + 0xE1) = 0;
        __asm
        {
            xor edx, edx
            mov eax, hover_info_manager
            call hide_hover_info_fn
        }
    }

    slot_manager = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MANAGER_GLOBAL_RVA);
    if (slot_manager != 0)
    {
        refresh_widget_fn = exe_base + ARCANE_COMMUNITY_QUEST_REFRESH_WIDGET_RVA;
        __asm
        {
            mov eax, slot_manager
            call refresh_widget_fn
        }
    }
}

static void arcane_community_quest_update_reward_slot_hover(
    uint32_t row_index,
    int32_t mouse_x,
    int32_t mouse_y,
    uint8_t hovered)
{
    uintptr_t exe_base;
    uintptr_t slot_mouse_fn;
    uintptr_t reward_slot;
    ArcaneCommunityQuestRowWidgets* row;
    uint32_t mouse_flags;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
    {
        return;
    }

    row = &g_community_quest_rows[row_index];
    if (row->visible == 0 || row->reward_slot == 0 || row->reward_slot_data == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        reward_slot = row->reward_slot;
        slot_mouse_fn = exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA;
        mouse_flags = hovered != 0 ? 0x08u : 0x48u;
        __asm
        {
            push mouse_y
            mov ecx, mouse_x
            mov edx, mouse_flags
            mov eax, reward_slot
            call slot_mouse_fn
        }

        if (hovered != 0)
        {
            arcane_community_quest_show_reward_buff_hover_info(row_index);
        }
        else
        {
            arcane_community_quest_clear_reward_buff_hover_info();
        }
    }
}

__declspec(dllexport) int arcane_handle_community_quest_window_mouse_message(
    uint32_t message,
    int32_t mouse_x,
    int32_t mouse_y)
{
    uintptr_t exe_base;
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
    int16_t next_left;
    int16_t next_top;
    int32_t parent_left;
    int32_t parent_top;
    int32_t reward_left;
    int32_t reward_top;
    int32_t native_mouse_x;
    int32_t native_mouse_y;
    uint32_t reward_row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_window == 0)
        {
            g_community_quest_window_dragging = 0;
            return 0;
        }
        if (*(uint8_t*)(g_community_quest_window + 0x18) == 0)
        {
            g_community_quest_window_dragging = 0;
            return 0;
        }
        native_mouse_x = mouse_x;
        native_mouse_y = mouse_y;
        arcane_community_quest_read_native_mouse_position(&native_mouse_x, &native_mouse_y);
        if (!arcane_community_quest_read_window_rect(&left, &top, &right, &bottom))
        {
            g_community_quest_window_dragging = 0;
            return 0;
        }

        if (message == 0x0201u &&
            mouse_y >= top + ARCANE_COMMUNITY_QUEST_TAB_TOP &&
            mouse_y < top + ARCANE_COMMUNITY_QUEST_TAB_BOTTOM)
        {
            if (mouse_x >= left + ARCANE_COMMUNITY_QUEST_TASK_TAB_LEFT &&
                mouse_x < left + ARCANE_COMMUNITY_QUEST_TASK_TAB_RIGHT)
            {
                arcane_set_community_quest_window_tab(0);
                arcane_community_quest_native_tab_changed(0);
                return 1;
            }
            if (mouse_x >= left + ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_LEFT &&
                mouse_x < left + ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_RIGHT)
            {
                arcane_set_community_quest_window_tab(1);
                arcane_community_quest_native_tab_changed(1);
                return 1;
            }
        }

        reward_left = 0;
        reward_top = 0;
        reward_row = arcane_community_quest_hit_test_reward_slot(native_mouse_x, native_mouse_y, &reward_left, &reward_top);
        if (message == 0x0204u && reward_row != ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
        {
            arcane_community_quest_clear_reward_buff_hover_info();
            g_community_quest_hover_reward_row = reward_row;
            arcane_community_quest_show_reward_buff_info(reward_row);
            return 1;
        }
        if (message == 0x0205u && reward_row != ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
        {
            return 1;
        }

        if (message == 0x0201u)
        {
            if (mouse_x >= left &&
                mouse_x < right - 28 &&
                mouse_y >= top &&
                mouse_y < top + ARCANE_COMMUNITY_QUEST_WINDOW_DRAG_HEIGHT)
            {
                g_community_quest_window_dragging = 1;
                g_community_quest_window_drag_offset_x = (int16_t)(mouse_x - left);
                g_community_quest_window_drag_offset_y = (int16_t)(mouse_y - top);
                return 1;
            }
            return 0;
        }

        if (message == 0x0202u)
        {
            if (g_community_quest_window_dragging != 0)
            {
                g_community_quest_window_dragging = 0;
                return 1;
            }
            return 0;
        }

        if (message == 0x0200u && g_community_quest_window_dragging != 0)
        {
            parent_left = 0;
            parent_top = 0;
            arcane_community_quest_read_widget_parent_absolute_origin(
                g_community_quest_window,
                &parent_left,
                &parent_top);
            next_left = (int16_t)(mouse_x - g_community_quest_window_drag_offset_x - parent_left);
            next_top = (int16_t)(mouse_y - g_community_quest_window_drag_offset_y - parent_top);
            arcane_community_quest_set_bounds(
                g_community_quest_window,
                next_left,
                next_top,
                (int16_t)(next_left + ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH),
                (int16_t)(next_top + ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT));
            return 1;
        }

        if (message == 0x0200u)
        {
            if (reward_row == ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
            {
                if (g_community_quest_hover_reward_row != ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
                {
                    arcane_community_quest_update_reward_slot_hover(
                        g_community_quest_hover_reward_row,
                        native_mouse_x,
                        native_mouse_y,
                        0);
                }
                g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
                return 0;
            }

            if (g_community_quest_hover_reward_row == reward_row)
            {
                return 0;
            }

            if (g_community_quest_hover_reward_row != ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
            {
                arcane_community_quest_update_reward_slot_hover(
                    g_community_quest_hover_reward_row,
                    native_mouse_x,
                    native_mouse_y,
                    0);
            }
            g_community_quest_hover_reward_row = reward_row;
            arcane_community_quest_update_reward_slot_hover(
                reward_row,
                native_mouse_x,
                native_mouse_y,
                1);
            return 0;
        }

        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_community_quest_window_dragging = 0;
        return 0;
    }
}

static uint8_t arcane_channel_point_in_rect(
    int32_t x,
    int32_t y,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    return x >= left && x < right && y >= top && y < bottom ? 1 : 0;
}

static void arcane_channel_configure_close_button(uintptr_t button)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t descriptor_base;
    uint16_t state_index;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
    {
        return;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    descriptor_base = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_CLOSE_DESC_PTR_RVA);
    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_FRAME_SHEET;
    __asm
    {
        mov dx, 3
        mov eax, button
        call set_state_count_fn
    }

    if (descriptor_base != 0)
    {
        for (state_index = 0; state_index < 3; ++state_index)
        {
            __asm
            {
                mov ecx, descriptor_base
                mov dx, state_index
                mov eax, button
                call set_state_image_fn
            }
            descriptor_base += 8;
        }
    }

    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
    *(uintptr_t*)(button + 0xBC) = g_channel_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_channel_window_close_handler;
}

static uintptr_t arcane_create_channel_window(uintptr_t root_widget)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t set_visible_fn;
    uintptr_t close_button;
    uint32_t row_index;
    int16_t row_top;

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_channel_window != 0 && g_channel_window_root == root_widget)
    {
        return g_channel_window;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    parent_widget = *(uintptr_t*)(root_widget + 0x08);
    if (parent_widget == 0)
    {
        parent_widget = root_widget;
    }

    g_channel_window = arcane_community_quest_create_panel(
        parent_widget,
        ARCANE_CHANNEL_WINDOW_LEFT,
        ARCANE_CHANNEL_WINDOW_TOP,
        ARCANE_CHANNEL_WINDOW_LEFT + ARCANE_CHANNEL_WINDOW_WIDTH,
        ARCANE_CHANNEL_WINDOW_TOP + ARCANE_CHANNEL_WINDOW_HEIGHT,
        ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA);
    if (g_channel_window == 0)
    {
        return 0;
    }
    g_channel_window_root = root_widget;

    g_channel_window_title = arcane_community_quest_create_label(
        g_channel_window,
        8,
        5,
        ARCANE_CHANNEL_WINDOW_WIDTH - 34,
        24,
        0xFFFFFFFFu,
        "Change channel");

    close_button = arcane_community_quest_construct_widget(
        ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
        ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA,
        g_channel_window);
    g_channel_window_close_button = close_button;
    if (close_button != 0)
    {
        arcane_community_quest_set_bounds(
            close_button,
            ARCANE_CHANNEL_WINDOW_WIDTH - 24,
            4,
            ARCANE_CHANNEL_WINDOW_WIDTH - 4,
            24);
        arcane_channel_configure_close_button(close_button);
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, close_button, 1);
    }

    for (row_index = 0; row_index < ARCANE_CHANNEL_ROW_COUNT; ++row_index)
    {
        row_top = (int16_t)(ARCANE_CHANNEL_ROW_TOP + row_index * (ARCANE_CHANNEL_ROW_HEIGHT + ARCANE_CHANNEL_ROW_GAP));
        g_channel_rows[row_index] = arcane_community_quest_create_panel(
            g_channel_window,
            ARCANE_CHANNEL_ROW_LEFT,
            row_top,
            ARCANE_CHANNEL_ROW_LEFT + ARCANE_CHANNEL_ROW_WIDTH,
            row_top + ARCANE_CHANNEL_ROW_HEIGHT,
            ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
        g_channel_row_labels[row_index] = arcane_community_quest_create_label(
            g_channel_rows[row_index] != 0 ? g_channel_rows[row_index] : g_channel_window,
            8,
            4,
            ARCANE_CHANNEL_ROW_WIDTH - 8,
            ARCANE_CHANNEL_ROW_HEIGHT - 2,
            ARCANE_CHANNEL_INACTIVE_TEXT_COLOR,
            "");
    }

    arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, g_channel_window, 0);
    return g_channel_window;
}

__declspec(dllexport) int arcane_set_channel_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_channel_window(root_widget) == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_channel_window, visible != 0 ? 1 : 0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_hide_existing_channel_window(void)
{
    uintptr_t exe_base;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_channel_window == 0)
        {
            return 0;
        }

        arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, g_channel_window, 0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_update_channel_window_row(
    uint32_t row_index,
    const char* text,
    int active,
    int visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || row_index >= ARCANE_CHANNEL_ROW_COUNT)
        {
            return 0;
        }

        if (g_channel_window == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_community_quest_assign_label_text(g_channel_row_labels[row_index], text != NULL ? text : "");
        arcane_community_quest_set_label_color(
            g_channel_row_labels[row_index],
            active != 0 ? ARCANE_CHANNEL_ACTIVE_TEXT_COLOR : ARCANE_CHANNEL_INACTIVE_TEXT_COLOR);
        arcane_native_set_widget_visible(set_visible_fn, g_channel_rows[row_index], visible != 0 ? 1 : 0);
        arcane_native_set_widget_visible(set_visible_fn, g_channel_row_labels[row_index], visible != 0 ? 1 : 0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static uint8_t arcane_channel_read_window_rect(
    int16_t* left,
    int16_t* top,
    int16_t* right,
    int16_t* bottom)
{
    int32_t absolute_left;
    int32_t absolute_top;
    int32_t absolute_right;
    int32_t absolute_bottom;

    if (g_channel_window == 0 || left == NULL || top == NULL || right == NULL || bottom == NULL)
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(
        g_channel_window,
        &absolute_left,
        &absolute_top,
        &absolute_right,
        &absolute_bottom))
    {
        return 0;
    }

    *left = (int16_t)absolute_left;
    *top = (int16_t)absolute_top;
    *right = (int16_t)absolute_right;
    *bottom = (int16_t)absolute_bottom;
    return *right > *left && *bottom > *top;
}

__declspec(dllexport) int arcane_handle_channel_window_key_message(uint32_t message, uint32_t virtual_key)
{
    __try
    {
        if (g_channel_window == 0 || *(uint8_t*)(g_channel_window + 0x18) == 0)
        {
            return 0;
        }

        if (message == 0x0100u && virtual_key == 0x1Bu)
        {
            arcane_set_channel_window_visible(0);
            arcane_dispatch_channel_window_closed();
            return 1;
        }

        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_handle_channel_window_mouse_message(
    uint32_t message,
    int32_t mouse_x,
    int32_t mouse_y)
{
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
    int32_t row_left;
    int32_t row_top;
    int32_t row_right;
    int32_t row_bottom;
    uint32_t row_index;

    __try
    {
        if (g_channel_window == 0 || *(uint8_t*)(g_channel_window + 0x18) == 0)
        {
            return 0;
        }
        if (!arcane_channel_read_window_rect(&left, &top, &right, &bottom))
        {
            return 0;
        }
        if (!arcane_channel_point_in_rect(mouse_x, mouse_y, left, top, right, bottom))
        {
            return 0;
        }

        if (message == 0x0202u)
        {
            for (row_index = 0; row_index < ARCANE_CHANNEL_ROW_COUNT; ++row_index)
            {
                if (!arcane_community_quest_read_widget_absolute_rect(
                    g_channel_rows[row_index],
                    &row_left,
                    &row_top,
                    &row_right,
                    &row_bottom))
                {
                    continue;
                }
                if (arcane_channel_point_in_rect(
                    mouse_x,
                    mouse_y,
                    (int16_t)row_left,
                    (int16_t)row_top,
                    (int16_t)row_right,
                    (int16_t)row_bottom))
                {
                    arcane_channel_native_channel_selected(row_index + 1);
                    return 1;
                }
            }
        }

        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static uintptr_t arcane_create_channel_button(
    uintptr_t root_widget,
    uintptr_t parent_widget,
    uintptr_t battle_pass_button)
{
    uintptr_t exe_base;
    uintptr_t button_class;
    uintptr_t ctor_fn;
    uintptr_t set_bounds_fn;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t set_visible_fn;
    uintptr_t button;
    uintptr_t descriptor;
    uint32_t rect[2];
    uint32_t battle_pass_rect_start;
    uint32_t battle_pass_rect_end;
    int16_t button_left;
    int16_t button_top;
    int16_t button_right;
    int16_t button_bottom;
    uint8_t button_visible;
    uint16_t state_index;

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_channel_button != 0 && g_channel_button_root == root_widget)
    {
        return g_channel_button;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    if (parent_widget == 0 && battle_pass_button != 0)
    {
        parent_widget = *(uintptr_t*)(battle_pass_button + 0x08);
    }
    if (parent_widget == 0)
    {
        parent_widget = root_widget;
    }

    button_class = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA);
    if (button_class == 0)
    {
        return 0;
    }

    ctor_fn = exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA;
    set_bounds_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA;
    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    button = 0;

    __asm
    {
        mov ecx, parent_widget
        mov dl, 1
        mov eax, button_class
        call ctor_fn
        mov button, eax
    }
    if (button == 0)
    {
        return 0;
    }

    if (battle_pass_button != 0)
    {
        battle_pass_rect_start = *(uint32_t*)(battle_pass_button + 0x10);
        battle_pass_rect_end = *(uint32_t*)(battle_pass_button + 0x14);
        button_left = (int16_t)((battle_pass_rect_end & 0xFFFFu) + 2 + ARCANE_CHANNEL_BUTTON_SLOT_INDEX * (ARCANE_COMMUNITY_QUEST_BUTTON_SIZE + 2));
        button_right = (int16_t)(button_left + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
        button_top = (int16_t)(battle_pass_rect_start >> 16);
        button_bottom = (int16_t)(battle_pass_rect_end >> 16);
    }
    else
    {
        button_left = (int16_t)(ARCANE_COMMUNITY_QUEST_BUTTON_LEFT + ARCANE_CHANNEL_BUTTON_SLOT_INDEX * (ARCANE_COMMUNITY_QUEST_BUTTON_SIZE + 2));
        button_top = ARCANE_COMMUNITY_QUEST_BUTTON_TOP;
        button_right = (int16_t)(button_left + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
        button_bottom = (int16_t)(button_top + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
    }
    button_visible = 0;
    if (battle_pass_button != 0 && *(uint8_t*)(battle_pass_button + 0x18) != 0)
    {
        button_visible = 1;
    }

    rect[0] = ((uint32_t)(uint16_t)button_left) | ((uint32_t)(uint16_t)button_top << 16);
    rect[1] = ((uint32_t)(uint16_t)button_right) | ((uint32_t)(uint16_t)button_bottom << 16);

    __asm
    {
        mov eax, button
        lea edx, rect
        call set_bounds_fn
    }

    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_BUTTON_IMAGE_SHEET;
    __asm
    {
        mov dx, 3
        mov eax, button
        call set_state_count_fn
    }

    for (state_index = 0; state_index < 3; ++state_index)
    {
        descriptor = (uintptr_t)&g_community_quest_button_descriptors[state_index][0];
        __asm
        {
            mov ecx, descriptor
            mov dx, state_index
            mov eax, button
            call set_state_image_fn
        }
    }

    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
    *(uint32_t*)(button + 0x60) = 0;
    *(uintptr_t*)(button + 0xBC) = root_widget;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_channel_button_click_handler;
    *(uintptr_t*)(button + 0xEC) = root_widget;
    *(uintptr_t*)(button + 0xE8) = (uintptr_t)arcane_community_quest_button_noop_handler;
    *(uintptr_t*)(button + 0xF4) = root_widget;
    *(uintptr_t*)(button + 0xF0) = (uintptr_t)arcane_community_quest_button_noop_handler;

    __asm
    {
        mov dl, button_visible
        mov eax, button
        call set_visible_fn
    }

    g_channel_button = button;
    g_channel_button_root = root_widget;
    return button;
}

__declspec(dllexport) int arcane_set_channel_button_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_channel_button == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        __asm
        {
            mov dl, byte ptr visible
            mov eax, g_channel_button
            call set_visible_fn
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_try_create_channel_button_from_live_ui(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t battle_pass_button;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0)
        {
            return 0;
        }

        battle_pass_button = *(uintptr_t*)(root_widget + ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET);
        if (battle_pass_button == 0)
        {
            return 0;
        }

        return arcane_create_channel_button(root_widget, 0, battle_pass_button) != 0 ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_try_sync_channel_button_bounds(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t battle_pass_button;
    uintptr_t set_bounds_fn;
    uintptr_t set_visible_fn;
    uint32_t battle_pass_rect_start;
    uint32_t battle_pass_rect_end;
    int16_t battle_pass_left;
    int16_t battle_pass_right;
    int16_t battle_pass_top;
    int16_t battle_pass_bottom;
    int16_t button_left;
    int16_t button_right;
    uint32_t rect[2];

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_channel_button == 0)
        {
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0 || root_widget != g_channel_button_root)
        {
            return 0;
        }

        battle_pass_button = *(uintptr_t*)(root_widget + ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET);
        if (battle_pass_button == 0)
        {
            __asm
            {
                xor dl, dl
                mov eax, g_channel_button
                call set_visible_fn
            }
            return 0;
        }

        if (*(uint8_t*)(battle_pass_button + 0x18) == 0)
        {
            __asm
            {
                xor dl, dl
                mov eax, g_channel_button
                call set_visible_fn
            }
            return 1;
        }

        battle_pass_rect_start = *(uint32_t*)(battle_pass_button + 0x10);
        battle_pass_rect_end = *(uint32_t*)(battle_pass_button + 0x14);
        battle_pass_left = (int16_t)(battle_pass_rect_start & 0xFFFFu);
        battle_pass_right = (int16_t)(battle_pass_rect_end & 0xFFFFu);
        battle_pass_top = (int16_t)(battle_pass_rect_start >> 16);
        battle_pass_bottom = (int16_t)(battle_pass_rect_end >> 16);
        if (battle_pass_left <= 0 || battle_pass_right <= battle_pass_left || battle_pass_bottom <= battle_pass_top)
        {
            __asm
            {
                xor dl, dl
                mov eax, g_channel_button
                call set_visible_fn
            }
            return 0;
        }

        button_left = (int16_t)(battle_pass_right + 2 + ARCANE_CHANNEL_BUTTON_SLOT_INDEX * (ARCANE_COMMUNITY_QUEST_BUTTON_SIZE + 2));
        button_right = (int16_t)(button_left + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
        rect[0] = ((uint32_t)(uint16_t)button_left) | ((uint32_t)(uint16_t)battle_pass_top << 16);
        rect[1] = ((uint32_t)(uint16_t)button_right) | ((uint32_t)(uint16_t)battle_pass_bottom << 16);

        if (*(uint32_t*)(g_channel_button + 0x10) == rect[0] &&
            *(uint32_t*)(g_channel_button + 0x14) == rect[1])
        {
            __asm
            {
                mov dl, 1
                mov eax, g_channel_button
                call set_visible_fn
            }
            return 1;
        }

        set_bounds_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA;
        __asm
        {
            mov eax, g_channel_button
            lea edx, rect
            call set_bounds_fn
        }

        __asm
        {
            mov dl, 1
            mov eax, g_channel_button
            call set_visible_fn
        }

        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

void arcane_community_quest_button_click_handler(void);
void arcane_community_quest_button_noop_handler(void);
void arcane_community_quest_window_close_handler(void);
void arcane_channel_button_click_handler(void);
void arcane_channel_window_close_handler(void);

static uintptr_t arcane_create_community_quest_button(
    uintptr_t root_widget,
    uintptr_t parent_widget,
    uintptr_t battle_pass_button)
{
    uintptr_t exe_base;
    uintptr_t button_class;
    uintptr_t ctor_fn;
    uintptr_t set_bounds_fn;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t set_visible_fn;
    uintptr_t button;
    uintptr_t descriptor;
    uint32_t rect[2];
    uint32_t battle_pass_rect_start;
    uint32_t battle_pass_rect_end;
    int16_t button_left;
    int16_t button_top;
    int16_t button_right;
    int16_t button_bottom;
    uint8_t button_visible;
    uint16_t state_index;

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_community_quest_button != 0 && g_community_quest_button_root == root_widget)
    {
        return g_community_quest_button;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    if (parent_widget == 0 && battle_pass_button != 0)
    {
        parent_widget = *(uintptr_t*)(battle_pass_button + 0x08);
    }
    if (parent_widget == 0)
    {
        parent_widget = root_widget;
    }

    button_class = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA);
    if (button_class == 0)
    {
        return 0;
    }

    ctor_fn = exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA;
    set_bounds_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA;
    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    button = 0;

    __asm
    {
        mov ecx, parent_widget
        mov dl, 1
        mov eax, button_class
        call ctor_fn
        mov button, eax
    }
    if (button == 0)
    {
        return 0;
    }

    if (battle_pass_button != 0)
    {
        battle_pass_rect_start = *(uint32_t*)(battle_pass_button + 0x10);
        battle_pass_rect_end = *(uint32_t*)(battle_pass_button + 0x14);
        button_left = (int16_t)((battle_pass_rect_end & 0xFFFFu) + 2);
        button_right = (int16_t)(button_left + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
        button_top = (int16_t)(battle_pass_rect_start >> 16);
        button_bottom = (int16_t)(battle_pass_rect_end >> 16);
    }
    else
    {
        button_left = ARCANE_COMMUNITY_QUEST_BUTTON_LEFT;
        button_top = ARCANE_COMMUNITY_QUEST_BUTTON_TOP;
        button_right = (int16_t)(button_left + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
        button_bottom = (int16_t)(button_top + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
    }
    button_visible = 0;
    if (battle_pass_button != 0 && *(uint8_t*)(battle_pass_button + 0x18) != 0)
    {
        button_visible = 1;
    }

    rect[0] = ((uint32_t)(uint16_t)button_left) | ((uint32_t)(uint16_t)button_top << 16);
    rect[1] = ((uint32_t)(uint16_t)button_right) | ((uint32_t)(uint16_t)button_bottom << 16);

    __asm
    {
        mov eax, button
        lea edx, rect
        call set_bounds_fn
    }

    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_BUTTON_IMAGE_SHEET;
    __asm
    {
        mov dx, 3
        mov eax, button
        call set_state_count_fn
    }

    for (state_index = 0; state_index < 3; ++state_index)
    {
        descriptor = (uintptr_t)&g_community_quest_button_descriptors[state_index][0];
        __asm
        {
            mov ecx, descriptor
            mov dx, state_index
            mov eax, button
            call set_state_image_fn
        }
    }

    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
    *(uint32_t*)(button + 0x60) = 0;
    *(uintptr_t*)(button + 0xBC) = root_widget;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_community_quest_button_click_handler;
    *(uintptr_t*)(button + 0xEC) = root_widget;
    *(uintptr_t*)(button + 0xE8) = (uintptr_t)arcane_community_quest_button_noop_handler;
    *(uintptr_t*)(button + 0xF4) = root_widget;
    *(uintptr_t*)(button + 0xF0) = (uintptr_t)arcane_community_quest_button_noop_handler;

    __asm
    {
        mov dl, button_visible
        mov eax, button
        call set_visible_fn
    }

    g_community_quest_button = button;
    g_community_quest_button_root = root_widget;
    return button;
}

__declspec(dllexport) int arcane_set_community_quest_button_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_button == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        __asm
        {
            mov dl, byte ptr visible
            mov eax, g_community_quest_button
            call set_visible_fn
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_try_read_community_quest_button_rect(
    int* out_left,
    int* out_top,
    int* out_right,
    int* out_bottom)
{
    uint32_t rect_start;
    uint32_t rect_end;

    if (out_left == NULL || out_top == NULL || out_right == NULL || out_bottom == NULL)
    {
        return 0;
    }

    __try
    {
        if (g_community_quest_button == 0)
        {
            return 0;
        }

        rect_start = *(uint32_t*)(g_community_quest_button + 0x10);
        rect_end = *(uint32_t*)(g_community_quest_button + 0x14);
        *out_left = (int)(int16_t)(rect_start & 0xFFFFu);
        *out_top = (int)(int16_t)(rect_start >> 16);
        *out_right = (int)(int16_t)(rect_end & 0xFFFFu);
        *out_bottom = (int)(int16_t)(rect_end >> 16);
        return *out_right > *out_left && *out_bottom > *out_top;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_try_create_community_quest_button_from_live_ui(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t battle_pass_button;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0)
        {
            return 0;
        }

        battle_pass_button = *(uintptr_t*)(root_widget + ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET);
        if (battle_pass_button == 0)
        {
            return 0;
        }

        return arcane_create_community_quest_button(root_widget, 0, battle_pass_button) != 0 ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_try_sync_community_quest_button_bounds(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t battle_pass_button;
    uintptr_t set_bounds_fn;
    uintptr_t set_visible_fn;
    uint32_t battle_pass_rect_start;
    uint32_t battle_pass_rect_end;
    int16_t battle_pass_left;
    int16_t battle_pass_right;
    int16_t battle_pass_top;
    int16_t battle_pass_bottom;
    int16_t button_left;
    int16_t button_right;
    uint32_t rect[2];

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_button == 0)
        {
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;

        root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
        if (root_widget == 0 || root_widget != g_community_quest_button_root)
        {
            return 0;
        }

        battle_pass_button = *(uintptr_t*)(root_widget + ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET);
        if (battle_pass_button == 0)
        {
            __asm
            {
                xor dl, dl
                mov eax, g_community_quest_button
                call set_visible_fn
            }
            return 0;
        }

        if (*(uint8_t*)(battle_pass_button + 0x18) == 0)
        {
            __asm
            {
                xor dl, dl
                mov eax, g_community_quest_button
                call set_visible_fn
            }
            return 1;
        }

        battle_pass_rect_start = *(uint32_t*)(battle_pass_button + 0x10);
        battle_pass_rect_end = *(uint32_t*)(battle_pass_button + 0x14);
        battle_pass_left = (int16_t)(battle_pass_rect_start & 0xFFFFu);
        battle_pass_right = (int16_t)(battle_pass_rect_end & 0xFFFFu);
        battle_pass_top = (int16_t)(battle_pass_rect_start >> 16);
        battle_pass_bottom = (int16_t)(battle_pass_rect_end >> 16);
        if (battle_pass_left <= 0 || battle_pass_right <= battle_pass_left || battle_pass_bottom <= battle_pass_top)
        {
            __asm
            {
                xor dl, dl
                mov eax, g_community_quest_button
                call set_visible_fn
            }
            return 0;
        }

        button_left = (int16_t)(battle_pass_right + 2);
        button_right = (int16_t)(button_left + ARCANE_COMMUNITY_QUEST_BUTTON_SIZE);
        rect[0] = ((uint32_t)(uint16_t)button_left) | ((uint32_t)(uint16_t)battle_pass_top << 16);
        rect[1] = ((uint32_t)(uint16_t)button_right) | ((uint32_t)(uint16_t)battle_pass_bottom << 16);

        if (*(uint32_t*)(g_community_quest_button + 0x10) == rect[0] &&
            *(uint32_t*)(g_community_quest_button + 0x14) == rect[1])
        {
            __asm
            {
                mov dl, 1
                mov eax, g_community_quest_button
                call set_visible_fn
            }
            return 1;
        }

        set_bounds_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA;
        __asm
        {
            mov eax, g_community_quest_button
            lea edx, rect
            call set_bounds_fn
        }

        __asm
        {
            mov dl, 1
            mov eax, g_community_quest_button
            call set_visible_fn
        }

        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void __stdcall arcane_dispatch_community_quest_button_create(
    uintptr_t root_widget,
    uintptr_t parent_widget,
    uintptr_t battle_pass_button)
{
    __try
    {
        arcane_create_community_quest_button(root_widget, parent_widget, battle_pass_button);
        arcane_create_channel_button(root_widget, parent_widget, battle_pass_button);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_community_quest_button_clicked(void)
{
    __try
    {
        arcane_community_quest_native_button_clicked();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_channel_button_clicked(void)
{
    __try
    {
        arcane_channel_native_button_clicked();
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

static void __stdcall arcane_dispatch_community_quest_window_closed(void)
{
    __try
    {
        arcane_community_quest_native_window_closed();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_channel_window_closed(void)
{
    __try
    {
        arcane_channel_native_window_closed();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_gold_eater_window_closed(void)
{
    __try
    {
        arcane_gold_eater_native_window_closed();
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

__declspec(naked) void arcane_community_quest_button_create_hook(void)
{
    __asm
    {
        push esi
        push edi
        push ebx
        call arcane_dispatch_community_quest_button_create
        ret
    }
}

__declspec(naked) void arcane_community_quest_button_click_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_community_quest_button_clicked
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_channel_button_click_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_channel_button_clicked
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_community_quest_button_noop_handler(void)
{
    __asm
    {
        ret
    }
}

__declspec(naked) void arcane_community_quest_window_close_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_community_quest_window_closed
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_channel_window_close_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_channel_window_closed
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_gold_eater_window_close_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_gold_eater_window_closed
        popfd
        popad
        mov eax, 1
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
