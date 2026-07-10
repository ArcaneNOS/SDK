#include <Windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "native_safety.h"

typedef struct ArcaneSpecialistBuildSetSelector ArcaneSpecialistBuildSetSelector;

static uintptr_t* arcane_native_lease_slot(ArcaneNativeLease* lease, size_t required_size);
static uintptr_t* arcane_native_lease_array_objects(
    uintptr_t* objects,
    ArcaneNativeLease* leases,
    size_t count,
    size_t required_size);
static void arcane_native_lease_array_clear(
    uintptr_t* objects,
    ArcaneNativeLease* leases,
    size_t count);
#define ARCANE_LEASE_OBJECT(lease) (*arcane_native_lease_slot(&(lease), 0x400u))

extern void arcane_capture_sent_packet(const char* packet);
extern void arcane_capture_recv_packet(const char* packet);
extern int arcane_rewrite_sent_packet(char* packet);
extern char* arcane_rewrite_sent_packet_alloc(const char* packet);
extern void arcane_free_rust_c_string(char* value);
extern void arcane_capture_nscli_list(void* list);
extern int arcane_handle_key_bind(unsigned short key_code, unsigned char modifier);
extern int arcane_handle_motion_dispatch_from_ptr(void* item_wrapper);
extern int arcane_handle_motion_skill_event_from_ptr(void* skill_struct);
extern int arcane_is_space_target_blocked(int visual_type, int entity_id);
extern int arcane_is_space_target_entity_blocked(int visual_type, int entity_id);
extern void arcane_on_target_apply(int visual_type, int entity_id);
extern void arcane_apply_battle_pass_row(uintptr_t widget_address, void* row, uintptr_t row_index);
extern void arcane_post_create_standard_info_widget(void* widget);
extern void arcane_apply_role_name_override(uint32_t frame_base, uint32_t player_object);
extern void arcane_draw_extra_left_reputation_icon(
    uint32_t layout_pointer,
    uint32_t player_object,
    uint32_t renderer_slot_offset);
extern void arcane_draw_extra_left_role_icon(
    uint32_t layout_pointer,
    uint32_t player_object);
extern int arcane_resolve_wing_pre_override(void* wing, void* owner, int style_id, int level);
extern int arcane_resolve_wing_override(void* wing, void* owner);
extern void arcane_community_quest_native_button_clicked(void);
extern void arcane_community_quest_native_window_closed(void);
extern void arcane_community_quest_native_tab_changed(uint32_t tab_index);
extern void arcane_status_timer_native_button_clicked(void);
extern void arcane_specialist_build_set_native_button_clicked(uint32_t set_index, uint64_t transport_id);
extern void arcane_status_timer_native_window_closed(void);
extern void arcane_gold_eater_native_spin_clicked(void);
extern void arcane_gold_eater_native_window_closed(void);
extern void arcane_raid_box_drop_native_window_closed(void);
extern void arcane_on_client_connection_closing(void);
extern int arcane_sync_companion_skill_bar_layout_now(void);

void arcane_community_quest_button_click_handler(void);
void arcane_community_quest_button_create_hook(void);
void arcane_community_quest_shortcut_draw_hook(void);
void arcane_community_quest_button_noop_handler(void);
void arcane_community_quest_window_close_handler(void);
void arcane_status_timer_button_click_handler(void);
void arcane_status_timer_button_noop_handler(void);
void arcane_status_timer_window_close_handler(void);
void arcane_specialist_build_set_button_one_click_handler(void);
void arcane_specialist_build_set_button_two_click_handler(void);
void arcane_sl_info_draw_hook(void);
void arcane_sl_info_update_call_hook(void);
void arcane_sl_info_visibility_hook(void);
void arcane_gold_eater_window_close_handler(void);
void arcane_gold_eater_spin_button_click_handler(void);
void arcane_raid_box_drop_window_close_handler(void);
void arcane_title_favorite_button_click_handler(void);
void arcane_title_window_ctor_hook(void);
void arcane_title_window_refresh_call_hook(void);
void arcane_gold_eater_npc_interaction_gate_hook(void);
void arcane_family_reward_fxp_active_state_hook(void);
void arcane_minimap_selector_refresh_call_hook(void);
void arcane_companion_partner_position_call_hook(void);
void arcane_companion_pet_position_call_hook(void);
void arcane_fairy_visual_setup_call_hook(void);
void arcane_dragon_fairy_solid_render_hook(void);
void arcane_client_connection_close_hook(void);
__declspec(dllexport) int arcane_set_community_quest_window_tab(uint32_t tab_index);
static void __stdcall arcane_dispatch_community_quest_button_clicked(void);
static void __stdcall arcane_dispatch_community_quest_window_closed(void);
static void __stdcall arcane_dispatch_status_timer_button_clicked(void);
static void __stdcall arcane_dispatch_status_timer_window_closed(void);
static void __stdcall arcane_dispatch_specialist_build_set_button_clicked(uint32_t set_index, uintptr_t selector_context);
static void arcane_specialist_build_set_sync_overlay_from_draw(void);
static void __stdcall arcane_dispatch_sl_info_draw(uintptr_t widget);
static void __stdcall arcane_capture_sl_info_update_rect(uintptr_t widget);
static void __stdcall arcane_restore_sl_info_update_rect(uintptr_t widget);
static void __stdcall arcane_capture_sl_info_update_page_state(uintptr_t widget);
static void __stdcall arcane_restore_sl_info_update_page_state(uintptr_t widget);
static void __stdcall arcane_capture_sl_info_update_stock_page_state(uintptr_t widget);
static void __stdcall arcane_restore_sl_info_update_stock_page_state(uintptr_t widget);
static void __stdcall arcane_dispatch_sl_info_updated(uintptr_t widget);
static void __stdcall arcane_dispatch_sl_info_visibility_changed(uintptr_t widget, uint32_t visible);
static uint8_t arcane_specialist_build_set_try_apply_cached_state(
    ArcaneSpecialistBuildSetSelector* selector,
    uint64_t transport_id);
static uint8_t arcane_specialist_build_set_window_is_live(uintptr_t window);
static uint8_t arcane_specialist_build_set_button_is_live(
    ArcaneSpecialistBuildSetSelector* selector,
    uintptr_t button);
static void arcane_specialist_build_set_hide_selector_buttons(ArcaneSpecialistBuildSetSelector* selector);
static void __stdcall arcane_dispatch_gold_eater_spin_clicked(void);
static void __stdcall arcane_dispatch_gold_eater_window_closed(void);
static void arcane_gold_eater_clear_cached_window(void);
static int arcane_gold_eater_cached_window_is_live(uintptr_t exe_base, uintptr_t root_widget);
static int arcane_gold_eater_cached_window_is_current(void);
static void __stdcall arcane_dispatch_raid_box_drop_window_closed(void);
static void __stdcall arcane_dispatch_title_favorite_clicked(void);
static void __stdcall arcane_apply_dragon_fairy_visual(uintptr_t visual);
static void __cdecl arcane_dispatch_title_window_refreshing(void* widget);
static void __stdcall arcane_dispatch_title_window_refreshed(void);
static void __cdecl arcane_dispatch_title_window_created(void* widget);
__declspec(dllexport)
int arcane_sync_title_favorite_controls(void);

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
#define ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_PTR_RVA 0x0038FABCu
#define ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_MAX_SLOT_OFFSET 0x0Cu
#define ARCANE_ROLE_VISIBLE_ROLE_ICON_RENDERER_PTR_RVA 0x0038F2DCu
#define ARCANE_ROLE_REPUTATION_ICON_TINT_VALUE_RVA 0x0038A55Cu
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
#define ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA 0x0009E7DCu
#define ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA 0x000A57C0u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CLASS_RVA 0x00336224u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CTOR_RVA 0x0036DE94u
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_CLASS_RVA 0x003350F8u
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_CTOR_RVA 0x00341DDCu
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_PRIMARY_IMAGE_RVA 0x0033F06Cu
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_SECONDARY_IMAGE_RVA 0x0034293Cu
#define ARCANE_COMMUNITY_QUEST_SET_BOUNDS_RVA 0x0007C888u
#define ARCANE_WIDGET_CHILD_LIST_OFFSET 0x20u
#define ARCANE_WIDGET_CHILD_LIST_INDEX_OF_RVA 0x0001CD50u
#define ARCANE_WIDGET_CHILD_LIST_MOVE_RVA 0x0001CDE8u
#define ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA 0x000A536Cu
#define ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA 0x000A4D44u
#define ARCANE_COMMUNITY_QUEST_SET_IMAGE_SIZE_RVA 0x000A1468u
#define ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA 0x0007CA1Cu
#define ARCANE_COMMUNITY_QUEST_SET_VISIBLE_BUTTON_RVA 0x000A6DE8u
#define ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA 0x0007CA0Cu
#define ARCANE_WIDGET_CLEAR_CAPTURE_RVA 0x0007CDFCu
#define ARCANE_WIDGET_SET_ACTIVE_CONTROL_RVA 0x0007CA00u
#define ARCANE_COMMUNITY_QUEST_GET_MOUSE_POSITION_RVA 0x0007A874u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA 0x0051D32Cu
#define ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET 0xC8u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_CONTROL_WIDGET_GLOBAL_RVA 0x0051E050u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_CONTROL_BUTTON_OFFSET 0xE0u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_BUTTON_OWNER_GLOBAL_RVA 0x0051E0C8u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET 0xC8u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_WIDGET_GLOBAL_RVA 0x0051DDE8u
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_WIDGET_DRAW_VTABLE_RVA 0x00216DACu
#define ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_QNAML_PROMPT_STRIP_OFFSET 0xB4u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_BATTLE_PASS_BUTTON_OFFSET 0xD0u
#define ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_BATTLE_PASS_BUTTON_ALT_OFFSET 0xCCu
#define ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_ROOT_WIDGET_OFFSET 0xE8u
#define ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTONS_OFFSET 0xC0u
#define ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTON_COUNT 0x10u
/* Quest-guide ("target" packet) button widget. Client handler 0x726ad4 resolves it as
   widget = *( *( *(0x0078F97C) ) + 0x44 ); the SDK uses the exe-base-relative RVA. It is a
   standard widget (vtable + bounds @ +0x10..+0x16, visible @ +0x18, parent @ +0x08), so it can be
   repositioned the same way as the qnaml prompt strip. We anchor it above the community-quest icon. */
#define ARCANE_QUEST_GUIDE_OWNER_GLOBAL_RVA 0x0038F97Cu
#define ARCANE_QUEST_GUIDE_MANAGER_OFFSET 0x44u
/* The quest-NPC guide icon (shown by the server 'qnpc' packet) is the clickable "go to this NPC for
   your next quest" coin. It lives in the stock bottom-icon cluster *(0x78EA88): the manager is at
   owner+0xB4 and the visible icon widget at manager+0x190. That cluster is the bottom-right corner,
   so the icon draws underneath the custom BP/Shop icons. Its parent differs from the community-quest
   button's, so we reposition it with absolute (root-relative) coordinates. */
#define ARCANE_QNPC_ICON_OWNER_GLOBAL_RVA 0x0038EA88u
#define ARCANE_QNPC_ICON_MANAGER_OFFSET 0xB4u
#define ARCANE_QNPC_ICON_WIDGET_OFFSET 0x190u
#define ARCANE_COMMUNITY_QUEST_BUTTON_LEFT 32
#define ARCANE_COMMUNITY_QUEST_BUTTON_TOP 1
#define ARCANE_COMMUNITY_QUEST_BUTTON_SIZE 30
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SIZE 40
#define ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_KIND 0x26u
#define ARCANE_COMMUNITY_QUEST_BUTTON_IMAGE_SHEET 0x5F000108u
#define ARCANE_STATUS_TIMER_BUTTON_IMAGE_SHEET 0x5F000108u
#define ARCANE_TEW_ANSI_ASSIGN_RVA 0x00005AF4u
#define ARCANE_TEW_PANEL_CLASS_RVA 0x0009E528u
#define ARCANE_TEW_PANEL_CTOR_RVA 0x000A47C8u
#define ARCANE_TEW_LABELS_CLASS_RVA 0x0009DF70u
#define ARCANE_TEW_LABELS_CTOR_RVA 0x000A1CD4u
#define ARCANE_TEW_CUSTOM_FORM_CLASS_RVA 0x0009EAA4u
#define ARCANE_TEW_CUSTOM_FORM_CTOR_RVA 0x000A657Cu
#define ARCANE_TEW_CUSTOM_BUTTON_CLASS_RVA 0x0009E614u
#define ARCANE_TEW_CUSTOM_BUTTON_CTOR_RVA 0x000A5380u
#define ARCANE_TEW_TEXT_BUTTON_CLASS_RVA 0x0009E704u
#define ARCANE_TEW_TEXT_BUTTON_CTOR_RVA 0x000A5560u
#define ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA 0x0009E7DCu
#define ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA 0x000A57C0u
#define ARCANE_TEW_FORM_ENABLE_MOVE_RVA 0x000A65F4u
#define ARCANE_TEW_FORM_SHOW_MODAL_COVER_RVA 0x000A6D1Cu
#define ARCANE_TEW_FORM_SET_VISIBLE_RVA 0x000A6DE8u
#define ARCANE_GOLD_EATER_CAPTION_ACTIVE_COLOR 0xFF181818u
#define ARCANE_GOLD_EATER_CAPTION_DARK_COLOR 0xFF0B0B0Bu
#define ARCANE_GOLD_EATER_CAPTION_LIGHT_COLOR 0xFF343434u
#define ARCANE_GOLD_EATER_CAPTION_EDGE_COLOR 0xFF5A4B2Cu
#define ARCANE_GOLD_EATER_CAPTION_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_GOLD_EATER_CAPTION_TEXT_SHADOW_COLOR 0xFF292523u
#define ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA 0x00334CE8u
#define ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA 0x0033ED34u
#define ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA 0x0033EE58u
#define ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RELEASE_RVA 0x0033EF5Cu
#define ARCANE_COMMUNITY_QUEST_PANEL_SET_MODE_RVA 0x000A4D98u
#define ARCANE_COMMUNITY_QUEST_PANEL_SET_STRETCH_RVA 0x000A5344u
#define ARCANE_TEW_GAUGE_CLASS_RVA 0x00214DF4u
#define ARCANE_TEW_GAUGE_CTOR_RVA 0x00218C14u
#define ARCANE_TEW_GAUGE_SHEET 0x5F000030u
#define ARCANE_TEW_GAUGE_TRACK_DESC_PTR_RVA 0x0038CDECu
#define ARCANE_TEW_GAUGE_FILL_DESC_PTR_RVA 0x0038D4C4u
#define ARCANE_TEW_GAUGE_SET_TRACK_RVA 0x000A70E8u
#define ARCANE_TEW_GAUGE_SET_FILL_RVA 0x000A70F8u
#define ARCANE_TEW_GAUGE_SET_MAX_RVA 0x000A724Cu
#define ARCANE_TEW_GAUGE_SET_VALUE_RVA 0x000A7410u
#define ARCANE_COMMUNITY_QUEST_FRAME_SHEET 0x5F000041u
#define ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA 0x0038E4E0u
#define ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA 0x0038F9ECu
#define ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA 0x0038E650u
#define ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA 0x0038E650u
#define ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA 0x0038BD84u
#define ARCANE_COMMUNITY_QUEST_HEADER_DESC_PTR_RVA 0x0038E650u
#define ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA 0x0038BD84u
#define ARCANE_COMMUNITY_QUEST_CLOSE_NORMAL_DESC_PTR_RVA 0x0038D6ECu
#define ARCANE_COMMUNITY_QUEST_CLOSE_HOVER_DESC_PTR_RVA 0x0038D948u
#define ARCANE_COMMUNITY_QUEST_CLOSE_DOWN_DESC_PTR_RVA 0x0038C408u
#define ARCANE_COMMUNITY_QUEST_WINDOW_LEFT 70
#define ARCANE_COMMUNITY_QUEST_WINDOW_TOP 40
#define ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH 580
#define ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT 300
#define ARCANE_COMMUNITY_QUEST_WINDOW_DRAG_HEIGHT 28
#define ARCANE_COMMUNITY_QUEST_TASK_TAB_LEFT 11
#define ARCANE_COMMUNITY_QUEST_TASK_TAB_RIGHT 103
#define ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_LEFT 106
#define ARCANE_COMMUNITY_QUEST_PERSONAL_TAB_RIGHT 218
#define ARCANE_COMMUNITY_QUEST_TAB_TOP 33
#define ARCANE_COMMUNITY_QUEST_TAB_BOTTOM 60
#define ARCANE_COMMUNITY_QUEST_ROW_COUNT 3u
#define ARCANE_COMMUNITY_QUEST_NAV_LEFT 8
#define ARCANE_COMMUNITY_QUEST_NAV_TOP 8
#define ARCANE_COMMUNITY_QUEST_NAV_RIGHT 182
#define ARCANE_COMMUNITY_QUEST_NAV_BOTTOM 221
#define ARCANE_COMMUNITY_QUEST_DETAIL_LEFT 186
#define ARCANE_COMMUNITY_QUEST_DETAIL_TOP 8
#define ARCANE_COMMUNITY_QUEST_DETAIL_RIGHT 556
#define ARCANE_COMMUNITY_QUEST_DETAIL_BOTTOM 221
#define ARCANE_COMMUNITY_QUEST_NAV_ROW_HEIGHT 58
#define ARCANE_COMMUNITY_QUEST_NAV_ROW_GAP 4
#define ARCANE_COMMUNITY_QUEST_TAB_ACTIVE_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR 0xFFE5D7B7u
#define ARCANE_COMMUNITY_QUEST_SELECTED_TITLE_COLOR 0xFFFFD46Au
#define ARCANE_COMMUNITY_QUEST_NORMAL_TITLE_COLOR 0xFFFFFFFFu
#define ARCANE_COMMUNITY_QUEST_PROGRESS_TEXT_COLOR 0xFF84A2FFu
#define ARCANE_COMMUNITY_QUEST_COMPLETED_TEXT_COLOR 0xFFC8F6B0u
#define ARCANE_COMMUNITY_QUEST_LABEL_TEXT_FIELD_OFFSET 0x88u
#define ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET 0x72u
#define ARCANE_COMMUNITY_QUEST_LABEL_TEXT_RECT_OFFSET 0x80u
#define ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE 2
#define ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT 4
#define ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT 1
#define ARCANE_SLINFO_TRANSPORT_ID_OFFSET 0x1A0u
#define ARCANE_SLINFO_POINT_PAGE_REFRESH_RVA 0x00368EB0u
#define ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_FIRST_OFFSET 0x10Cu
#define ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_LAST_OFFSET 0x19Cu
#define ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_FIRST_OFFSET 0x3C8u
#define ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_LAST_OFFSET 0x49Cu
#define ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_COUNT \
    (((ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_LAST_OFFSET - ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_FIRST_OFFSET) / 4u) + 1u)
#define ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_COUNT \
    (((ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_LAST_OFFSET - ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_FIRST_OFFSET) / 4u) + 1u)
#define ARCANE_SLINFO_POINT_PAGE_CHILD_COUNT \
    (ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_COUNT + ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_COUNT)
#define ARCANE_SLINFO_BUILD_SELECTOR_TOP 0x4C
#define ARCANE_SLINFO_BUILD_SELECTOR_SIDE_OFFSET 0x00
#define ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE 0x1Cu
#define ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE 0x18u
#define ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_WIDTH ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE
#define ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_HEIGHT ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE
#define ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_WIDTH ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE
#define ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_HEIGHT ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE
#define ARCANE_SLINFO_BUILD_SELECTOR_GAP 0x00
#define ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_SHEET 0x5F000045u
#define ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_DESC_PTR_RVA 0x0038E978u
#define ARCANE_SLINFO_BUILD_SELECTOR_BUTTON_ALPHA 0x03u
#define ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_TINT 0xFFFFC24Au
#define ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_TINT 0xFF4E8BDAu
#define ARCANE_SLINFO_BUILD_SELECTOR_LOCKED_BUTTON_TINT 0xFF707070u
#define ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_BORDER_DARK 0xFF8A4A0Eu
#define ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_BORDER_DARK 0xFF143A66u
#define ARCANE_SLINFO_BUILD_SELECTOR_LOCKED_BUTTON_BORDER_DARK 0xFF303030u
#define ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_BORDER_LIGHT 0xFFFFD978u
#define ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_BORDER_LIGHT 0xFF7EB5FFu
#define ARCANE_SLINFO_BUILD_SELECTOR_LOCKED_BUTTON_BORDER_LIGHT 0xFF747474u
#define ARCANE_SLINFO_BUILD_SELECTOR_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_COLOR 0xFF000000u
#define ARCANE_SLINFO_BUILD_SELECTOR_TEXT_FONT 0x04u
#define ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_MODE 0x03u
#define ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT 8u
#define ARCANE_SLINFO_BUILD_SELECTOR_STALE_DRAW_MS 500u
#define ARCANE_SLINFO_MIN_WINDOW_WIDTH 220
#define ARCANE_SLINFO_MIN_WINDOW_HEIGHT 260
#define ARCANE_STATUS_TIMER_WINDOW_WIDTH 520
#define ARCANE_STATUS_TIMER_WINDOW_HEIGHT 292
#define ARCANE_STATUS_TIMER_WINDOW_DRAG_HEIGHT 28
#define ARCANE_STATUS_TIMER_FIXED_CHROME_HEIGHT 61
#define ARCANE_STATUS_TIMER_ROW_CAPACITY 8u
#define ARCANE_STATUS_TIMER_ROW_HEIGHT 54
#define ARCANE_STATUS_TIMER_ROW_GAP 5
#define ARCANE_STATUS_TIMER_ROW_TOP 10
#define ARCANE_STATUS_TIMER_TEXT_SCALE 1
#define ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_SCALE 2
#define ARCANE_STATUS_TIMER_TEXT_FONT 4
#define ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE 3
#define ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR 0xFFE5D7B7u
#define ARCANE_STATUS_TIMER_HIGHLIGHT_TITLE_COLOR 0xFFFFD46Au
#define ARCANE_STATUS_TIMER_DETAIL_TEXT_COLOR 0xFFA8A79Cu
#define ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR 0xFFF4EBD2u
#define ARCANE_STATUS_TIMER_PHASE_TEXT_COLOR 0xFFC8B98Eu
#define ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR 0xFF777771u
#define ARCANE_STATUS_TIMER_ROW_PANEL_TINT_EVEN 0xFFFFFFFFu
#define ARCANE_STATUS_TIMER_ROW_PANEL_TINT_ODD 0xFFE8E2D6u
#define ARCANE_STATUS_TIMER_ACCENT_TINT 0xFFFFD46Au
#define ARCANE_STATUS_TIMER_TEXT_TITLE_CAPACITY 64u
#define ARCANE_STATUS_TIMER_TEXT_DETAIL_CAPACITY 160u
#define ARCANE_STATUS_TIMER_TEXT_COUNTDOWN_CAPACITY 32u
#define ARCANE_STATUS_TIMER_TEXT_PHASE_CAPACITY 32u
#define ARCANE_STATUS_TIMER_BUTTON_TINT 0xFFFFFFFFu
#define ARCANE_MINIMAP_WIDGET_GLOBAL_RVA 0x0051DF14u
#define ARCANE_MINIMAP_SELECTOR_REFRESH_CALLSITE_RVA 0x002F10F2u
#define ARCANE_MINIMAP_IMAGE_WIDGET_OFFSET 0xC8u
#define ARCANE_MINIMAP_SELECTOR_COUNT_OFFSET 0x160u
#define ARCANE_MINIMAP_IMAGE_STOCK_LEFT 9
#define ARCANE_MINIMAP_IMAGE_STOCK_TOP 48
#define ARCANE_MINIMAP_IMAGE_STOCK_RIGHT 155
#define ARCANE_MINIMAP_IMAGE_STOCK_BOTTOM 194
#define ARCANE_MINIMAP_IMAGE_COMPACT_LEFT ARCANE_MINIMAP_IMAGE_STOCK_LEFT
#define ARCANE_MINIMAP_IMAGE_COMPACT_TOP 30
#define ARCANE_MINIMAP_IMAGE_COMPACT_RIGHT ARCANE_MINIMAP_IMAGE_STOCK_RIGHT
#define ARCANE_MINIMAP_IMAGE_COMPACT_BOTTOM 194
#define ARCANE_MAP_BOSS_WIDGET_WIDTH 260
#define ARCANE_MAP_BOSS_WIDGET_HEIGHT 32
#define ARCANE_MAP_BOSS_WIDGET_GAP 6
#define ARCANE_MAP_BOSS_WIDGET_TOP_INSET 3
/* The minimap reserves a left strip at image-top level for the "Channel : N" readout (just below
   the clock). Drop the boss widget this far past the minimap-image top so it clears the channel
   line instead of sitting on it. */
#define ARCANE_MAP_BOSS_WIDGET_CLOCK_CLEARANCE 24
/* Gutter between the clock block's right edge and the minimap map image left edge. The widget's
   right edge aligns with the clock's right edge = map-image-left minus this gutter. */
#define ARCANE_MAP_BOSS_WIDGET_CLOCK_RIGHT_GUTTER 12
#define ARCANE_MAP_BOSS_WIDGET_MIN_LEFT 4
#define ARCANE_MAP_BOSS_LABEL_PADDING_X 7
#define ARCANE_MAP_BOSS_LABEL_PADDING_Y 5
#define ARCANE_MAP_BOSS_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_COMMUNITY_QUEST_CARD_DATA_LIST_RVA 0x0038D198u
#define ARCANE_COMMUNITY_QUEST_CARD_LOOKUP_RVA 0x000D3B88u
#define ARCANE_COMMUNITY_QUEST_CARD_INFO_DURATION_OFFSET 0x0Cu
#define ARCANE_COMMUNITY_QUEST_SLOT_CONTEXT_PTR_RVA 0x000CBD2Cu
#define ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA 0x000CEA00u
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
#define ARCANE_TITLE_FAVORITE_ROW_COUNT 12u
#define ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY 512u
#define ARCANE_TITLE_FAVORITE_FIRST_STOCK_COLUMN_LEFT 0x0Du
#define ARCANE_TITLE_FAVORITE_SECOND_STOCK_COLUMN_LEFT 0x2Bu
#define ARCANE_TITLE_FAVORITE_BUTTON_LEFT 0x49u
#define ARCANE_TITLE_FAVORITE_BUTTON_SIZE 0x0Fu
#define ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP 0x39u
#define ARCANE_TITLE_FAVORITE_BUTTON_ROW_HEIGHT 0x18u
#define ARCANE_TITLE_FAVORITE_HEADER_ICON_LEFT 0x49u
#define ARCANE_TITLE_FAVORITE_HEADER_ICON_TOP 0x1Fu
#define ARCANE_TITLE_FAVORITE_HEADER_ICON_SIZE 0x0Fu
#define ARCANE_TITLE_FAVORITE_HEADER_STAR_IMAGE_SHEET 0x5F000108u
#define ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT 0x61u
#define ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_TOP 0x31u
#define ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_WIDTH 0x03u
#define ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_HEIGHT 0x125u
#define ARCANE_TITLE_FAVORITE_TEXT_FRAME_LEFT 0x5Eu
#define ARCANE_TITLE_FAVORITE_TEXT_FRAME_RIGHT 0x119u
#define ARCANE_TITLE_FAVORITE_TEXT_FRAME_TOP 0x34u
#define ARCANE_TITLE_FAVORITE_TEXT_FRAME_BOTTOM 0x4Du
#define ARCANE_TITLE_FAVORITE_TEXT_BUTTON_RIGHT 0x118u
#define ARCANE_TITLE_FAVORITE_TEXT_BUTTON_BOTTOM 0x4Bu
#define ARCANE_TITLE_FAVORITE_TEXT_LAYER_LEFT 0x62u
#define ARCANE_TITLE_FAVORITE_TEXT_LAYER_RIGHT 0x110u
#define ARCANE_TITLE_FAVORITE_TEXT_LAYER_TOP 0x30u
#define ARCANE_TITLE_FAVORITE_TEXT_LAYER_BOTTOM 0x15Cu
#define ARCANE_TITLE_FAVORITE_STATE_FLAG 0x08u
#define ARCANE_TITLE_WINDOW_LEFT_PANEL_OFFSET 0xB4u
#define ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET 0xBCu
#define ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET 0xC0u
#define ARCANE_TITLE_WINDOW_TITLE_BUTTON_OFFSET 0xC4u
#define ARCANE_TITLE_WINDOW_SELECTED_ROW_FRAME_OFFSET 0xC8u
#define ARCANE_TITLE_WINDOW_TITLE_TEXT_LAYER_OFFSET 0xCCu
#define ARCANE_TITLE_WINDOW_FIRST_STOCK_BUTTONS_OFFSET 0xD0u
#define ARCANE_TITLE_WINDOW_SECOND_STOCK_BUTTONS_OFFSET 0x100u
#define ARCANE_TITLE_RECORD_CLIENT_ID_OFFSET 0x04u
#define ARCANE_TITLE_RECORD_STATUS_OFFSET 0x18u
#define ARCANE_TITLE_RECORD_DISPLAY_INDEX_OFFSET 0x1Cu
#define ARCANE_TITLE_RECORD_SIZE 0x20u
#define ARCANE_TITLE_LIST_ITEMS_OFFSET 0x04u
#define ARCANE_TITLE_LIST_LENGTH_OFFSET 0x08u
#define ARCANE_TITLE_SCROLL_OFFSET_OFFSET 0xA0u
#define ARCANE_TITLE_LIST_GET_RVA 0x0001CCF4u
#define ARCANE_TITLE_FAVORITE_CHECK_DESC_PTR_RVA 0x0038D168u
#define ARCANE_TITLE_FAVORITE_ACTIVE_CHECK_DESC_PTR_RVA 0x0038F79Cu
#define ARCANE_TITLE_SEPARATOR_CLASS_RVA 0x0009DD20u
#define ARCANE_TITLE_SEPARATOR_CTOR_RVA 0x000A1090u
#define ARCANE_TITLE_SEPARATOR_SET_STATE_COUNT_RVA 0x000A140Cu
#define ARCANE_TITLE_SEPARATOR_DESC_PTR_RVA 0x0038F3D4u
#define ARCANE_GOLD_EATER_ITEM_DATA_LIST_RVA 0x0038CA64u
#define ARCANE_GOLD_EATER_ITEM_LOOKUP_RVA 0x000D2838u
/*
 * Hallmark component stamp
 * Component: Fortuna native reward reel
 * Philosophy: atmospheric dark casino, compact native hierarchy, one restrained gold accent.
 * State map: default=READY; hover/active/focus=stock TEW text-button behavior;
 * disabled/loading=SPINNING; success=CLEAR; error=TRY_AGAIN.
 */
#define ARCANE_GOLD_EATER_WINDOW_WIDTH 560
#define ARCANE_GOLD_EATER_WINDOW_HEIGHT 220
#define ARCANE_GOLD_EATER_WINDOW_DRAG_HEIGHT 28
#define ARCANE_GOLD_EATER_REWARD_COUNT 10u
#define ARCANE_GOLD_EATER_NO_REWARD_INDEX 0xFFFFFFFFu
#define ARCANE_GOLD_EATER_REWARD_SLOT_KIND 0x0Du
#define ARCANE_GOLD_EATER_REEL_LEFT 14
#define ARCANE_GOLD_EATER_REEL_TOP 41
#define ARCANE_GOLD_EATER_REEL_RIGHT 530
#define ARCANE_GOLD_EATER_REEL_BOTTOM 103
#define ARCANE_GOLD_EATER_REEL_CELL_SIZE 44
#define ARCANE_GOLD_EATER_REEL_CELL_INSET 5
#define ARCANE_GOLD_EATER_ACTION_LEFT 194
#define ARCANE_GOLD_EATER_ACTION_TOP 136
#define ARCANE_GOLD_EATER_ACTION_RIGHT 350
#define ARCANE_GOLD_EATER_ACTION_BOTTOM 166
#define ARCANE_GOLD_EATER_ACTION_MODE_READY 0
#define ARCANE_GOLD_EATER_ACTION_MODE_SPINNING 1
#define ARCANE_GOLD_EATER_ACTION_MODE_CLEAR 2
#define ARCANE_GOLD_EATER_ACTION_MODE_ERROR 3
#define ARCANE_GOLD_EATER_BODY_TINT 0xFF2C241Bu
#define ARCANE_GOLD_EATER_REEL_TINT 0xFF40362Au
#define ARCANE_GOLD_EATER_CELL_TINT 0xFF665A47u
#define ARCANE_GOLD_EATER_SELECTOR_TINT 0xFFFFC95Au
#define ARCANE_GOLD_EATER_REWARD_IDLE_TINT 0xFFFFFFFFu
#define ARCANE_GOLD_EATER_COST_TEXT_COLOR 0xFFFFDDA0u
#define ARCANE_GOLD_EATER_STATUS_TEXT_COLOR 0xFFD6CDBEu
#define ARCANE_GOLD_EATER_ACTION_READY_TINT 0xFFC89243u
#define ARCANE_GOLD_EATER_ACTION_SPINNING_TINT 0xFF6A6258u
#define ARCANE_GOLD_EATER_ACTION_CLEAR_TINT 0xFF9B7B3Fu
#define ARCANE_GOLD_EATER_ACTION_ERROR_TINT 0xFF9A5C42u
#define ARCANE_GOLD_EATER_ACTION_READY_BORDER_DARK 0xFF744719u
#define ARCANE_GOLD_EATER_ACTION_SPINNING_BORDER_DARK 0xFF3B3834u
#define ARCANE_GOLD_EATER_ACTION_CLEAR_BORDER_DARK 0xFF5F491Fu
#define ARCANE_GOLD_EATER_ACTION_ERROR_BORDER_DARK 0xFF5A2F24u
#define ARCANE_GOLD_EATER_ACTION_READY_BORDER_LIGHT 0xFFFFD77Au
#define ARCANE_GOLD_EATER_ACTION_SPINNING_BORDER_LIGHT 0xFF8C8478u
#define ARCANE_GOLD_EATER_ACTION_CLEAR_BORDER_LIGHT 0xFFD9B45Fu
#define ARCANE_GOLD_EATER_ACTION_ERROR_BORDER_LIGHT 0xFFD98B6Au
#define ARCANE_GOLD_EATER_ACTION_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_GOLD_EATER_ACTION_TEXT_SHADOW_COLOR 0xFF1C1712u
#define ARCANE_DRAGON_FAIRY_CUSTOM_VISUAL_ID 67
#define ARCANE_DRAGON_FAIRY_STOCK_VISUAL_ID 66
#define ARCANE_DRAGON_FAIRY_RENDER_KEY 0x4FB09103u
#define ARCANE_DRAGON_FAIRY_SCALE_BITS 0x3FC00000u
#define ARCANE_DRAGON_FAIRY_LIGHT_TEXTURE_KEY 0x4FB05455u
#define ARCANE_DRAGON_FAIRY_CUSTOM_LIGHT_TEXTURE_KEY 0x4FB09155u
#define ARCANE_DRAGON_FAIRY_LIGHT_GEOMETRY_KEY 0x4FB001D7u
#define ARCANE_DRAGON_FAIRY_CUSTOM_LIGHT_GEOMETRY_KEY 0x4FB091D7u
static uintptr_t g_nscli_jump_back = 0;
static uintptr_t g_key_bind_original = 0;
static uintptr_t g_key_bind_release_original = 0;
static uintptr_t g_target_apply_continue = 0;
static uintptr_t g_hit_visual_update_continue = 0;
static uintptr_t g_hit_visual_aux_positive_continue = 0;
static uintptr_t g_hit_visual_aux_nonpositive_continue = 0;
static uintptr_t g_hit_visual_aux_invalid_continue = 0;
static uintptr_t g_hit_visual_callback_kind4_valid_continue = 0;
static uintptr_t g_hit_visual_callback_kind4_invalid_continue = 0;
static uintptr_t g_hit_visual_callback_default_continue = 0;
static uintptr_t g_stale_target_status_valid_continue = 0;
static uintptr_t g_native_ui_member_refresh_valid_continue = 0;
static uintptr_t g_native_ui_member_refresh_skip_continue = 0;
static uintptr_t g_world_player_update_valid_continue = 0;
static uintptr_t g_world_player_update_skip_continue = 0;
static uintptr_t g_world_player_manager_global_address = 0;
static uintptr_t g_missing_glyph_valid_continue = 0;
static uintptr_t g_missing_glyph_skip_continue = 0;
static uintptr_t g_missing_glyph_font_global_address = 0;
static uintptr_t g_fairy_visual_setup_original = 0;
static uintptr_t g_dragon_fairy_solid_render_continue = 0;
static uintptr_t g_client_connection_close_continue = 0;
static uintptr_t g_motion_dispatch_original = 0;
static uintptr_t g_motion_skill_event_jump_back = 0;
static uintptr_t g_custom_emote_dispatch_jump_back = 0;
static uintptr_t g_custom_emote_dispatch_return = 0;
static uintptr_t g_standard_info_ctor_original = 0;
static uintptr_t g_title_window_ctor_original = 0;
static uintptr_t g_title_window_refresh_original = 0;
static uintptr_t g_quickslot_mount_inventory_qset_return = 0;
static uintptr_t g_quickslot_mount_inventory_reject_return = 0;
static uintptr_t g_quickslot_mount_inventory_early_table_continue = 0;
static uintptr_t g_quickslot_mount_inventory_early_default_return = 0;
static uintptr_t g_quickslot_mount_inventory_early_qset_return = 0;
static uintptr_t g_quickslot_mount_inventory_qset_guard_continue = 0;
static uintptr_t g_quickslot_mount_inventory_qset_guard_reject = 0;
static uintptr_t g_sp_perfection_limited_card_accept_continue = 0;
static uintptr_t g_sp_perfection_limited_card_accept_accept = 0;
static uintptr_t g_sp_perfection_stone_resolver_continue = 0;
static uintptr_t g_wing_pre_out_of_range = 0;
static uintptr_t g_wing_pre_jump_table = 0;
static uintptr_t g_wing_tail_success = 0;
static uintptr_t g_wing_tail_init_call = 0;
static uintptr_t g_wing_tail_continue = 0;
static uint32_t g_wing_pre_style_max = 0;
static uintptr_t g_battle_pass_row_render_loop_continue = 0;
static uintptr_t g_battle_pass_row_render_loop_exit = 0;
static uintptr_t g_community_quest_button_create_jump_back = 0;
static uintptr_t g_community_quest_button_visible_call = 0;
static uintptr_t g_gold_eater_npc_interaction_continue = 0;
static uintptr_t g_family_reward_fxp_status_continue = 0;
static uintptr_t g_minimap_selector_refresh_original = 0;
static ArcaneNativeLease g_minimap_selector_refresh_widget_lease = {0};
#define g_minimap_selector_refresh_widget ARCANE_LEASE_OBJECT(g_minimap_selector_refresh_widget_lease)
static uintptr_t g_companion_partner_position_original = 0;
static uintptr_t g_companion_pet_position_original = 0;
static uintptr_t g_key_bind_game_address = 0;
static uintptr_t g_key_bind_key_ptr = 0;
static uint8_t g_key_bind_handled = 0;
static uint16_t g_key_bind_key_code = 0;
static uint8_t g_key_bind_modifier = 0;
static uint16_t g_key_bind_release_key_code = 0;
static uint8_t g_key_bind_release_modifier = 0;
static uint8_t g_custom_emote_dispatch_handled = 0;
static uint8_t g_motion_dispatch_handled = 0;
static uint8_t g_gold_eater_npc_interaction_blocked = 0;
static int32_t g_wing_pre_override_result = (int32_t)0x80000000u;
static int32_t g_wing_override_result = (int32_t)0x80000000u;
static ArcaneNativeLease g_community_quest_button_lease = {0};
static ArcaneNativeLease g_community_quest_button_root_lease = {0};
static ArcaneNativeLease g_community_quest_battle_pass_button_lease = {0};
#define g_community_quest_button ARCANE_LEASE_OBJECT(g_community_quest_button_lease)
#define g_community_quest_button_root ARCANE_LEASE_OBJECT(g_community_quest_button_root_lease)
#define g_community_quest_battle_pass_button ARCANE_LEASE_OBJECT(g_community_quest_battle_pass_button_lease)
static uintptr_t g_community_quest_shortcut_draw_original = 0;
static uint8_t g_community_quest_shortcut_draw_hook_installed = 0;
static ArcaneNativeLease g_community_quest_window_lease = {0};
static ArcaneNativeLease g_community_quest_window_root_lease = {0};
static ArcaneNativeLease g_community_quest_window_title_lease = {0};
static ArcaneNativeLease g_community_quest_window_header_lease = {0};
static ArcaneNativeLease g_community_quest_window_task_tab_panel_lease = {0};
static ArcaneNativeLease g_community_quest_window_personal_tab_panel_lease = {0};
static ArcaneNativeLease g_community_quest_window_header_label_lease = {0};
static ArcaneNativeLease g_community_quest_window_personal_tab_label_lease = {0};
static ArcaneNativeLease g_community_quest_window_body_lease = {0};
static ArcaneNativeLease g_community_quest_window_close_button_lease = {0};
static ArcaneNativeLease g_community_quest_window_navigation_panel_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_panel_lease = {0};
static ArcaneNativeLease g_community_quest_window_waiting_label_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_title_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_objective_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_progress_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_reward_name_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_remaining_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_gauge_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_status_lease = {0};
#define g_community_quest_window ARCANE_LEASE_OBJECT(g_community_quest_window_lease)
#define g_community_quest_window_root ARCANE_LEASE_OBJECT(g_community_quest_window_root_lease)
#define g_community_quest_window_title ARCANE_LEASE_OBJECT(g_community_quest_window_title_lease)
#define g_community_quest_window_header ARCANE_LEASE_OBJECT(g_community_quest_window_header_lease)
#define g_community_quest_window_task_tab_panel ARCANE_LEASE_OBJECT(g_community_quest_window_task_tab_panel_lease)
#define g_community_quest_window_personal_tab_panel ARCANE_LEASE_OBJECT(g_community_quest_window_personal_tab_panel_lease)
#define g_community_quest_window_header_label ARCANE_LEASE_OBJECT(g_community_quest_window_header_label_lease)
#define g_community_quest_window_personal_tab_label ARCANE_LEASE_OBJECT(g_community_quest_window_personal_tab_label_lease)
#define g_community_quest_window_body ARCANE_LEASE_OBJECT(g_community_quest_window_body_lease)
#define g_community_quest_window_close_button ARCANE_LEASE_OBJECT(g_community_quest_window_close_button_lease)
#define g_community_quest_window_navigation_panel ARCANE_LEASE_OBJECT(g_community_quest_window_navigation_panel_lease)
#define g_community_quest_window_detail_panel ARCANE_LEASE_OBJECT(g_community_quest_window_detail_panel_lease)
#define g_community_quest_window_waiting_label ARCANE_LEASE_OBJECT(g_community_quest_window_waiting_label_lease)
#define g_community_quest_window_detail_title ARCANE_LEASE_OBJECT(g_community_quest_window_detail_title_lease)
#define g_community_quest_window_detail_objective ARCANE_LEASE_OBJECT(g_community_quest_window_detail_objective_lease)
#define g_community_quest_window_detail_progress ARCANE_LEASE_OBJECT(g_community_quest_window_detail_progress_lease)
#define g_community_quest_window_detail_reward_name ARCANE_LEASE_OBJECT(g_community_quest_window_detail_reward_name_lease)
#define g_community_quest_window_detail_remaining ARCANE_LEASE_OBJECT(g_community_quest_window_detail_remaining_lease)
#define g_community_quest_window_detail_gauge ARCANE_LEASE_OBJECT(g_community_quest_window_detail_gauge_lease)
#define g_community_quest_window_detail_status ARCANE_LEASE_OBJECT(g_community_quest_window_detail_status_lease)
static uint8_t g_community_quest_button_creation_enabled = 0;
static uint8_t g_community_quest_window_dragging = 0;
static int16_t g_community_quest_window_drag_offset_x = 0;
static int16_t g_community_quest_window_drag_offset_y = 0;
static uint32_t g_community_quest_active_tab = 0;
static uint32_t g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
static uint32_t g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
static const uint16_t g_community_quest_button_descriptors[3][4] = {
    {400, 454, 30, 30},
    {430, 454, 30, 30},
    {460, 454, 30, 30},
};
static const uint16_t g_status_timer_button_descriptors[3][4] = {
    {0, 0, 30, 30},
    {30, 0, 30, 30},
    {60, 0, 30, 30},
};
static const uint16_t g_title_favorite_header_star_descriptor[4] = {490, 454, 15, 15};
#define ARCANE_COMMUNITY_QUEST_TEXT_TITLE_CAPACITY 64u
#define ARCANE_COMMUNITY_QUEST_TEXT_OBJECTIVE_CAPACITY 160u
#define ARCANE_COMMUNITY_QUEST_TEXT_PROGRESS_CAPACITY 96u
#define ARCANE_COMMUNITY_QUEST_TEXT_REWARD_NAME_CAPACITY 96u
#define ARCANE_COMMUNITY_QUEST_TEXT_REMAINING_CAPACITY 48u
typedef struct ArcaneCommunityQuestRowWidgets
{
    ArcaneNativeLease panel;
    ArcaneNativeLease title_label;
    ArcaneNativeLease progress_label;
    char title[ARCANE_COMMUNITY_QUEST_TEXT_TITLE_CAPACITY];
    char objective[ARCANE_COMMUNITY_QUEST_TEXT_OBJECTIVE_CAPACITY];
    char progress[ARCANE_COMMUNITY_QUEST_TEXT_PROGRESS_CAPACITY];
    char reward_name[ARCANE_COMMUNITY_QUEST_TEXT_REWARD_NAME_CAPACITY];
    uint32_t progress_percent;
    uint32_t reward_buff_card_id;
    uint8_t completed;
    uint8_t visible;
} ArcaneCommunityQuestRowWidgets;

typedef struct ArcaneCommunityQuestDetailReward
{
    ArcaneNativeLease slot;
    ArcaneNativeLease slot_data;
    uint32_t row_index;
    uint32_t reward_buff_card_id;
} ArcaneCommunityQuestDetailReward;

static ArcaneCommunityQuestRowWidgets g_community_quest_rows[ARCANE_COMMUNITY_QUEST_ROW_COUNT];
static uint32_t g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
static char g_community_quest_remaining_text[ARCANE_COMMUNITY_QUEST_TEXT_REMAINING_CAPACITY];
static ArcaneCommunityQuestDetailReward g_community_quest_detail_reward = {0};

static void arcane_community_quest_clear_reward_buff_hover_info(void);
static void arcane_community_quest_clear_detail_reward_slot(void);
static int arcane_community_quest_configure_detail_reward_slot(
    uint32_t row_index,
    uint32_t reward_buff_card_id);
static void arcane_community_quest_reset_local_window_state(void);
static void arcane_community_quest_refresh_navigation_style(void);
static void arcane_community_quest_refresh_selected_detail(void);
static uintptr_t arcane_community_quest_create_label(
    uintptr_t parent_widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom,
    uint32_t color,
    const char* text);

typedef struct ArcaneStatusTimerRowData
{
    char title[ARCANE_STATUS_TIMER_TEXT_TITLE_CAPACITY];
    char detail[ARCANE_STATUS_TIMER_TEXT_DETAIL_CAPACITY];
    char countdown[ARCANE_STATUS_TIMER_TEXT_COUNTDOWN_CAPACITY];
    char phase[ARCANE_STATUS_TIMER_TEXT_PHASE_CAPACITY];
    uint32_t phase_kind;
    uint8_t highlighted;
    uint8_t inactive;
    uint8_t visible;
} ArcaneStatusTimerRowData;

typedef struct ArcaneStatusTimerRowWidgets
{
    ArcaneNativeLease panel;
    ArcaneNativeLease accent_panel;
    ArcaneNativeLease title_label;
    ArcaneNativeLease detail_label;
    ArcaneNativeLease countdown_label;
    ArcaneNativeLease phase_label;
    ArcaneStatusTimerRowData committed;
    ArcaneStatusTimerRowData staged;
    uint8_t staged_received;
} ArcaneStatusTimerRowWidgets;

typedef struct ArcaneSpecialistBuildSetSelector
{
    ArcaneNativeLease window;
    ArcaneNativeLease parent;
    ArcaneNativeLease buttons[2];
    uintptr_t click_context_token;
    uint64_t transport_id;
    uint32_t active;
    uint32_t last_draw_tick_ms;
    uint8_t second_unlocked;
} ArcaneSpecialistBuildSetSelector;

typedef struct ArcaneSlInfoPageChildState
{
    uint16_t offset;
    uint8_t captured;
    uint8_t visible;
    uint8_t interactive;
} ArcaneSlInfoPageChildState;

static ArcaneNativeLease g_status_timer_button_lease = {0};
static ArcaneNativeLease g_status_timer_button_root_lease = {0};
static ArcaneNativeLease g_status_timer_battle_pass_button_lease = {0};
#define g_status_timer_button ARCANE_LEASE_OBJECT(g_status_timer_button_lease)
#define g_status_timer_button_root ARCANE_LEASE_OBJECT(g_status_timer_button_root_lease)
#define g_status_timer_battle_pass_button ARCANE_LEASE_OBJECT(g_status_timer_battle_pass_button_lease)
static uint8_t g_status_timer_button_creation_enabled = 0;
static ArcaneNativeLease g_status_timer_window_lease = {0};
static ArcaneNativeLease g_status_timer_window_root_lease = {0};
static ArcaneNativeLease g_status_timer_window_title_lease = {0};
static ArcaneNativeLease g_status_timer_window_body_lease = {0};
static ArcaneNativeLease g_status_timer_window_close_button_lease = {0};
static ArcaneNativeLease g_status_timer_window_waiting_label_lease = {0};
#define g_status_timer_window ARCANE_LEASE_OBJECT(g_status_timer_window_lease)
#define g_status_timer_window_root ARCANE_LEASE_OBJECT(g_status_timer_window_root_lease)
#define g_status_timer_window_title ARCANE_LEASE_OBJECT(g_status_timer_window_title_lease)
#define g_status_timer_window_body ARCANE_LEASE_OBJECT(g_status_timer_window_body_lease)
#define g_status_timer_window_close_button ARCANE_LEASE_OBJECT(g_status_timer_window_close_button_lease)
#define g_status_timer_window_waiting_label ARCANE_LEASE_OBJECT(g_status_timer_window_waiting_label_lease)
static ArcaneStatusTimerRowWidgets g_status_timer_rows[ARCANE_STATUS_TIMER_ROW_CAPACITY];
static uint8_t g_status_timer_tree_ready = 0;
static uint32_t g_status_timer_update_row_count = 0;
static uint8_t g_status_timer_update_loading = 0;
static uint8_t g_status_timer_update_active = 0;
static uint32_t g_status_timer_committed_row_count = ARCANE_STATUS_TIMER_ROW_CAPACITY + 1u;
static uint8_t g_status_timer_committed_loading = 2u;

static uintptr_t g_sl_info_update_original = 0;
static ArcaneNativeLease g_sl_info_update_widget_lease = {0};
#define g_sl_info_update_widget ARCANE_LEASE_OBJECT(g_sl_info_update_widget_lease)
static uintptr_t g_sl_info_update_widget_vtable = 0;
static uint8_t g_sl_info_update_identity_valid = 0;
static uintptr_t g_sl_info_visibility_set_visible_fn = 0;
static uintptr_t g_sl_info_visibility_clear_capture_fn = 0;
static uintptr_t g_sl_info_visibility_set_active_control_fn = 0;
static uintptr_t g_sl_info_draw_original = 0;
static uintptr_t* g_sl_info_draw_slot = 0;
static uint8_t g_sl_info_draw_hook_installed = 0;
static uintptr_t g_sl_info_window_vtable = 0;
static ArcaneSpecialistBuildSetSelector g_specialist_build_set_selectors[ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT];
static uintptr_t g_specialist_build_set_click_context = 0;
static uintptr_t g_specialist_build_set_next_click_context_token = 1;
static uint8_t g_specialist_build_set_cached_state_valid = 0;
static uint32_t g_specialist_build_set_cached_active = 1;
static uint8_t g_specialist_build_set_cached_second_unlocked = 1;
static uint64_t g_specialist_build_set_cached_transport_id = 0;
static uint8_t g_sl_info_update_restore_rect = 0;
static int16_t g_sl_info_update_rect_left = 0;
static int16_t g_sl_info_update_rect_top = 0;
static int16_t g_sl_info_update_rect_right = 0;
static int16_t g_sl_info_update_rect_bottom = 0;
static uint8_t g_sl_info_update_restore_page_state = 0;
static uint64_t g_sl_info_update_page_transport_id = 0;
static uint32_t g_sl_info_update_page_active = 1;
static uint8_t g_sl_info_update_page_second_unlocked = 1;
static uint8_t g_sl_info_update_restore_stock_page_state = 0;
static uint8_t g_sl_info_update_stock_point_page_visible = 0;
static uint64_t g_sl_info_update_stock_page_transport_id = 0;
static ArcaneSlInfoPageChildState
    g_sl_info_update_stock_page_children[ARCANE_SLINFO_POINT_PAGE_CHILD_COUNT];

static ArcaneNativeLease g_map_boss_widget_lease = {0};
static ArcaneNativeLease g_map_boss_widget_root_lease = {0};
static ArcaneNativeLease g_map_boss_widget_label_lease = {0};
#define g_map_boss_widget ARCANE_LEASE_OBJECT(g_map_boss_widget_lease)
#define g_map_boss_widget_root ARCANE_LEASE_OBJECT(g_map_boss_widget_root_lease)
#define g_map_boss_widget_label ARCANE_LEASE_OBJECT(g_map_boss_widget_label_lease)

static ArcaneNativeLease g_title_favorite_owner_lease = {0};
#define g_title_favorite_owner ARCANE_LEASE_OBJECT(g_title_favorite_owner_lease)
typedef struct ArcaneTitleFavoriteButtonLeases
{
    uintptr_t objects[ARCANE_TITLE_FAVORITE_ROW_COUNT];
    ArcaneNativeLease leases[ARCANE_TITLE_FAVORITE_ROW_COUNT];
} ArcaneTitleFavoriteButtonLeases;
static ArcaneTitleFavoriteButtonLeases g_title_favorite_button_leases = {0};
#define g_title_favorite_buttons arcane_native_lease_array_objects( \
    g_title_favorite_button_leases.objects, \
    g_title_favorite_button_leases.leases, \
    ARCANE_TITLE_FAVORITE_ROW_COUNT, \
    0x400u)
static uint8_t g_title_favorite_button_active_skin[ARCANE_TITLE_FAVORITE_ROW_COUNT];
static uint8_t g_title_favorite_button_checked_state[ARCANE_TITLE_FAVORITE_ROW_COUNT];
static volatile LONG g_title_favorite_sync_running = 0;
static ArcaneNativeLease g_title_favorite_header_icon_lease = {0};
#define g_title_favorite_header_icon ARCANE_LEASE_OBJECT(g_title_favorite_header_icon_lease)
static ArcaneNativeLease g_title_favorite_name_separator_lease = {0};
#define g_title_favorite_name_separator ARCANE_LEASE_OBJECT(g_title_favorite_name_separator_lease)
static ArcaneNativeLease g_title_favorite_click_parent_lease = {0};
static ArcaneNativeLease g_title_favorite_click_button_lease = {0};
static ArcaneNativeLease g_title_favorite_pending_window_lease = {0};
#define g_title_favorite_click_parent ARCANE_LEASE_OBJECT(g_title_favorite_click_parent_lease)
#define g_title_favorite_click_button ARCANE_LEASE_OBJECT(g_title_favorite_click_button_lease)
#define g_title_favorite_pending_window ARCANE_LEASE_OBJECT(g_title_favorite_pending_window_lease)
static uint32_t g_title_favorite_pending_attempts = 0;
static volatile LONG g_title_favorite_pending_click_ready = 0;
static int32_t g_title_favorite_pending_click_title_id = -1;
static int32_t g_title_favorite_pending_click_favorite = 0;
static int32_t g_title_favorite_state_ids[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
static uint8_t g_title_favorite_state_values[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
static uint32_t g_title_favorite_state_count = 0;
static int32_t g_title_favorite_character_id = 0;
static int32_t g_title_favorite_state_character_id = 0;
static ArcaneNativeLease g_title_favorite_order_owner_lease = {0};
#define g_title_favorite_order_owner ARCANE_LEASE_OBJECT(g_title_favorite_order_owner_lease)
static uint32_t g_title_favorite_order_signature = 0;
static uint32_t g_title_favorite_order_count = 0;
static uint8_t g_title_favorite_order_dirty = 1;

typedef struct ArcaneGoldEaterRewardSlot
{
    ArcaneNativeLease slot;
    ArcaneNativeLease slot_data;
    uint32_t item_vnum;
    uint32_t amount;
    uint32_t tier;
    uint8_t visible;
    uint8_t selected;
} ArcaneGoldEaterRewardSlot;

static ArcaneNativeLease g_gold_eater_window_lease = {0};
static ArcaneNativeLease g_gold_eater_window_root_lease = {0};
static ArcaneNativeLease g_gold_eater_window_title_lease = {0};
static ArcaneNativeLease g_gold_eater_window_body_lease = {0};
static ArcaneNativeLease g_gold_eater_window_close_button_lease = {0};
static ArcaneNativeLease g_gold_eater_reel_panel_lease = {0};
static ArcaneNativeLease g_gold_eater_selector_panel_lease = {0};
#define g_gold_eater_window ARCANE_LEASE_OBJECT(g_gold_eater_window_lease)
#define g_gold_eater_window_root ARCANE_LEASE_OBJECT(g_gold_eater_window_root_lease)
#define g_gold_eater_window_title ARCANE_LEASE_OBJECT(g_gold_eater_window_title_lease)
#define g_gold_eater_window_body ARCANE_LEASE_OBJECT(g_gold_eater_window_body_lease)
#define g_gold_eater_window_close_button ARCANE_LEASE_OBJECT(g_gold_eater_window_close_button_lease)
#define g_gold_eater_reel_panel ARCANE_LEASE_OBJECT(g_gold_eater_reel_panel_lease)
#define g_gold_eater_selector_panel ARCANE_LEASE_OBJECT(g_gold_eater_selector_panel_lease)
typedef struct ArcaneGoldEaterReelCellPanelLeases
{
    uintptr_t objects[ARCANE_GOLD_EATER_REWARD_COUNT];
    ArcaneNativeLease leases[ARCANE_GOLD_EATER_REWARD_COUNT];
} ArcaneGoldEaterReelCellPanelLeases;
static ArcaneGoldEaterReelCellPanelLeases g_gold_eater_reel_cell_panel_leases = {0};
#define g_gold_eater_reel_cell_panels arcane_native_lease_array_objects( \
    g_gold_eater_reel_cell_panel_leases.objects, \
    g_gold_eater_reel_cell_panel_leases.leases, \
    ARCANE_GOLD_EATER_REWARD_COUNT, \
    0x400u)
static ArcaneNativeLease g_gold_eater_spin_button_lease = {0};
static ArcaneNativeLease g_gold_eater_status_label_lease = {0};
static ArcaneNativeLease g_gold_eater_cost_label_lease = {0};
#define g_gold_eater_spin_button ARCANE_LEASE_OBJECT(g_gold_eater_spin_button_lease)
#define g_gold_eater_status_label ARCANE_LEASE_OBJECT(g_gold_eater_status_label_lease)
#define g_gold_eater_cost_label ARCANE_LEASE_OBJECT(g_gold_eater_cost_label_lease)
static uint32_t g_gold_eater_selected_index = ARCANE_GOLD_EATER_NO_REWARD_INDEX;
static uint8_t g_gold_eater_action_mode = ARCANE_GOLD_EATER_ACTION_MODE_READY;
static ArcaneGoldEaterRewardSlot g_gold_eater_rewards[ARCANE_GOLD_EATER_REWARD_COUNT];
static const int16_t g_gold_eater_reward_positions[ARCANE_GOLD_EATER_REWARD_COUNT][2] = {
    {30, 55}, {80, 55}, {130, 55}, {180, 55}, {230, 55},
    {280, 55}, {330, 55}, {380, 55}, {430, 55}, {480, 55}
};

static void arcane_gold_eater_clear_cached_window(void)
{
    g_gold_eater_window = 0;
    g_gold_eater_window_root = 0;
    g_gold_eater_window_title = 0;
    g_gold_eater_window_body = 0;
    g_gold_eater_window_close_button = 0;
    g_gold_eater_reel_panel = 0;
    g_gold_eater_selector_panel = 0;
    arcane_native_lease_array_clear(
        g_gold_eater_reel_cell_panel_leases.objects,
        g_gold_eater_reel_cell_panel_leases.leases,
        ARCANE_GOLD_EATER_REWARD_COUNT);
    g_gold_eater_spin_button = 0;
    g_gold_eater_status_label = 0;
    g_gold_eater_cost_label = 0;
    memset(g_gold_eater_rewards, 0, sizeof(g_gold_eater_rewards));
    g_gold_eater_selected_index = ARCANE_GOLD_EATER_NO_REWARD_INDEX;
    g_gold_eater_action_mode = ARCANE_GOLD_EATER_ACTION_MODE_READY;
    g_gold_eater_npc_interaction_blocked = 0;
}

static int __cdecl arcane_gold_eater_native_window_is_visible(void)
{
    int visible = 0;

    __try
    {
        visible = arcane_gold_eater_cached_window_is_current() &&
                  *(uint8_t*)(g_gold_eater_window + 0x18) != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        visible = 0;
    }

    return visible;
}

static int __cdecl arcane_status_timer_native_window_is_visible(void)
{
    int visible = 0;

    __try
    {
        visible = g_status_timer_window != 0 && *(uint8_t*)(g_status_timer_window + 0x18) != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        visible = 0;
    }

    return visible;
}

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

static void arcane_setup_loaded_icon_tint(
    uintptr_t exe_base,
    void* icon_object,
    uint32_t icon_tint)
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
        mov edx, icon_tint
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

static uintptr_t g_nos0577_packet_send_original = 0;

static char* arcane_prepare_nos0577_sent_packet(char* packet)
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
            return delphi_packet;
        }
    }

    arcane_rewrite_sent_packet(packet);
    return NULL;
}

__declspec(naked) void arcane_nos0577_packet_send_call_hook(void)
{
    __asm
    {
        pushad
        pushfd

        mov eax, dword ptr[esp + 24]
        push eax
        call arcane_prepare_nos0577_sent_packet
        add esp, 4
        test eax, eax
        jz done
        mov dword ptr[esp + 24], eax

    done:
        popfd
        popad
        jmp dword ptr[g_nos0577_packet_send_original]
    }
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

__declspec(dllexport) int arcane_update_ftpt_gauge(
    void* set_max_addr,
    void* set_value_addr,
    uintptr_t gauge,
    int32_t current,
    int32_t max)
{
    if (set_max_addr == NULL || set_value_addr == NULL || gauge == 0 || max <= 0)
    {
        return 0;
    }

    if (current < 0)
    {
        current = 0;
    }
    if (current > max)
    {
        current = max;
    }

    __asm
    {
        mov eax, gauge
        mov edx, max
        call set_max_addr
        mov eax, gauge
        mov edx, current
        call set_value_addr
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

static int arcane_try_get_visible_icon_renderer(
    uint32_t exe_base,
    uint32_t renderer_ptr_rva,
    uint32_t renderer_slot_offset,
    uint32_t renderer_max_slot_offset,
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

    if (renderer_slot_offset > renderer_max_slot_offset ||
        (renderer_slot_offset % sizeof(uintptr_t)) != 0)
    {
        return 0;
    }

    __try
    {
        renderer_storage = *(const uintptr_t*)(uintptr_t)(exe_base + renderer_ptr_rva);
        if (renderer_storage == 0)
        {
            return 0;
        }

        icon_object_address = *(const uintptr_t*)(renderer_storage + renderer_slot_offset);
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

__declspec(dllexport) int arcane_try_get_visible_reputation_icon_renderer(
    uint32_t exe_base,
    uint32_t renderer_slot_offset,
    void** out_icon_object,
    uint16_t** out_image_id_slot)
{
    return arcane_try_get_visible_icon_renderer(
        exe_base,
        ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_PTR_RVA,
        renderer_slot_offset,
        ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_MAX_SLOT_OFFSET,
        out_icon_object,
        out_image_id_slot);
}

__declspec(dllexport) int arcane_try_get_visible_role_icon_renderer(
    uint32_t exe_base,
    void** out_icon_object,
    uint16_t** out_image_id_slot)
{
    return arcane_try_get_visible_icon_renderer(
        exe_base,
        ARCANE_ROLE_VISIBLE_ROLE_ICON_RENDERER_PTR_RVA,
        0,
        0,
        out_icon_object,
        out_image_id_slot);
}

__declspec(dllexport) int arcane_try_read_reputation_icon_tint(
    uint32_t exe_base,
    uint32_t* out_icon_tint)
{
    if (exe_base == 0 || out_icon_tint == NULL)
    {
        return 0;
    }

    *out_icon_tint = 0;

    __try
    {
        *out_icon_tint = *(const uint32_t*)(uintptr_t)(exe_base + ARCANE_ROLE_REPUTATION_ICON_TINT_VALUE_RVA);
        return *out_icon_tint != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *out_icon_tint = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_draw_extra_left_nameplate_icon(
    uint32_t exe_base,
    void* icon_object,
    uint16_t* image_id_slot,
    uint32_t icon_tint,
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

        if (icon_tint != 0)
        {
            arcane_setup_loaded_icon_tint(exe_base, icon_object, icon_tint);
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

static uint8_t arcane_native_pointer_is_writable_object(uintptr_t pointer, size_t required_size)
{
    return (uint8_t)arcane_native_memory_range_has_access(pointer, required_size, 1, 1);
}

static uint8_t arcane_native_pointer_is_readable_object(uintptr_t pointer, size_t required_size)
{
    return (uint8_t)arcane_native_memory_range_has_access(pointer, required_size, 1, 0);
}

static uint8_t arcane_native_pointer_is_executable(uintptr_t pointer)
{
    return (uint8_t)arcane_native_memory_range_has_execute_access(pointer, 1);
}

static int arcane_native_lease_capture(
    ArcaneNativeLease* lease,
    uintptr_t object,
    uintptr_t owner,
    uintptr_t identity_address,
    uintptr_t identity_value,
    uint32_t generation,
    uint32_t ui_thread_id,
    size_t required_size)
{
    arcane_native_lease_clear(lease);
    if (object == 0 ||
        !arcane_native_memory_range_has_access(object, required_size, 1, 0) ||
        (owner != 0 &&
         !arcane_native_memory_range_has_access(owner, sizeof(uintptr_t), 1, 0)))
    {
        return 0;
    }
    __try
    {
        lease->object = object;
        lease->expected_vtable = *(uintptr_t*)object;
        lease->owner = owner;
        lease->expected_owner_vtable = owner == 0 ? 0 : *(uintptr_t*)owner;
        lease->identity_address = identity_address;
        lease->identity_value = identity_address == 0 ? object : identity_value;
        lease->generation = generation;
        lease->ui_thread_id = ui_thread_id;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_native_lease_clear(lease);
        return 0;
    }
    return arcane_native_lease_validate(
        lease,
        generation,
        ui_thread_id,
        required_size,
        1);
}

static uintptr_t* arcane_native_lease_slot(ArcaneNativeLease* lease, size_t required_size)
{
    uint32_t configured_thread;
    uint32_t current_thread;
    uint32_t generation;

    configured_thread = arcane_native_ui_thread_id();
    current_thread = GetCurrentThreadId();
    generation = arcane_native_screen_generation();
    if (configured_thread != 0 && configured_thread != current_thread)
    {
        arcane_native_lease_clear(lease);
        return &lease->object;
    }
    if (lease->object == 0)
    {
        arcane_native_lease_clear(lease);
        return &lease->object;
    }
    if (lease->expected_vtable == 0 ||
        (lease->identity_address == 0 && lease->identity_value != lease->object))
    {
        uintptr_t object = lease->object;
        if (!arcane_native_lease_capture(
                lease,
                object,
                0,
                0,
                object,
                generation,
                current_thread,
                required_size))
        {
            arcane_native_lease_clear(lease);
        }
        return &lease->object;
    }
    if (!arcane_native_lease_validate(
            lease,
            generation,
            current_thread,
            required_size,
            1))
    {
        arcane_native_lease_clear(lease);
    }
    return &lease->object;
}

static uintptr_t* arcane_native_lease_array_objects(
    uintptr_t* objects,
    ArcaneNativeLease* leases,
    size_t count,
    size_t required_size)
{
    size_t index;
    for (index = 0; index < count; index++)
    {
        if (leases[index].object != objects[index])
        {
            leases[index].object = objects[index];
        }
        arcane_native_lease_slot(&leases[index], required_size);
        objects[index] = leases[index].object;
    }
    return objects;
}

static void arcane_native_lease_array_clear(
    uintptr_t* objects,
    ArcaneNativeLease* leases,
    size_t count)
{
    size_t index;
    for (index = 0; index < count; index++)
    {
        objects[index] = 0;
        arcane_native_lease_clear(&leases[index]);
    }
}

static void arcane_hit_visual_update_mark_dropped(uintptr_t visual)
{
    if (visual < 0x10000u || !arcane_native_pointer_is_writable_object(visual, 0x14))
    {
        return;
    }

    __try
    {
        *(uint8_t*)(visual + 0x0C) = 0xFF;
        *(uintptr_t*)(visual + 0x08) = 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static int arcane_hit_visual_update_should_drop(uintptr_t visual)
{
    uintptr_t entity;
    uint32_t cached_id;
    uint32_t current_id;
    uint8_t entity_type;

    if (visual < 0x10000u || !arcane_native_pointer_is_writable_object(visual, 0x14))
    {
        return 1;
    }

    __try
    {
        entity = *(uintptr_t*)(visual + 0x08);
        cached_id = *(uint32_t*)(visual + 0x10);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 1;
    }

    if (entity == 0)
    {
        return 0;
    }

    if (entity < 0x10000u || !arcane_native_pointer_is_readable_object(entity, 0x1F4))
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 1;
    }

    __try
    {
        entity_type = *(uint8_t*)(entity + 0x04);
        current_id = *(uint32_t*)(entity + 0x08);

        if (current_id == 0xFFFFFFFFu || current_id != cached_id)
        {
            arcane_hit_visual_update_mark_dropped(visual);
            return 1;
        }

        if (entity_type < 1 || entity_type > 4)
        {
            arcane_hit_visual_update_mark_dropped(visual);
            return 1;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 1;
    }

    return 0;
}

#define ARCANE_HIT_AUX_INVALID 0
#define ARCANE_HIT_AUX_NONPOSITIVE 1
#define ARCANE_HIT_AUX_POSITIVE 2
#define ARCANE_OBJECT_MANAGER_ROOT_RVA 0x0038C484u

static int arcane_hit_visual_aux_branch_decision(uintptr_t entity, uint32_t* read_count)
{
    uintptr_t aux;
    int32_t value;

    if (entity < 0x10000u || !arcane_native_pointer_is_readable_object(entity, 0xC0))
    {
        return ARCANE_HIT_AUX_INVALID;
    }

    __try
    {
        aux = *(uintptr_t*)(entity + 0xBC);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return ARCANE_HIT_AUX_INVALID;
    }
    if (aux < 0x10000u || !arcane_native_pointer_is_readable_object(aux, 0x08))
    {
        return ARCANE_HIT_AUX_INVALID;
    }

    __try
    {
        value = *(int32_t*)(aux + 0x04);
        if (read_count != NULL)
        {
            ++*read_count;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return ARCANE_HIT_AUX_INVALID;
    }
    return value > 0 ? ARCANE_HIT_AUX_POSITIVE : ARCANE_HIT_AUX_NONPOSITIVE;
}

static int arcane_hit_visual_call_entity_callback_guarded(
    uintptr_t visual,
    uintptr_t entity,
    uint32_t visual_kind,
    uint32_t* callback_count)
{
    uintptr_t exe_base;
    uintptr_t vtable;
    uintptr_t callback;
    uint32_t entity_id;
    uint8_t entity_type;
    uint32_t generation;

    generation = arcane_native_world_generation();
    if (entity < 0x10000u ||
        !arcane_native_pointer_is_readable_object(entity, 0x0C))
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 0;
    }

    exe_base = arcane_main_module_base();
    __try
    {
        vtable = *(uintptr_t*)entity;
        entity_type = *(uint8_t*)(entity + 0x04);
        entity_id = *(uint32_t*)(entity + 0x08);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 0;
    }
    if (exe_base == 0 ||
        entity_type < 1 || entity_type > 4 || entity_id == 0xFFFFFFFFu ||
        vtable < exe_base || vtable >= exe_base + 0x00600000u ||
        !arcane_native_pointer_is_readable_object(vtable, 0x4C))
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 0;
    }

    __try
    {
        callback = *(uintptr_t*)(vtable + 0x48);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 0;
    }
    if (!arcane_native_pointer_is_executable(callback) ||
        generation != arcane_native_world_generation())
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 0;
    }

    __try
    {
        if (callback_count != NULL)
        {
            ++*callback_count;
        }
        __asm
        {
            mov edx, visual_kind
            mov eax, entity
            mov cl, 1
            call callback
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_hit_visual_update_mark_dropped(visual);
        return 0;
    }
    return 1;
}

static int arcane_stale_target_entity_is_live(uintptr_t entity, int require_object_manager)
{
    uintptr_t exe_base;
    uintptr_t vtable;
    uintptr_t manager_wrapper;
    uintptr_t manager;
    uintptr_t current_player;
    uintptr_t type_state;
    uint32_t entity_id;
    uint32_t generation;
    uint8_t entity_type;

    generation = arcane_native_world_generation();
    if (entity < 0x10000u ||
        !arcane_native_pointer_is_readable_object(entity, 0x1C8))
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    __try
    {
        vtable = *(uintptr_t*)entity;
        entity_type = *(uint8_t*)(entity + 0x04);
        entity_id = *(uint32_t*)(entity + 0x08);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    if (entity_type < 1 || entity_type > 4 || entity_id == 0xFFFFFFFFu ||
        vtable == 0 || !arcane_native_pointer_is_readable_object(vtable, sizeof(uintptr_t)))
    {
        return 0;
    }
    if (entity_type == 3)
    {
        __try
        {
            type_state = *(uintptr_t*)(entity + 0x1C4);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
        if (type_state == 0 || !arcane_native_pointer_is_readable_object(type_state, 0x10))
        {
            return 0;
        }
    }

    if (require_object_manager)
    {
        if (exe_base == 0 || vtable < exe_base || vtable >= exe_base + 0x00600000u ||
            !arcane_native_pointer_is_readable_object(
                exe_base + ARCANE_OBJECT_MANAGER_ROOT_RVA,
                sizeof(uintptr_t)))
        {
            return 0;
        }
        __try
        {
            manager_wrapper = *(uintptr_t*)(exe_base + ARCANE_OBJECT_MANAGER_ROOT_RVA);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
        if (manager_wrapper == 0 ||
            !arcane_native_pointer_is_readable_object(manager_wrapper, sizeof(uintptr_t)))
        {
            return 0;
        }
        __try
        {
            manager = *(uintptr_t*)manager_wrapper;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
        if (manager == 0 || !arcane_native_pointer_is_readable_object(manager, 0x24))
        {
            return 0;
        }
        __try
        {
            current_player = *(uintptr_t*)(manager + 0x20);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
        if (current_player == 0 ||
            !arcane_native_pointer_is_readable_object(current_player, 0x154))
        {
            return 0;
        }
    }

    if (generation != arcane_native_world_generation())
    {
        return 0;
    }
    __try
    {
        return *(uintptr_t*)entity == vtable &&
            *(uint8_t*)(entity + 0x04) == entity_type &&
            *(uint32_t*)(entity + 0x08) == entity_id;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_crash_guard_test_hit_aux_branch(
    uintptr_t entity,
    uint32_t* read_count)
{
    return arcane_hit_visual_aux_branch_decision(entity, read_count);
}

__declspec(dllexport) int arcane_crash_guard_test_hit_callback(
    uintptr_t visual,
    uintptr_t entity,
    uint32_t visual_kind,
    uint32_t* callback_count)
{
    return arcane_hit_visual_call_entity_callback_guarded(
        visual,
        entity,
        visual_kind,
        callback_count);
}

__declspec(dllexport) int arcane_crash_guard_test_target_entry(
    uintptr_t context,
    uintptr_t entity,
    uintptr_t* out_context,
    uintptr_t* out_entity)
{
    if (!arcane_stale_target_entity_is_live(entity, 0))
    {
        return 0;
    }
    if (out_context != NULL)
    {
        *out_context = context;
    }
    if (out_entity != NULL)
    {
        *out_entity = entity;
    }
    return 1;
}

static int arcane_native_ui_member_refresh_value(uintptr_t window, int32_t* out_value)
{
    uintptr_t member;

    if (window < 0x10000u || out_value == NULL ||
        !arcane_native_pointer_is_readable_object(window, 0xEC))
    {
        return 0;
    }
    __try
    {
        member = *(uintptr_t*)(window + 0xE8);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    if (member < 0x10000u || !arcane_native_pointer_is_readable_object(member, sizeof(int16_t)))
    {
        return 0;
    }
    __try
    {
        *out_value = (int32_t)*(int16_t*)member;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return 1;
}

static int arcane_world_player_is_live(uintptr_t manager_root_address)
{
    uintptr_t manager;
    uintptr_t player;
    uint32_t generation;
    uint8_t state;

    generation = arcane_native_world_generation();
    if (manager_root_address < 0x10000u ||
        !arcane_native_pointer_is_readable_object(manager_root_address, sizeof(uintptr_t)))
    {
        return 0;
    }
    __try
    {
        manager = *(uintptr_t*)manager_root_address;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    if (manager < 0x10000u || !arcane_native_pointer_is_readable_object(manager, 0x24))
    {
        return 0;
    }
    __try
    {
        player = *(uintptr_t*)(manager + 0x20);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    if (player < 0x10000u || !arcane_native_pointer_is_readable_object(player, 0x1BD))
    {
        return 0;
    }
    __try
    {
        state = *(uint8_t*)(player + 0xA9);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return state == 8 && generation == arcane_native_world_generation();
}

static int arcane_missing_glyph_registers(
    uintptr_t glyph,
    uintptr_t font_global_address,
    uintptr_t* out_glyph,
    uintptr_t* out_font)
{
    uintptr_t font;

    if (glyph < 0x10000u || font_global_address < 0x10000u ||
        out_glyph == NULL || out_font == NULL ||
        !arcane_native_pointer_is_readable_object(glyph, 0x10) ||
        !arcane_native_pointer_is_readable_object(font_global_address, sizeof(uintptr_t)))
    {
        return 0;
    }
    __try
    {
        font = *(uintptr_t*)font_global_address;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    if (font < 0x10000u || !arcane_native_pointer_is_readable_object(font, 0x80))
    {
        return 0;
    }
    *out_glyph = glyph;
    *out_font = font;
    return 1;
}

__declspec(dllexport) int arcane_stock_null_guard_test_native_ui_member(
    uintptr_t window,
    int32_t* out_value)
{
    return arcane_native_ui_member_refresh_value(window, out_value);
}

__declspec(dllexport) int arcane_stock_null_guard_test_world_player(
    uintptr_t manager_root_address)
{
    return arcane_world_player_is_live(manager_root_address);
}

__declspec(dllexport) int arcane_stock_null_guard_test_glyph(
    uintptr_t glyph,
    uintptr_t font_global_address,
    uintptr_t* out_glyph,
    uintptr_t* out_font)
{
    return arcane_missing_glyph_registers(
        glyph,
        font_global_address,
        out_glyph,
        out_font);
}

static void arcane_native_set_widget_visible(uintptr_t set_visible_fn, uintptr_t widget, uint8_t visible)
{
    if (set_visible_fn == 0 || widget == 0)
    {
        return;
    }
    if (!arcane_native_pointer_is_executable(set_visible_fn) ||
        !arcane_native_pointer_is_writable_object(widget, 0x20))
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

static void arcane_native_set_widget_interactive(uintptr_t widget, uint8_t interactive)
{
    uintptr_t exe_base;
    uintptr_t set_interactive_fn;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || widget == 0)
    {
        return;
    }

    set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
    __asm
    {
        mov dl, interactive
        mov eax, widget
        call set_interactive_fn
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

    if (widget == 0 || left == NULL || top == NULL || right == NULL || bottom == NULL ||
        !arcane_native_pointer_is_writable_object(widget, 0x18))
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
    if (!arcane_native_pointer_is_writable_object(current, 0x0C))
    {
        return 0;
    }
    parent = *(uintptr_t*)(current + 0x08);
    depth = 0;
    while (parent != 0 && parent != current && depth < 16)
    {
        if (!arcane_native_pointer_is_writable_object(parent, 0x0C))
        {
            break;
        }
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
    if (widget == 0 || !arcane_native_pointer_is_writable_object(widget, 0x0C))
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

    if (widget == 0 || widget == class_ptr || arcane_native_pointer_is_executable(widget))
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(widget, 0x20))
    {
        return 0;
    }

    return widget;
}

static uintptr_t* arcane_title_list_items(uintptr_t list, uint32_t count)
{
    uintptr_t* items;

    if (list == 0 ||
        !arcane_native_pointer_is_writable_object(list, ARCANE_TITLE_LIST_LENGTH_OFFSET + sizeof(uint32_t)))
    {
        return NULL;
    }

    items = *(uintptr_t**)(list + ARCANE_TITLE_LIST_ITEMS_OFFSET);
    if (count == 0)
    {
        return items;
    }
    if (items == NULL ||
        count > ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY ||
        !arcane_native_pointer_is_writable_object((uintptr_t)items, count * sizeof(uintptr_t)))
    {
        return NULL;
    }

    return items;
}

static uintptr_t arcane_title_list_record_at(uintptr_t list, uint32_t index)
{
    uintptr_t exe_base;
    uintptr_t get_fn;
    uintptr_t record;
    uint32_t count;
    uintptr_t* items;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || list == 0)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(list, ARCANE_TITLE_LIST_LENGTH_OFFSET + sizeof(uint32_t)))
    {
        return 0;
    }

    count = *(uint32_t*)(list + ARCANE_TITLE_LIST_LENGTH_OFFSET);
    if (index >= count)
    {
        return 0;
    }

    items = arcane_title_list_items(list, count);
    if (items != NULL)
    {
        return items[index];
    }

    get_fn = exe_base + ARCANE_TITLE_LIST_GET_RVA;
    if (!arcane_native_pointer_is_executable(get_fn))
    {
        return 0;
    }

    record = 0;
    __asm
    {
        mov eax, list
        mov edx, index
        call get_fn
        mov record, eax
    }

    return record;
}

static uint8_t arcane_title_favorite_status_is_valid(uint32_t status)
{
    uint32_t masked_status = status & ~ARCANE_TITLE_FAVORITE_STATE_FLAG;
    return masked_status == 1u || masked_status == 3u || masked_status == 5u || masked_status == 7u;
}

static void arcane_title_favorite_state_clear(void)
{
    memset(g_title_favorite_state_ids, 0, sizeof(g_title_favorite_state_ids));
    memset(g_title_favorite_state_values, 0, sizeof(g_title_favorite_state_values));
    g_title_favorite_state_count = 0;
    g_title_favorite_state_character_id = g_title_favorite_character_id;
    g_title_favorite_order_owner = 0;
    g_title_favorite_order_signature = 0;
    g_title_favorite_order_count = 0;
    g_title_favorite_order_dirty = 1;
}

static void arcane_title_favorite_ensure_character_scope(void)
{
    if (g_title_favorite_state_character_id != g_title_favorite_character_id)
    {
        arcane_title_favorite_state_clear();
    }
}

__declspec(dllexport) void arcane_set_title_favorite_character_id(int32_t character_id)
{
    if (character_id < 0)
    {
        character_id = 0;
    }
    if (g_title_favorite_character_id == character_id)
    {
        return;
    }

    g_title_favorite_character_id = character_id;
    g_title_favorite_pending_click_title_id = -1;
    g_title_favorite_pending_click_favorite = 0;
    InterlockedExchange(&g_title_favorite_pending_click_ready, 0);
    arcane_title_favorite_state_clear();
    memset(g_title_favorite_button_checked_state, 0xFF, sizeof(g_title_favorite_button_checked_state));
}

__declspec(dllexport) int arcane_take_title_favorite_pending_click(int32_t* title_id, int32_t* favorite)
{
    if (title_id == NULL || favorite == NULL)
    {
        return 0;
    }
    if (InterlockedExchange(&g_title_favorite_pending_click_ready, 0) == 0)
    {
        return 0;
    }

    *title_id = g_title_favorite_pending_click_title_id;
    *favorite = g_title_favorite_pending_click_favorite;
    return *title_id >= 0 ? 1 : 0;
}

static void arcane_queue_title_favorite_pending_click(int32_t title_id, int favorite)
{
    if (title_id < 0)
    {
        return;
    }

    g_title_favorite_pending_click_title_id = title_id;
    g_title_favorite_pending_click_favorite = favorite != 0 ? 1 : 0;
    InterlockedExchange(&g_title_favorite_pending_click_ready, 1);
}

static uint8_t arcane_title_favorite_state_lookup(int32_t title_id, uint8_t* favorite)
{
    uint32_t index;

    if (title_id < 0 || favorite == NULL)
    {
        return 0;
    }
    arcane_title_favorite_ensure_character_scope();
    if (g_title_favorite_character_id <= 0)
    {
        return 0;
    }

    for (index = 0; index < g_title_favorite_state_count; ++index)
    {
        if (g_title_favorite_state_ids[index] == title_id)
        {
            *favorite = g_title_favorite_state_values[index];
            return 1;
        }
    }

    return 0;
}

static void arcane_title_favorite_state_set(int32_t title_id, uint8_t favorite)
{
    uint32_t index;
    uint8_t normalized_favorite;

    if (title_id < 0)
    {
        return;
    }
    arcane_title_favorite_ensure_character_scope();
    if (g_title_favorite_character_id <= 0)
    {
        return;
    }

    normalized_favorite = favorite != 0 ? 1 : 0;
    for (index = 0; index < g_title_favorite_state_count; ++index)
    {
        if (g_title_favorite_state_ids[index] == title_id)
        {
            if (g_title_favorite_state_values[index] != normalized_favorite)
            {
                g_title_favorite_state_values[index] = normalized_favorite;
                g_title_favorite_order_dirty = 1;
            }
            return;
        }
    }

    if (g_title_favorite_state_count < ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY)
    {
        g_title_favorite_state_ids[g_title_favorite_state_count] = title_id;
        g_title_favorite_state_values[g_title_favorite_state_count] = normalized_favorite;
        ++g_title_favorite_state_count;
        g_title_favorite_order_dirty = 1;
        return;
    }

    index = ((uint32_t)title_id) % ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY;
    g_title_favorite_state_ids[index] = title_id;
    g_title_favorite_state_values[index] = normalized_favorite;
    g_title_favorite_order_dirty = 1;
}

static uint8_t arcane_title_favorite_is_title_window(uintptr_t title_window)
{
    uintptr_t left_panel;
    uintptr_t list;
    uintptr_t scroll_list;
    uint32_t count;
    uint32_t index;
    uint32_t sample_count;

    if (title_window == 0)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    left_panel = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_LEFT_PANEL_OFFSET);
    list = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET);
    scroll_list = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET);
    if (left_panel == 0 || list == 0 || scroll_list == 0)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(left_panel, 0x16 + sizeof(int16_t)) ||
        !arcane_native_pointer_is_writable_object(list, ARCANE_TITLE_LIST_LENGTH_OFFSET + sizeof(uint32_t)) ||
        !arcane_native_pointer_is_writable_object(scroll_list, ARCANE_TITLE_SCROLL_OFFSET_OFFSET + sizeof(int32_t)))
    {
        return 0;
    }

    count = *(uint32_t*)(list + ARCANE_TITLE_LIST_LENGTH_OFFSET);
    if (count == 0 || count > ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY)
    {
        return 0;
    }

    sample_count = count < ARCANE_TITLE_FAVORITE_ROW_COUNT ? count : ARCANE_TITLE_FAVORITE_ROW_COUNT;
    for (index = 0; index < sample_count; ++index)
    {
        uintptr_t record = arcane_title_list_record_at(list, index);
        uint32_t status;
        int32_t display_index;

        if (record == 0 || !arcane_native_pointer_is_writable_object(record, ARCANE_TITLE_RECORD_SIZE))
        {
            continue;
        }

        status = *(uint32_t*)(record + ARCANE_TITLE_RECORD_STATUS_OFFSET);
        display_index = *(int32_t*)(record + ARCANE_TITLE_RECORD_DISPLAY_INDEX_OFFSET);
        if (display_index >= 0 && (uint32_t)display_index < count && arcane_title_favorite_status_is_valid(status))
        {
            return 1;
        }
    }

    return 0;
}

static uintptr_t arcane_title_favorite_visible_record_at(uintptr_t title_window, int32_t display_index)
{
    uintptr_t list;
    uint32_t count;

    if (title_window == 0 || display_index < 0)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    list = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET);
    if (list == 0)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(list, ARCANE_TITLE_LIST_LENGTH_OFFSET + sizeof(uint32_t)))
    {
        return 0;
    }

    count = *(uint32_t*)(list + ARCANE_TITLE_LIST_LENGTH_OFFSET);
    if ((uint32_t)display_index >= count)
    {
        return 0;
    }

    return arcane_title_list_record_at(list, (uint32_t)display_index);
}

static uintptr_t arcane_title_favorite_record_for_display_index(uintptr_t title_window, int32_t display_index)
{
    return arcane_title_favorite_visible_record_at(title_window, display_index);
}

static int arcane_title_favorite_apply_favorite_order(uintptr_t title_window)
{
    uintptr_t list;
    uintptr_t* item_slots;
    uintptr_t records[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
    uintptr_t ordered_records[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
    uint8_t present[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
    uint8_t displayable[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
    uint8_t favorites[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];
    uint32_t count;
    uint32_t index;
    uint32_t write_index;
    int desired_favorite;

    if (title_window == 0 ||
        !arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    list = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET);
    if (list == 0 ||
        !arcane_native_pointer_is_writable_object(list, ARCANE_TITLE_LIST_LENGTH_OFFSET + sizeof(uint32_t)))
    {
        return 0;
    }

    count = *(uint32_t*)(list + ARCANE_TITLE_LIST_LENGTH_OFFSET);
    if (count > ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY)
    {
        return 0;
    }

    item_slots = arcane_title_list_items(list, count);
    if (count != 0 && item_slots == NULL)
    {
        return 0;
    }

    if (g_title_favorite_order_dirty == 0 &&
        g_title_favorite_order_owner == title_window &&
        g_title_favorite_order_count == count &&
        g_title_favorite_order_signature == (uint32_t)(uintptr_t)item_slots)
    {
        return 1;
    }

    for (index = 0; index < count; ++index)
    {
        uintptr_t record;
        uint32_t status;
        int32_t title_id;
        uint8_t cached_favorite;
        uint8_t favorite;
        uint8_t is_displayable;

        records[index] = 0;
        ordered_records[index] = 0;
        present[index] = 0;
        displayable[index] = 0;
        favorites[index] = 0;

        record = item_slots[index];
        records[index] = record;
        if (record == 0 || !arcane_native_pointer_is_writable_object(record, ARCANE_TITLE_RECORD_SIZE))
        {
            continue;
        }

        status = *(uint32_t*)(record + ARCANE_TITLE_RECORD_STATUS_OFFSET);
        title_id = *(int32_t*)(record + ARCANE_TITLE_RECORD_CLIENT_ID_OFFSET);
        cached_favorite = 0;
        favorite = 0;
        if (arcane_title_favorite_state_lookup(title_id, &cached_favorite))
        {
            favorite = cached_favorite != 0 ? 1 : 0;
        }
        else if ((status & ARCANE_TITLE_FAVORITE_STATE_FLAG) != 0)
        {
            favorite = 1;
        }
        is_displayable = arcane_title_favorite_status_is_valid(status);

        present[index] = 1;
        displayable[index] = is_displayable;
        favorites[index] = is_displayable != 0 && favorite != 0 ? 1 : 0;
    }

    write_index = 0;
    desired_favorite = 1;
    for (index = 0; index < count; ++index)
    {
        if (present[index] != 0 && displayable[index] != 0 && favorites[index] == (uint8_t)desired_favorite)
        {
            ordered_records[write_index] = records[index];
            ++write_index;
        }
    }

    desired_favorite = 0;
    for (index = 0; index < count; ++index)
    {
        if (present[index] != 0 && displayable[index] != 0 && favorites[index] == (uint8_t)desired_favorite)
        {
            ordered_records[write_index] = records[index];
            ++write_index;
        }
    }

    for (index = 0; index < count; ++index)
    {
        if (present[index] == 0 || displayable[index] == 0)
        {
            ordered_records[write_index] = records[index];
            ++write_index;
        }
    }

    for (write_index = 0; write_index < count; ++write_index)
    {
        if (item_slots[write_index] != ordered_records[write_index])
        {
            item_slots[write_index] = ordered_records[write_index];
        }
    }

    g_title_favorite_order_owner = title_window;
    g_title_favorite_order_count = count;
    g_title_favorite_order_signature = (uint32_t)(uintptr_t)item_slots;
    g_title_favorite_order_dirty = 0;
    return 1;
}

static uint8_t arcane_title_favorite_button_has_expected_class(uintptr_t button)
{
    uintptr_t vtable;
    uintptr_t expected_vtable;
    uintptr_t exe_base;

    if (button == 0 || arcane_native_pointer_is_executable(button))
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(button, 0xE4))
    {
        return 0;
    }
    vtable = *(uintptr_t*)button;
    exe_base = arcane_main_module_base();
    if (exe_base == 0 ||
        !arcane_native_pointer_is_readable_object(exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA, sizeof(uintptr_t)))
    {
        return 0;
    }
    expected_vtable = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA);
    if (vtable != expected_vtable)
    {
        return 0;
    }

    return 1;
}

static uint8_t arcane_title_favorite_button_is_owned(uintptr_t button)
{
    if (!arcane_title_favorite_button_has_expected_class(button))
    {
        return 0;
    }
    if (*(uintptr_t*)(button + 0xB8) != (uintptr_t)arcane_title_favorite_button_click_handler ||
        *(uintptr_t*)(button + 0xBC) != g_title_favorite_owner)
    {
        return 0;
    }

    return 1;
}

static void arcane_title_favorite_set_button_checked(uintptr_t button, uint8_t checked)
{
    uintptr_t vtable;
    uint32_t checked_value;

    if (!arcane_title_favorite_button_is_owned(button))
    {
        return;
    }

    vtable = *(uintptr_t*)button;
    if (!arcane_native_pointer_is_readable_object(vtable, 0x54) ||
        !arcane_native_pointer_is_executable(*(uintptr_t*)(vtable + 0x50)))
    {
        return;
    }

    checked_value = checked != 0 ? 1u : 0u;
    __asm
    {
        mov eax, button
        mov ecx, dword ptr [eax]
        mov edx, checked_value
        call dword ptr [ecx + 0x50]
    }
}

static int32_t arcane_title_favorite_row_index_for_button(uintptr_t button)
{
    uint32_t row_index;

    if (button == 0)
    {
        return -1;
    }

    if (!arcane_title_favorite_button_is_owned(button))
    {
        return -1;
    }

    for (row_index = 0; row_index < ARCANE_TITLE_FAVORITE_ROW_COUNT; ++row_index)
    {
        if (g_title_favorite_buttons[row_index] == button)
        {
            return (int32_t)row_index;
        }
    }

    return -1;
}

static void arcane_title_favorite_set_button_checked_if_changed(
    uint32_t row_index,
    uintptr_t button,
    uint8_t checked)
{
    uint8_t desired_checked;

    if (row_index >= ARCANE_TITLE_FAVORITE_ROW_COUNT)
    {
        return;
    }

    desired_checked = checked != 0 ? 1u : 0u;
    if (g_title_favorite_button_checked_state[row_index] == desired_checked)
    {
        return;
    }

    arcane_title_favorite_set_button_checked(button, desired_checked);
    g_title_favorite_button_checked_state[row_index] = desired_checked;
}

static void arcane_title_favorite_clear_controls(void)
{
    arcane_native_lease_array_clear(
        g_title_favorite_button_leases.objects,
        g_title_favorite_button_leases.leases,
        ARCANE_TITLE_FAVORITE_ROW_COUNT);
    memset(g_title_favorite_button_active_skin, 0, sizeof(g_title_favorite_button_active_skin));
    memset(g_title_favorite_button_checked_state, 0xFF, sizeof(g_title_favorite_button_checked_state));
    g_title_favorite_header_icon = 0;
    g_title_favorite_name_separator = 0;
    g_title_favorite_owner = 0;
    g_title_favorite_order_owner = 0;
    g_title_favorite_order_signature = 0;
    g_title_favorite_order_count = 0;
    g_title_favorite_order_dirty = 1;
}

static void arcane_title_favorite_note_candidate(uintptr_t title_window)
{
    if (title_window == 0)
    {
        return;
    }

    if (g_title_favorite_owner != 0 && g_title_favorite_owner != title_window)
    {
        arcane_title_favorite_clear_controls();
    }

    g_title_favorite_pending_window = title_window;
    g_title_favorite_pending_attempts = 0;
}

static void arcane_title_favorite_apply_button_skin(uintptr_t button, uint8_t visible)
{
    uintptr_t exe_base;
    uintptr_t set_state_image_fn;
    uintptr_t active_descriptor;
    uintptr_t inactive_descriptor;
    uintptr_t state_zero_descriptor;
    uintptr_t state_one_descriptor;

    if (!arcane_title_favorite_button_has_expected_class(button))
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    inactive_descriptor = *(uintptr_t*)(exe_base + ARCANE_TITLE_FAVORITE_CHECK_DESC_PTR_RVA);
    active_descriptor = *(uintptr_t*)(exe_base + ARCANE_TITLE_FAVORITE_ACTIVE_CHECK_DESC_PTR_RVA);
    if (inactive_descriptor == 0)
    {
        return;
    }

    if (visible != 0 && active_descriptor != 0)
    {
        state_zero_descriptor = active_descriptor;
        state_one_descriptor = active_descriptor + 8;
    }
    else
    {
        state_zero_descriptor = inactive_descriptor + 8;
        state_one_descriptor = inactive_descriptor;
    }

    __asm
    {
        mov ecx, state_zero_descriptor
        xor edx, edx
        mov eax, button
        call set_state_image_fn
    }
    __asm
    {
        mov ecx, state_one_descriptor
        mov dx, 1
        mov eax, button
        call set_state_image_fn
    }
}

static void arcane_title_favorite_configure_button(uintptr_t button, uintptr_t title_window, uint32_t row_index)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t checked_descriptor;
    uintptr_t unchecked_descriptor;

    if (button == 0 || title_window == 0 || !arcane_title_favorite_button_has_expected_class(button))
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    checked_descriptor = *(uintptr_t*)(exe_base + ARCANE_TITLE_FAVORITE_CHECK_DESC_PTR_RVA);
    if (checked_descriptor == 0)
    {
        return;
    }
    unchecked_descriptor = checked_descriptor + 8;

    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_FRAME_SHEET;
    __asm
    {
        mov dx, 2
        mov eax, button
        call set_state_count_fn
    }
    arcane_title_favorite_apply_button_skin(button, 0);

    *(uint8_t*)(button + 0xE0) = 1;
    *(uintptr_t*)(button + 0xDC) = 0;
    *(uintptr_t*)(button + 0xD8) = 0;
    *(uintptr_t*)(button + 0xD4) = 0;
    *(uintptr_t*)(button + 0xD0) = 0;
    *(uintptr_t*)(button + 0xBC) = title_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_title_favorite_button_click_handler;
    *(uint32_t*)(button + 0x60) = row_index;
    *(uint8_t*)(button + 0xCA) = 0;
    arcane_native_set_widget_interactive(button, 0);
    arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, button, 0);
}

static void arcane_title_favorite_configure_separator(uintptr_t separator)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t descriptor;
    uintptr_t state_slot;

    if (separator == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    *(uint32_t*)(separator + 0x51) = ARCANE_COMMUNITY_QUEST_FRAME_SHEET;
    set_state_count_fn = exe_base + ARCANE_TITLE_SEPARATOR_SET_STATE_COUNT_RVA;
    if (arcane_native_pointer_is_executable(set_state_count_fn))
    {
        __asm
        {
            mov dx, 1
            mov eax, separator
            call set_state_count_fn
        }
    }

    descriptor = *(uintptr_t*)(exe_base + ARCANE_TITLE_SEPARATOR_DESC_PTR_RVA);
    if (descriptor != 0 && arcane_native_pointer_is_writable_object(separator, 0x5D))
    {
        state_slot = *(uintptr_t*)(separator + 0x59);
        if (state_slot != 0 && arcane_native_pointer_is_writable_object(state_slot, 8))
        {
            *(uint32_t*)state_slot = *(uint32_t*)descriptor;
            *(uint32_t*)(state_slot + 4) = *(uint32_t*)(descriptor + 4);
        }
    }

    arcane_native_set_widget_interactive(separator, 0);
}

static void arcane_title_favorite_configure_header_icon(uintptr_t icon)
{
    uintptr_t exe_base;
    uintptr_t set_primary_image_fn;
    uintptr_t descriptor;

    if (icon == 0)
    {
        return;
    }
    if (!arcane_native_pointer_is_writable_object(icon, 0xB8 + sizeof(uint16_t)))
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    set_primary_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_PRIMARY_IMAGE_RVA;
    descriptor = (uintptr_t)&g_title_favorite_header_star_descriptor[0];
    *(uint8_t*)(icon + 0xB4) = 0;
    *(uint16_t*)(icon + 0xB8) = 0;
    *(uint32_t*)(icon + 0x51) = ARCANE_TITLE_FAVORITE_HEADER_STAR_IMAGE_SHEET;
    if (arcane_native_pointer_is_executable(set_primary_image_fn))
    {
        __asm
        {
            mov edx, descriptor
            mov eax, icon
            call set_primary_image_fn
        }
    }

    arcane_native_set_widget_interactive(icon, 0);
}

static void arcane_title_favorite_reflow_widget(
    uintptr_t widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    if (widget == 0 || !arcane_native_pointer_is_writable_object(widget, 0x18))
    {
        return;
    }

    arcane_community_quest_set_bounds(widget, left, top, right, bottom);
}

static void arcane_title_favorite_reflow_stock_title_list(
    uintptr_t title_window,
    int16_t left_panel_x,
    int16_t left_panel_y)
{
    if (title_window == 0 ||
        !arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_TITLE_TEXT_LAYER_OFFSET + sizeof(uintptr_t)))
    {
        return;
    }

    arcane_title_favorite_reflow_widget(
        *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_SELECTED_ROW_FRAME_OFFSET),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_FRAME_LEFT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_FRAME_TOP),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_FRAME_RIGHT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_FRAME_BOTTOM));
    arcane_title_favorite_reflow_widget(
        *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_TITLE_BUTTON_OFFSET),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_FRAME_LEFT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_FRAME_TOP),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_BUTTON_RIGHT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_BUTTON_BOTTOM));
    arcane_title_favorite_reflow_widget(
        *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_LAYER_LEFT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_LAYER_TOP),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_LAYER_RIGHT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_LAYER_BOTTOM));
    arcane_title_favorite_reflow_widget(
        *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_TITLE_TEXT_LAYER_OFFSET),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_LAYER_LEFT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_LAYER_TOP),
        (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_TEXT_LAYER_RIGHT),
        (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_TEXT_LAYER_BOTTOM));
}

static int arcane_title_favorite_attach_controls(uintptr_t title_window)
{
    uintptr_t left_panel;
    uintptr_t button;
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t row_index;
    int16_t left_panel_x;
    int16_t left_panel_y;

    if (title_window == 0 || !arcane_title_favorite_is_title_window(title_window))
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_LEFT_PANEL_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    left_panel = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_LEFT_PANEL_OFFSET);
    if (left_panel == 0)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(left_panel, 0x16 + sizeof(int16_t)))
    {
        return 0;
    }

    if (g_title_favorite_owner != title_window)
    {
        arcane_native_lease_array_clear(
            g_title_favorite_button_leases.objects,
            g_title_favorite_button_leases.leases,
            ARCANE_TITLE_FAVORITE_ROW_COUNT);
        memset(g_title_favorite_button_active_skin, 0, sizeof(g_title_favorite_button_active_skin));
        memset(g_title_favorite_button_checked_state, 0xFF, sizeof(g_title_favorite_button_checked_state));
        g_title_favorite_header_icon = 0;
        g_title_favorite_name_separator = 0;
        g_title_favorite_owner = title_window;
        arcane_title_favorite_state_clear();
    }

    left_panel_x = *(int16_t*)(left_panel + 0x10);
    left_panel_y = *(int16_t*)(left_panel + 0x12);
    exe_base = arcane_main_module_base();
    set_visible_fn = exe_base != 0 ? exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA : 0;
    arcane_title_favorite_reflow_stock_title_list(title_window, left_panel_x, left_panel_y);

    if (g_title_favorite_name_separator == 0)
    {
        g_title_favorite_name_separator = arcane_community_quest_construct_widget(
            ARCANE_TITLE_SEPARATOR_CLASS_RVA,
            ARCANE_TITLE_SEPARATOR_CTOR_RVA,
            title_window);
        arcane_title_favorite_configure_separator(g_title_favorite_name_separator);
    }
    if (g_title_favorite_name_separator != 0)
    {
        arcane_community_quest_set_bounds(
            g_title_favorite_name_separator,
            (int16_t)ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT,
            (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_TOP),
            (int16_t)(ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT + ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_WIDTH),
            (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_TOP + ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_HEIGHT));
        if (set_visible_fn != 0)
        {
            arcane_native_set_widget_visible(set_visible_fn, g_title_favorite_name_separator, 1);
        }
    }

    if (g_title_favorite_header_icon == 0)
    {
        g_title_favorite_header_icon = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA,
            title_window);
        arcane_title_favorite_configure_header_icon(g_title_favorite_header_icon);
    }
    if (g_title_favorite_header_icon != 0)
    {
        arcane_community_quest_set_bounds(
            g_title_favorite_header_icon,
            (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_HEADER_ICON_LEFT),
            (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_HEADER_ICON_TOP),
            (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_HEADER_ICON_LEFT + ARCANE_TITLE_FAVORITE_HEADER_ICON_SIZE),
            (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_HEADER_ICON_TOP + ARCANE_TITLE_FAVORITE_HEADER_ICON_SIZE));
        if (set_visible_fn != 0)
        {
            arcane_native_set_widget_visible(set_visible_fn, g_title_favorite_header_icon, 1);
        }
    }

    for (row_index = 0; row_index < ARCANE_TITLE_FAVORITE_ROW_COUNT; ++row_index)
    {
        button = g_title_favorite_buttons[row_index];
        if (button == 0)
        {
            button = arcane_community_quest_construct_widget(
                ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA,
                ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA,
                title_window);
            g_title_favorite_buttons[row_index] = button;
            g_title_favorite_button_checked_state[row_index] = 0xFFu;
            arcane_title_favorite_configure_button(button, title_window, row_index);
        }
        if (button == 0)
        {
            continue;
        }

        arcane_community_quest_set_bounds(
            button,
            (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_BUTTON_LEFT),
            (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP + row_index * ARCANE_TITLE_FAVORITE_BUTTON_ROW_HEIGHT),
            (int16_t)(left_panel_x + ARCANE_TITLE_FAVORITE_BUTTON_LEFT + ARCANE_TITLE_FAVORITE_BUTTON_SIZE),
            (int16_t)(left_panel_y + ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP + row_index * ARCANE_TITLE_FAVORITE_BUTTON_ROW_HEIGHT + ARCANE_TITLE_FAVORITE_BUTTON_SIZE));
    }

    return 1;
}

static void arcane_title_favorite_sync_stock_button_display_index(
    uintptr_t title_window,
    uint32_t buttons_offset,
    uint32_t row_index,
    int32_t display_index)
{
    uintptr_t stock_button;
    uintptr_t slot_offset;

    if (title_window == 0 ||
        row_index >= ARCANE_TITLE_FAVORITE_ROW_COUNT ||
        (buttons_offset != ARCANE_TITLE_WINDOW_FIRST_STOCK_BUTTONS_OFFSET &&
         buttons_offset != ARCANE_TITLE_WINDOW_SECOND_STOCK_BUTTONS_OFFSET))
    {
        return;
    }

    slot_offset = buttons_offset + row_index * sizeof(uintptr_t);
    if (!arcane_native_pointer_is_writable_object(title_window, slot_offset + sizeof(uintptr_t)))
    {
        return;
    }

    stock_button = *(uintptr_t*)(title_window + slot_offset);
    if (stock_button == 0 || !arcane_native_pointer_is_writable_object(stock_button, 0x64))
    {
        return;
    }

    *(int32_t*)(stock_button + 0x60) = display_index;
}

static int arcane_title_favorite_refresh_title_window(uintptr_t title_window)
{
    uintptr_t refresh_fn;

    if (title_window == 0 ||
        !arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    refresh_fn = g_title_window_refresh_original;
    if (refresh_fn == 0 || !arcane_native_pointer_is_executable(refresh_fn))
    {
        return 0;
    }

    (void)arcane_title_favorite_apply_favorite_order(title_window);
    __asm
    {
        mov eax, title_window
        call refresh_fn
    }
    (void)arcane_sync_title_favorite_controls();
    return 1;
}

static int arcane_title_favorite_try_attach_pending(void)
{
    if (g_title_favorite_owner != 0)
    {
        return 1;
    }
    if (g_title_favorite_pending_window == 0)
    {
        return 0;
    }
    ++g_title_favorite_pending_attempts;
    if (arcane_title_favorite_attach_controls(g_title_favorite_pending_window) == 0)
    {
        return 0;
    }

    g_title_favorite_pending_window = 0;
    g_title_favorite_pending_attempts = 0;
    return 1;
}

__declspec(dllexport) int arcane_sync_title_favorite_controls(void)
{
    uintptr_t title_window;
    uintptr_t scroll_list;
    uintptr_t set_visible_fn;
    int32_t scroll_offset;
    uint32_t row_index;
    uintptr_t exe_base;

    if (InterlockedExchange(&g_title_favorite_sync_running, 1) != 0)
    {
        return 0;
    }

    if (g_title_favorite_owner == 0)
    {
        (void)arcane_title_favorite_try_attach_pending();
    }

    title_window = g_title_favorite_owner;
    if (title_window == 0)
    {
        InterlockedExchange(&g_title_favorite_sync_running, 0);
        return 0;
    }

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 ||
            !arcane_native_pointer_is_writable_object(title_window, ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET + sizeof(uintptr_t)))
        {
            arcane_title_favorite_clear_controls();
            InterlockedExchange(&g_title_favorite_sync_running, 0);
            return 0;
        }
        if (*(uint8_t*)(title_window + 0x18) == 0)
        {
            InterlockedExchange(&g_title_favorite_sync_running, 0);
            return 0;
        }

        scroll_list = *(uintptr_t*)(title_window + ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET);
        if (scroll_list == 0 ||
            !arcane_native_pointer_is_writable_object(scroll_list, ARCANE_TITLE_SCROLL_OFFSET_OFFSET + sizeof(int32_t)))
        {
            arcane_title_favorite_clear_controls();
            InterlockedExchange(&g_title_favorite_sync_running, 0);
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (!arcane_native_pointer_is_executable(set_visible_fn))
        {
            InterlockedExchange(&g_title_favorite_sync_running, 0);
            return 0;
        }
        scroll_offset = *(int32_t*)(scroll_list + ARCANE_TITLE_SCROLL_OFFSET_OFFSET);
        for (row_index = 0; row_index < ARCANE_TITLE_FAVORITE_ROW_COUNT; ++row_index)
        {
            uintptr_t button = g_title_favorite_buttons[row_index];
            int32_t display_index = scroll_offset + (int32_t)row_index;
            uintptr_t record;
            uint32_t status;
            uint32_t masked_status;
            int32_t title_id;
            uint8_t favorite;
            uint8_t visible;

            arcane_title_favorite_sync_stock_button_display_index(
                title_window,
                ARCANE_TITLE_WINDOW_FIRST_STOCK_BUTTONS_OFFSET,
                row_index,
                display_index);
            arcane_title_favorite_sync_stock_button_display_index(
                title_window,
                ARCANE_TITLE_WINDOW_SECOND_STOCK_BUTTONS_OFFSET,
                row_index,
                display_index);

            if (button == 0)
            {
                continue;
            }
            if (!arcane_title_favorite_button_is_owned(button))
            {
                g_title_favorite_buttons[row_index] = 0;
                g_title_favorite_button_active_skin[row_index] = 0;
                g_title_favorite_button_checked_state[row_index] = 0xFFu;
                continue;
            }

            *(int32_t*)(button + 0x60) = display_index;
            record = arcane_title_favorite_visible_record_at(title_window, display_index);
            status = record != 0 ? *(uint32_t*)(record + ARCANE_TITLE_RECORD_STATUS_OFFSET) : 0;
            masked_status = status & ~ARCANE_TITLE_FAVORITE_STATE_FLAG;
            title_id = record != 0 ? *(int32_t*)(record + ARCANE_TITLE_RECORD_CLIENT_ID_OFFSET) : -1;
            favorite = 0;
            if (arcane_title_favorite_state_lookup(title_id, &favorite))
            {
                /* Cached click state wins until the title window is rebuilt from a fresh packet. */
            }
            else if (record != 0 && (status & ARCANE_TITLE_FAVORITE_STATE_FLAG) != 0)
            {
                favorite = 1;
                arcane_title_favorite_state_set(title_id, 1);
            }
            else
            {
                favorite = 0;
            }
            visible = (masked_status & 1u) != 0 ? 1 : 0;

            if (g_title_favorite_button_active_skin[row_index] != visible)
            {
                arcane_title_favorite_apply_button_skin(button, visible);
                g_title_favorite_button_active_skin[row_index] = visible;
                g_title_favorite_button_checked_state[row_index] = 0xFFu;
            }
            arcane_title_favorite_set_button_checked_if_changed(row_index, button, favorite);
            arcane_native_set_widget_interactive(button, visible);
            arcane_native_set_widget_visible(set_visible_fn, button, visible);
        }

        InterlockedExchange(&g_title_favorite_sync_running, 0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_title_favorite_clear_controls();
        InterlockedExchange(&g_title_favorite_sync_running, 0);
        return 0;
    }
}

static int arcane_title_favorite_handle_click(uintptr_t title_window, uintptr_t button)
{
    int32_t display_index;
    uintptr_t record;
    int32_t title_id;
    uint32_t status;
    int favorite;
    int32_t row_index;

    if (title_window == 0 || button == 0)
    {
        return 0;
    }

    __try
    {
        if (!arcane_title_favorite_button_is_owned(button))
        {
            return 0;
        }
        row_index = arcane_title_favorite_row_index_for_button(button);
        if (row_index < 0)
        {
            return 0;
        }
        display_index = *(int32_t*)(button + 0x60);
        record = arcane_title_favorite_record_for_display_index(title_window, display_index);
        if (record == 0)
        {
            return 0;
        }

        title_id = *(int32_t*)(record + ARCANE_TITLE_RECORD_CLIENT_ID_OFFSET);
        status = *(uint32_t*)(record + ARCANE_TITLE_RECORD_STATUS_OFFSET);
        if (title_id < 0 || (status & 1u) == 0)
        {
            return 0;
        }

        {
            uint8_t cached_favorite = 0;
            if (!arcane_title_favorite_state_lookup(title_id, &cached_favorite))
            {
                cached_favorite = (status & ARCANE_TITLE_FAVORITE_STATE_FLAG) != 0 ? 1 : 0;
            }
            favorite = cached_favorite == 0 ? 1 : 0;
            arcane_title_favorite_state_set(title_id, favorite != 0 ? 1 : 0);
        }
        arcane_queue_title_favorite_pending_click(title_id, favorite);
        arcane_title_favorite_set_button_checked_if_changed((uint32_t)row_index, button, favorite != 0 ? 1 : 0);
        (void)arcane_title_favorite_refresh_title_window(title_window);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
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

    /* The assign routine (WStrFromPCharLen) copies the bytes into a fresh
       client-owned WideString and does not retain delphi_text, so this
       CRT-malloc'd buffer must be freed here. Without this, every label
       update (status-timer rows refresh ~1/s) leaked one block. */
    arcane_free_delphi_string(delphi_text);
}

static int arcane_widget_pointer_looks_valid(uintptr_t exe_base, uintptr_t widget)
{
    uintptr_t vtable;
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;

    if (exe_base == 0 || widget < 0x10000u)
    {
        return 0;
    }
    if (!arcane_native_pointer_is_writable_object(widget, 0x1A))
    {
        return 0;
    }

    __try
    {
        vtable = *(uintptr_t*)widget;
        if (vtable < exe_base || vtable > exe_base + 0x00600000u)
        {
            return 0;
        }

        left = *(int16_t*)(widget + 0x10);
        top = *(int16_t*)(widget + 0x12);
        right = *(int16_t*)(widget + 0x14);
        bottom = *(int16_t*)(widget + 0x16);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    if (right < left || bottom < top)
    {
        return 0;
    }

    return (right - left) <= 4096 && (bottom - top) <= 4096 ? 1 : 0;
}

static int arcane_widget_is_visible(uintptr_t widget)
{
    uint8_t visible;

    if (widget < 0x10000u || !arcane_native_pointer_is_writable_object(widget, 0x19))
    {
        return 0;
    }

    __try
    {
        visible = *(uint8_t*)(widget + 0x18);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    return visible != 0 ? 1 : 0;
}

static uintptr_t arcane_widget_parent_if_valid(uintptr_t exe_base, uintptr_t widget)
{
    uintptr_t parent_widget;

    if (!arcane_widget_pointer_looks_valid(exe_base, widget))
    {
        return 0;
    }

    __try
    {
        parent_widget = *(uintptr_t*)(widget + 0x08);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    return arcane_widget_pointer_looks_valid(exe_base, parent_widget) ? parent_widget : 0;
}

static int arcane_community_quest_root_widget_looks_valid(uintptr_t exe_base, uintptr_t root_widget)
{
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;

    if (!arcane_widget_pointer_looks_valid(exe_base, root_widget) ||
        !arcane_widget_is_visible(root_widget))
    {
        return 0;
    }

    left = *(int16_t*)(root_widget + 0x10);
    top = *(int16_t*)(root_widget + 0x12);
    right = *(int16_t*)(root_widget + 0x14);
    bottom = *(int16_t*)(root_widget + 0x16);
    if (right <= left || bottom <= top)
    {
        return 0;
    }

    return (right - left) >= 640 && (bottom - top) >= 480 ? 1 : 0;
}

static uintptr_t arcane_community_quest_visible_owner_for_widget(
    uintptr_t exe_base,
    uintptr_t widget)
{
    uintptr_t parent_widget;
    uintptr_t grand_parent_widget;

    if (!arcane_widget_pointer_looks_valid(exe_base, widget))
    {
        return 0;
    }

    parent_widget = arcane_widget_parent_if_valid(exe_base, widget);
    if (parent_widget != 0)
    {
        grand_parent_widget = arcane_widget_parent_if_valid(exe_base, parent_widget);
        if (grand_parent_widget != 0 && arcane_widget_is_visible(grand_parent_widget))
        {
            return grand_parent_widget;
        }

        if (arcane_widget_is_visible(parent_widget))
        {
            return parent_widget;
        }
    }

    if (arcane_widget_is_visible(widget))
    {
        return widget;
    }

    return 0;
}

static uintptr_t arcane_community_quest_live_root_widget(uintptr_t exe_base)
{
    uintptr_t root_widget;
    uintptr_t shortcut_widget;
    uintptr_t visible_owner;

    if (arcane_community_quest_root_widget_looks_valid(exe_base, g_community_quest_button_root))
    {
        return g_community_quest_button_root;
    }

    shortcut_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_WIDGET_GLOBAL_RVA);
    if (arcane_widget_pointer_looks_valid(exe_base, shortcut_widget))
    {
        root_widget =
            *(uintptr_t*)(shortcut_widget + ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_ROOT_WIDGET_OFFSET);
        if (arcane_community_quest_root_widget_looks_valid(exe_base, root_widget))
        {
            return root_widget;
        }
    }

    visible_owner = arcane_community_quest_visible_owner_for_widget(exe_base, shortcut_widget);
    if (visible_owner != 0)
    {
        return visible_owner;
    }

    root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_CONTROL_WIDGET_GLOBAL_RVA);
    visible_owner = arcane_community_quest_visible_owner_for_widget(exe_base, root_widget);
    if (visible_owner != 0)
    {
        return visible_owner;
    }

    root_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_WIDGET_GLOBAL_RVA);
    visible_owner = arcane_community_quest_visible_owner_for_widget(exe_base, root_widget);
    if (visible_owner != 0)
    {
        return visible_owner;
    }

    return 0;
}

static int arcane_gold_eater_cached_widget_is_owned(
    uintptr_t exe_base,
    uintptr_t widget,
    uintptr_t class_rva,
    uintptr_t parent_widget,
    size_t required_size)
{
    uintptr_t expected_class;

    if (widget == 0 || parent_widget == 0 ||
        !arcane_widget_pointer_looks_valid(exe_base, widget) ||
        !arcane_native_pointer_is_writable_object(widget, required_size))
    {
        return 0;
    }

    expected_class = *(uintptr_t*)(exe_base + class_rva);
    return expected_class != 0 &&
                   *(uintptr_t*)widget == expected_class &&
                   *(uintptr_t*)(widget + 0x08) == parent_widget
               ? 1
               : 0;
}

static int arcane_gold_eater_cached_button_is_owned(
    uintptr_t exe_base,
    uintptr_t button,
    uintptr_t class_rva,
    uintptr_t parent_widget,
    uintptr_t click_handler)
{
    return arcane_gold_eater_cached_widget_is_owned(
               exe_base,
               button,
               class_rva,
               parent_widget,
               0xC0u) &&
                   *(uintptr_t*)(button + 0xB8) == click_handler &&
                   *(uintptr_t*)(button + 0xBC) == g_gold_eater_window
               ? 1
               : 0;
}

static int arcane_gold_eater_cached_window_is_live(uintptr_t exe_base, uintptr_t root_widget)
{
    uintptr_t expected_class;
    uintptr_t expected_parent;

    if (exe_base == 0 || root_widget == 0 || g_gold_eater_window == 0 ||
        g_gold_eater_window_root != root_widget)
    {
        return 0;
    }
    if (!arcane_community_quest_root_widget_looks_valid(exe_base, root_widget) ||
        !arcane_native_pointer_is_writable_object(g_gold_eater_window, 0xC9u))
    {
        return 0;
    }

    expected_class = *(uintptr_t*)(exe_base + ARCANE_TEW_CUSTOM_FORM_CLASS_RVA);
    if (expected_class == 0 || *(uintptr_t*)g_gold_eater_window != expected_class)
    {
        return 0;
    }

    expected_parent = *(uintptr_t*)(root_widget + 0x08);
    if (expected_parent == 0)
    {
        expected_parent = root_widget;
    }
    if (*(uintptr_t*)(g_gold_eater_window + 0x08) != expected_parent)
    {
        return 0;
    }

    if (!arcane_gold_eater_cached_widget_is_owned(
            exe_base,
            g_gold_eater_window_title,
            ARCANE_TEW_LABELS_CLASS_RVA,
            g_gold_eater_window,
            0x20u) ||
        !arcane_gold_eater_cached_button_is_owned(
            exe_base,
            g_gold_eater_window_close_button,
            ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
            g_gold_eater_window,
            (uintptr_t)arcane_gold_eater_window_close_handler) ||
        !arcane_gold_eater_cached_widget_is_owned(
            exe_base,
            g_gold_eater_window_body,
            ARCANE_TEW_PANEL_CLASS_RVA,
            g_gold_eater_window,
            0x20u) ||
        !arcane_gold_eater_cached_widget_is_owned(
            exe_base,
            g_gold_eater_cost_label,
            ARCANE_TEW_LABELS_CLASS_RVA,
            g_gold_eater_window_body,
            0x20u) ||
        !arcane_gold_eater_cached_widget_is_owned(
            exe_base,
            g_gold_eater_status_label,
            ARCANE_TEW_LABELS_CLASS_RVA,
            g_gold_eater_window_body,
            0x20u) ||
        !arcane_gold_eater_cached_widget_is_owned(
            exe_base,
            g_gold_eater_reel_panel,
            ARCANE_TEW_PANEL_CLASS_RVA,
            g_gold_eater_window_body,
            0x20u) ||
        !arcane_gold_eater_cached_widget_is_owned(
            exe_base,
            g_gold_eater_selector_panel,
            ARCANE_TEW_PANEL_CLASS_RVA,
            g_gold_eater_window_body,
            0x20u) ||
        !arcane_gold_eater_cached_button_is_owned(
            exe_base,
            g_gold_eater_spin_button,
            ARCANE_TEW_TEXT_BUTTON_CLASS_RVA,
            g_gold_eater_window_body,
            (uintptr_t)arcane_gold_eater_spin_button_click_handler))
    {
        return 0;
    }

    return 1;
}

static int arcane_gold_eater_cached_window_is_current(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        arcane_gold_eater_clear_cached_window();
        return 0;
    }

    root_widget = arcane_community_quest_live_root_widget(exe_base);
    if (!arcane_gold_eater_cached_window_is_live(exe_base, root_widget))
    {
        arcane_gold_eater_clear_cached_window();
        return 0;
    }
    return 1;
}

static uintptr_t arcane_community_quest_live_shortcut_widget(uintptr_t exe_base)
{
    uintptr_t shortcut_widget;

    if (exe_base == 0)
    {
        return 0;
    }

    shortcut_widget = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_WIDGET_GLOBAL_RVA);
    if (!arcane_widget_pointer_looks_valid(exe_base, shortcut_widget))
    {
        return 0;
    }

    return shortcut_widget;
}

static int arcane_community_quest_anchor_button_looks_valid(
    uintptr_t exe_base,
    uintptr_t root_widget,
    uintptr_t button);

static uintptr_t arcane_community_quest_bottom_owner_battle_pass_button(
    uintptr_t exe_base,
    uintptr_t bottom_button_owner)
{
    uintptr_t battle_pass_button;

    if (!arcane_widget_pointer_looks_valid(exe_base, bottom_button_owner) ||
        !arcane_native_pointer_is_writable_object(
            bottom_button_owner,
            ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    __try
    {
        battle_pass_button =
            *(uintptr_t*)(bottom_button_owner + ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    return arcane_widget_pointer_looks_valid(exe_base, battle_pass_button) ? battle_pass_button : 0;
}

static uintptr_t arcane_community_quest_bottom_owner_qnaml_prompt_strip(
    uintptr_t exe_base,
    uintptr_t bottom_button_owner)
{
    uintptr_t prompt_strip;

    if (!arcane_widget_pointer_looks_valid(exe_base, bottom_button_owner) ||
        !arcane_native_pointer_is_writable_object(
            bottom_button_owner,
            ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_QNAML_PROMPT_STRIP_OFFSET + sizeof(uintptr_t)))
    {
        return 0;
    }

    __try
    {
        prompt_strip =
            *(uintptr_t*)(bottom_button_owner + ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_QNAML_PROMPT_STRIP_OFFSET);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    return arcane_widget_pointer_looks_valid(exe_base, prompt_strip) ? prompt_strip : 0;
}

static uintptr_t arcane_community_quest_live_bottom_button_owner(uintptr_t exe_base)
{
    uintptr_t bottom_button_owner;
    uintptr_t battle_pass_button;
    uintptr_t root_widget;

    if (exe_base == 0)
    {
        return 0;
    }

    bottom_button_owner = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BOTTOM_BUTTON_OWNER_GLOBAL_RVA);
    if (!arcane_widget_pointer_looks_valid(exe_base, bottom_button_owner))
    {
        return 0;
    }

    battle_pass_button = arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner);
    if (battle_pass_button == 0)
    {
        return 0;
    }

    root_widget = arcane_widget_parent_if_valid(exe_base, battle_pass_button);
    if (root_widget == 0)
    {
        return 0;
    }

    if (!arcane_community_quest_anchor_button_looks_valid(exe_base, root_widget, battle_pass_button))
    {
        return 0;
    }

    return bottom_button_owner;
}

static int arcane_community_quest_qnaml_prompt_visible(uintptr_t exe_base)
{
    uintptr_t bottom_button_owner;
    uintptr_t prompt_strip;
    uintptr_t prompt_button;
    uint32_t button_index;

    bottom_button_owner = arcane_community_quest_live_bottom_button_owner(exe_base);
    if (bottom_button_owner == 0)
    {
        return 0;
    }

    prompt_strip = arcane_community_quest_bottom_owner_qnaml_prompt_strip(exe_base, bottom_button_owner);
    if (prompt_strip == 0 ||
        !arcane_native_pointer_is_writable_object(
            prompt_strip,
            ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTONS_OFFSET +
                ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTON_COUNT * sizeof(uintptr_t)))
    {
        return 0;
    }

    for (button_index = 0; button_index < ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTON_COUNT; ++button_index)
    {
        prompt_button = *(uintptr_t*)(
            prompt_strip + ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTONS_OFFSET + button_index * sizeof(uintptr_t));
        if (arcane_widget_pointer_looks_valid(exe_base, prompt_button) &&
            *(uint8_t*)(prompt_button + 0x18) != 0)
        {
            return 1;
        }
    }

    return 0;
}

static void arcane_community_quest_position_qnaml_prompts_above_status_timer_button(
    uintptr_t exe_base,
    uintptr_t battle_pass_button)
{
    uintptr_t bottom_button_owner;
    uintptr_t prompt_strip;
    uintptr_t prompt_button;
    uintptr_t prompt_parent;
    uintptr_t battle_pass_parent;
    uintptr_t anchor_button;
    int32_t prompt_left;
    int32_t prompt_top;
    int32_t prompt_right;
    int32_t prompt_bottom;
    int16_t button_left;
    int16_t button_top;
    int16_t button_right;
    int16_t button_bottom;
    int16_t anchor_left;
    int16_t anchor_top;
    int16_t next_left;
    int16_t next_top;
    uint32_t button_index;

    if (!arcane_widget_pointer_looks_valid(exe_base, battle_pass_button))
    {
        return;
    }

    bottom_button_owner = arcane_community_quest_live_bottom_button_owner(exe_base);
    if (bottom_button_owner == 0)
    {
        return;
    }

    prompt_strip = arcane_community_quest_bottom_owner_qnaml_prompt_strip(exe_base, bottom_button_owner);
    if (prompt_strip == 0 ||
        !arcane_native_pointer_is_writable_object(
            prompt_strip,
            ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTONS_OFFSET +
                ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTON_COUNT * sizeof(uintptr_t)))
    {
        return;
    }

    prompt_parent = arcane_widget_parent_if_valid(exe_base, prompt_strip);
    battle_pass_parent = arcane_widget_parent_if_valid(exe_base, battle_pass_button);
    if (prompt_parent != battle_pass_parent)
    {
        return;
    }
    if (!arcane_community_quest_read_widget_local_rect(
            prompt_strip,
            &prompt_left,
            &prompt_top,
            &prompt_right,
            &prompt_bottom))
    {
        return;
    }

    anchor_button = g_status_timer_button;
    if (!arcane_widget_pointer_looks_valid(exe_base, anchor_button) ||
        !arcane_widget_is_visible(anchor_button) ||
        arcane_widget_parent_if_valid(exe_base, anchor_button) != battle_pass_parent)
    {
        anchor_button = battle_pass_button;
    }

    anchor_left = *(int16_t*)(anchor_button + 0x10);
    anchor_top = *(int16_t*)(anchor_button + 0x12);
    for (button_index = 0; button_index < ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTON_COUNT; ++button_index)
    {
        prompt_button = *(uintptr_t*)(
            prompt_strip + ARCANE_COMMUNITY_QUEST_QNAML_PROMPT_BUTTONS_OFFSET + button_index * sizeof(uintptr_t));
        if (!arcane_widget_pointer_looks_valid(exe_base, prompt_button) ||
            !arcane_widget_is_visible(prompt_button))
        {
            continue;
        }

        button_left = *(int16_t*)(prompt_button + 0x10);
        button_top = *(int16_t*)(prompt_button + 0x12);
        button_right = *(int16_t*)(prompt_button + 0x14);
        button_bottom = *(int16_t*)(prompt_button + 0x16);
        if (button_right <= button_left || button_bottom <= button_top)
        {
            return;
        }

        next_left = (int16_t)(anchor_left - button_left);
        next_top = (int16_t)(anchor_top - (button_bottom - button_top + 2) - button_top);
        if (prompt_left == next_left && prompt_top == next_top)
        {
            return;
        }

        arcane_community_quest_set_bounds(
            prompt_strip,
            next_left,
            next_top,
            (int16_t)(next_left + (prompt_right - prompt_left)),
            (int16_t)(next_top + (prompt_bottom - prompt_top)));
        return;
    }
}

/* Sum a widget's local bounds up its parent chain (+0x08) to get its absolute (root-relative)
   top-left. SEH-guarded; returns 0 on any bad pointer. */
static int arcane_widget_absolute_topleft(uintptr_t exe_base, uintptr_t widget, int* out_x, int* out_y)
{
    int x = 0;
    int y = 0;
    int depth = 0;
    uintptr_t w = widget;

    if (out_x == NULL || out_y == NULL)
    {
        return 0;
    }

    __try
    {
        while (w != 0 && depth < 16)
        {
            if (!arcane_widget_pointer_looks_valid(exe_base, w))
            {
                return 0;
            }
            x += *(int16_t*)(w + 0x10);
            y += *(int16_t*)(w + 0x12);
            w = *(uintptr_t*)(w + 0x08);
            depth++;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    *out_x = x;
    *out_y = y;
    return 1;
}

/* Move the stock quest-NPC guide icon (shown by the server 'qnpc' packet) so it stops hiding under
   the custom BP/Shop icons. It lives in the bottom-icon cluster *(0x78EA88) (manager +0xB4, icon
   +0x190) — a DIFFERENT parent than the community-quest button — so we anchor it one row above the
   community-quest icon using absolute screen coordinates rather than parent-relative copy. Only runs
   while the icon is visible; re-applied every frame so it stays put after the qnpc handler shows it. */
static void arcane_position_qnpc_icon_above_community_quest(uintptr_t exe_base)
{
    uintptr_t anchor;
    uintptr_t owner;
    uintptr_t cluster;
    uintptr_t manager;
    uintptr_t icon;
    uintptr_t icon_parent;
    int32_t icon_left;
    int32_t icon_top;
    int32_t icon_right;
    int32_t icon_bottom;
    int anchor_abs_x;
    int anchor_abs_y;
    int parent_abs_x;
    int parent_abs_y;
    int width;
    int height;
    int target_local_x;
    int target_local_y;

    if (exe_base == 0)
    {
        return;
    }

    anchor = g_community_quest_button;
    if (!arcane_widget_pointer_looks_valid(exe_base, anchor) || *(uint8_t*)(anchor + 0x18) == 0)
    {
        return;
    }

    icon = 0;
    __try
    {
        /* Resolve cluster = mem[mem[0x78ea88]]: the global at the RVA holds the ADDRESS of a
           pointer variable, which in turn holds the heap cluster object. The qnpc handler at
           0x726c34 does the same triple deref (MOV EAX,[0x78ea88]; MOV EAX,[EAX]; MOV EAX,[EAX+0xb4]).
           The earlier code skipped the middle deref, landed on the wrong object, and always no-oped. */
        owner = *(uintptr_t*)(exe_base + ARCANE_QNPC_ICON_OWNER_GLOBAL_RVA);
        if (owner != 0)
        {
            cluster = *(uintptr_t*)owner;
            if (cluster != 0)
            {
                manager = *(uintptr_t*)(cluster + ARCANE_QNPC_ICON_MANAGER_OFFSET);
                if (manager != 0)
                {
                    icon = *(uintptr_t*)(manager + ARCANE_QNPC_ICON_WIDGET_OFFSET);
                }
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        icon = 0;
    }

    /* Not visible (no pending quest NPC) -> nothing to move. */
    if (!arcane_widget_pointer_looks_valid(exe_base, icon) || *(uint8_t*)(icon + 0x18) == 0)
    {
        return;
    }

    if (!arcane_community_quest_read_widget_local_rect(icon, &icon_left, &icon_top, &icon_right, &icon_bottom))
    {
        return;
    }
    if (icon_right <= icon_left || icon_bottom <= icon_top)
    {
        return;
    }

    icon_parent = 0;
    __try
    {
        icon_parent = *(uintptr_t*)(icon + 0x08);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        icon_parent = 0;
    }
    if (!arcane_widget_pointer_looks_valid(exe_base, icon_parent))
    {
        return;
    }

    if (!arcane_widget_absolute_topleft(exe_base, anchor, &anchor_abs_x, &anchor_abs_y))
    {
        return;
    }
    if (!arcane_widget_absolute_topleft(exe_base, icon_parent, &parent_abs_x, &parent_abs_y))
    {
        return;
    }

    width = icon_right - icon_left;
    height = icon_bottom - icon_top;

    /* One row above the community-quest icon, left edges aligned, expressed in the icon's parent space. */
    target_local_x = anchor_abs_x - parent_abs_x;
    target_local_y = anchor_abs_y - parent_abs_y - height - 2;

    if ((int16_t)icon_left == (int16_t)target_local_x && (int16_t)icon_top == (int16_t)target_local_y)
    {
        return;
    }

    arcane_community_quest_set_bounds(
        icon,
        (int16_t)target_local_x,
        (int16_t)target_local_y,
        (int16_t)(target_local_x + width),
        (int16_t)(target_local_y + height));
}

static int arcane_community_quest_button_should_be_visible(
    uintptr_t exe_base,
    uintptr_t battle_pass_button)
{
    if (!arcane_widget_pointer_looks_valid(exe_base, battle_pass_button) ||
        !arcane_widget_is_visible(battle_pass_button))
    {
        return 0;
    }

    if (arcane_community_quest_qnaml_prompt_visible(exe_base) != 0)
    {
        arcane_community_quest_position_qnaml_prompts_above_status_timer_button(exe_base, battle_pass_button);
    }

    arcane_position_qnpc_icon_above_community_quest(exe_base);

    return 1;
}

static int arcane_community_quest_anchor_button_looks_valid(
    uintptr_t exe_base,
    uintptr_t root_widget,
    uintptr_t button)
{
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;

    if (!arcane_widget_pointer_looks_valid(exe_base, button))
    {
        return 0;
    }
    if (root_widget != 0 && arcane_widget_parent_if_valid(exe_base, button) != root_widget)
    {
        return 0;
    }

    left = *(int16_t*)(button + 0x10);
    top = *(int16_t*)(button + 0x12);
    right = *(int16_t*)(button + 0x14);
    bottom = *(int16_t*)(button + 0x16);
    if (right <= left || bottom <= top)
    {
        return 0;
    }
    if ((right - left) > 256 || (bottom - top) > 96)
    {
        return 0;
    }

    return arcane_widget_is_visible(button);
}

static uintptr_t arcane_community_quest_live_battle_pass_button(
    uintptr_t exe_base,
    uintptr_t root_widget)
{
    uintptr_t bottom_button_owner;
    uintptr_t battle_pass_button;
    uintptr_t shortcut_widget;

    bottom_button_owner = arcane_community_quest_live_bottom_button_owner(exe_base);
    if (bottom_button_owner != 0)
    {
        battle_pass_button = arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner);
        if (arcane_community_quest_anchor_button_looks_valid(
                exe_base,
                arcane_widget_parent_if_valid(exe_base, battle_pass_button),
                battle_pass_button))
        {
            return battle_pass_button;
        }
    }

    if (arcane_community_quest_anchor_button_looks_valid(
            exe_base,
            root_widget,
            g_community_quest_battle_pass_button))
    {
        return g_community_quest_battle_pass_button;
    }

    if (arcane_community_quest_anchor_button_looks_valid(
            exe_base,
            0,
            g_community_quest_battle_pass_button))
    {
        return g_community_quest_battle_pass_button;
    }

    if (arcane_widget_pointer_looks_valid(exe_base, root_widget))
    {
        battle_pass_button = *(uintptr_t*)(root_widget + ARCANE_COMMUNITY_QUEST_BATTLE_PASS_BUTTON_OFFSET);
        if (arcane_community_quest_anchor_button_looks_valid(exe_base, root_widget, battle_pass_button))
        {
            return battle_pass_button;
        }
    }

    shortcut_widget = arcane_community_quest_live_shortcut_widget(exe_base);
    if (arcane_community_quest_anchor_button_looks_valid(
            exe_base,
            shortcut_widget,
            g_community_quest_battle_pass_button))
    {
        return g_community_quest_battle_pass_button;
    }

    if (arcane_widget_pointer_looks_valid(exe_base, shortcut_widget))
    {
        battle_pass_button =
            *(uintptr_t*)(shortcut_widget + ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_BATTLE_PASS_BUTTON_OFFSET);
        if (arcane_community_quest_anchor_button_looks_valid(exe_base, shortcut_widget, battle_pass_button))
        {
            return battle_pass_button;
        }

        battle_pass_button =
            *(uintptr_t*)(shortcut_widget + ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_BATTLE_PASS_BUTTON_ALT_OFFSET);
        if (arcane_community_quest_anchor_button_looks_valid(exe_base, shortcut_widget, battle_pass_button))
        {
            return battle_pass_button;
        }
    }

    return 0;
}

static uintptr_t arcane_community_quest_button_parent_widget(
    uintptr_t exe_base,
    uintptr_t root_widget,
    uintptr_t anchor_button)
{
    uintptr_t parent_widget;
    uintptr_t visible_owner;

    visible_owner = arcane_community_quest_visible_owner_for_widget(exe_base, anchor_button);
    if (visible_owner != 0)
    {
        return visible_owner;
    }

    visible_owner = arcane_community_quest_visible_owner_for_widget(exe_base, root_widget);
    if (visible_owner != 0)
    {
        return visible_owner;
    }

    if (arcane_widget_pointer_looks_valid(exe_base, root_widget) &&
        arcane_widget_is_visible(root_widget))
    {
        return root_widget;
    }

    if (arcane_widget_pointer_looks_valid(exe_base, anchor_button))
    {
        parent_widget = arcane_widget_parent_if_valid(exe_base, anchor_button);
        if (parent_widget != 0)
        {
            return parent_widget;
        }
    }

    if (arcane_widget_pointer_looks_valid(exe_base, root_widget))
    {
        return root_widget;
    }

    return 0;
}

static uintptr_t arcane_community_quest_shortcut_button_parent_widget(
    uintptr_t exe_base,
    uintptr_t root_widget,
    uintptr_t anchor_button)
{
    uintptr_t parent_widget;

    if (arcane_widget_pointer_looks_valid(exe_base, anchor_button))
    {
        parent_widget = arcane_widget_parent_if_valid(exe_base, anchor_button);
        if (parent_widget != 0)
        {
            return parent_widget;
        }
    }

    return arcane_community_quest_button_parent_widget(exe_base, root_widget, anchor_button);
}

static void arcane_community_quest_expand_parent_for_child_rect(
    uintptr_t parent_widget,
    const uint32_t rect[2])
{
    int32_t parent_left;
    int32_t parent_top;
    int32_t parent_right;
    int32_t parent_bottom;
    int32_t child_right;
    int32_t child_bottom;
    int32_t parent_width;
    int32_t parent_height;

    if (parent_widget == 0 || rect == NULL)
    {
        return;
    }

    if (!arcane_community_quest_read_widget_local_rect(
            parent_widget,
            &parent_left,
            &parent_top,
            &parent_right,
            &parent_bottom))
    {
        return;
    }

    parent_width = parent_right - parent_left;
    parent_height = parent_bottom - parent_top;
    child_right = (int32_t)(int16_t)(rect[1] & 0xFFFFu);
    child_bottom = (int32_t)(int16_t)(rect[1] >> 16);
    if (child_right <= parent_width && child_bottom <= parent_height)
    {
        return;
    }

    if (child_right > parent_width)
    {
        parent_right = parent_left + child_right;
    }
    if (child_bottom > parent_height)
    {
        parent_bottom = parent_top + child_bottom;
    }
    arcane_community_quest_set_bounds(
        parent_widget,
        (int16_t)parent_left,
        (int16_t)parent_top,
        (int16_t)parent_right,
        (int16_t)parent_bottom);
}

static int arcane_community_quest_calculate_button_rect(
    uintptr_t parent_widget,
    uintptr_t anchor_button,
    uint32_t rect[2],
    int32_t button_size)
{
    int32_t anchor_left;
    int32_t anchor_top;
    int32_t anchor_right;
    int32_t anchor_bottom;
    int32_t parent_left;
    int32_t parent_top;
    int32_t parent_right;
    int32_t parent_bottom;
    int32_t parent_width;
    int32_t anchor_width;
    int32_t anchor_height;
    int32_t button_left;
    int32_t button_top;
    int32_t button_right;
    int32_t button_bottom;
    int32_t right_candidate;
    int32_t parent_mismatch;

    if (rect == NULL || anchor_button == 0 || button_size <= 0)
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(
            anchor_button,
            &anchor_left,
            &anchor_top,
            &anchor_right,
            &anchor_bottom))
    {
        return 0;
    }
    if (anchor_right <= anchor_left || anchor_bottom <= anchor_top)
    {
        return 0;
    }

    parent_width = 4096;
    if (parent_widget != 0)
    {
        if (!arcane_community_quest_read_widget_absolute_rect(
                parent_widget,
                &parent_left,
                &parent_top,
                &parent_right,
                &parent_bottom))
        {
            parent_left = 0;
            parent_top = 0;
            parent_right = 4096;
            parent_bottom = 4096;
        }
        if (parent_right > parent_left)
        {
            parent_width = parent_right - parent_left;
        }
        anchor_left -= parent_left;
        anchor_top -= parent_top;
        anchor_right -= parent_left;
        anchor_bottom -= parent_top;
    }

    right_candidate = anchor_right + 2;
    parent_mismatch = parent_widget != 0 && *(uintptr_t*)(anchor_button + 0x08) != parent_widget;
    anchor_width = anchor_right - anchor_left;
    anchor_height = anchor_bottom - anchor_top;

    if (parent_mismatch)
    {
        button_top = anchor_top;
        if (anchor_height > button_size)
        {
            button_top += (anchor_height - button_size) / 2;
        }

        if (right_candidate + button_size <= parent_width)
        {
            button_left = right_candidate;
        }
        else if (anchor_left >= (button_size + 2))
        {
            button_left = anchor_left - button_size - 2;
        }
        else
        {
            button_left = anchor_left + (anchor_width - button_size) / 2;
        }
    }
    else if (parent_widget != 0 && *(uintptr_t*)(anchor_button + 0x08) == parent_widget)
    {
        button_left = right_candidate;
        button_top = anchor_top;
        if (anchor_height > button_size)
        {
            button_top += (anchor_height - button_size) / 2;
        }
    }
    else if (right_candidate + button_size <= parent_width)
    {
        button_left = right_candidate;
        button_top = anchor_top;
        if (anchor_height > button_size)
        {
            button_top += (anchor_height - button_size) / 2;
        }
    }
    else if (anchor_left >= (button_size + 2))
    {
        button_left = anchor_left - button_size - 2;
        button_top = anchor_top;
        if (anchor_height > button_size)
        {
            button_top += (anchor_height - button_size) / 2;
        }
    }
    else
    {
        button_left = right_candidate;
        button_top = anchor_top;
        if (anchor_height > button_size)
        {
            button_top += (anchor_height - button_size) / 2;
        }
    }
    button_right = button_left + button_size;
    button_bottom = button_top + button_size;

    arcane_community_quest_pack_rect(
        (int16_t)button_left,
        (int16_t)button_top,
        (int16_t)button_right,
        (int16_t)button_bottom,
        rect);
    return 1;
}

static int arcane_status_timer_calculate_button_rect(
    uintptr_t parent_widget,
    uintptr_t anchor_button,
    uint32_t rect[2],
    int32_t button_size)
{
    int32_t anchor_left;
    int32_t anchor_top;
    int32_t anchor_right;
    int32_t anchor_bottom;
    int32_t parent_left;
    int32_t parent_top;
    int32_t parent_right;
    int32_t parent_bottom;
    int32_t parent_width;
    int32_t parent_height;
    int32_t anchor_height;
    int32_t button_left;
    int32_t button_top;
    int32_t button_right;
    int32_t button_bottom;

    if (rect == NULL || anchor_button == 0 || button_size <= 0)
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(
            anchor_button,
            &anchor_left,
            &anchor_top,
            &anchor_right,
            &anchor_bottom))
    {
        return 0;
    }
    if (anchor_right <= anchor_left || anchor_bottom <= anchor_top)
    {
        return 0;
    }

    parent_width = 4096;
    parent_height = 4096;
    if (parent_widget != 0)
    {
        if (arcane_community_quest_read_widget_absolute_rect(
                parent_widget,
                &parent_left,
                &parent_top,
                &parent_right,
                &parent_bottom))
        {
            if (parent_right > parent_left)
            {
                parent_width = parent_right - parent_left;
            }
            if (parent_bottom > parent_top)
            {
                parent_height = parent_bottom - parent_top;
            }
            anchor_left -= parent_left;
            anchor_top -= parent_top;
            anchor_right -= parent_left;
            anchor_bottom -= parent_top;
        }
    }

    anchor_height = anchor_bottom - anchor_top;
    button_left = anchor_left - button_size - 2;
    button_top = anchor_top + anchor_height + 2;
    if (button_left < 0)
    {
        button_left = anchor_right + 2;
    }
    if (button_left + button_size > parent_width && anchor_left >= (button_size + 2))
    {
        button_left = anchor_left - button_size - 2;
    }
    if (button_top + button_size > parent_height)
    {
        button_top = anchor_top;
        if (anchor_height > button_size)
        {
            button_top += (anchor_height - button_size) / 2;
        }
    }

    button_right = button_left + button_size;
    button_bottom = button_top + button_size;
    arcane_community_quest_pack_rect(
        (int16_t)button_left,
        (int16_t)button_top,
        (int16_t)button_right,
        (int16_t)button_bottom,
        rect);
    return 1;
}

static int arcane_install_community_quest_shortcut_draw_hook(uintptr_t exe_base)
{
    uintptr_t* draw_slot;
    uintptr_t current_draw;
    DWORD old_protect;

    if (exe_base == 0)
    {
        return 0;
    }

    draw_slot = (uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_SHORTCUT_WIDGET_DRAW_VTABLE_RVA);
    current_draw = *draw_slot;
    if (current_draw == (uintptr_t)arcane_community_quest_shortcut_draw_hook)
    {
        g_community_quest_shortcut_draw_hook_installed = 1;
        return 1;
    }
    if (g_community_quest_shortcut_draw_hook_installed != 0)
    {
        return 1;
    }
    if (current_draw < exe_base || current_draw > exe_base + 0x00600000u)
    {
        return 0;
    }

    if (!VirtualProtect(draw_slot, sizeof(uintptr_t), PAGE_EXECUTE_READWRITE, &old_protect))
    {
        return 0;
    }

    g_community_quest_shortcut_draw_original = current_draw;
    *draw_slot = (uintptr_t)arcane_community_quest_shortcut_draw_hook;
    FlushInstructionCache(GetCurrentProcess(), draw_slot, sizeof(uintptr_t));
    VirtualProtect(draw_slot, sizeof(uintptr_t), old_protect, &old_protect);
    g_community_quest_shortcut_draw_hook_installed = 1;
    return 1;
}

static void arcane_draw_shortcut_button_if_visible(
    uintptr_t exe_base,
    uintptr_t widget,
    uintptr_t button,
    uintptr_t button_root)
{
    uintptr_t vtable;
    uintptr_t draw_fn;

    if (button == 0 || widget != button_root)
    {
        return;
    }
    if (!arcane_widget_pointer_looks_valid(exe_base, button) || *(uint8_t*)(button + 0x18) == 0)
    {
        return;
    }
    if (*(uintptr_t*)(button + 0x08) != widget)
    {
        return;
    }

    vtable = *(uintptr_t*)button;
    if (vtable < exe_base || vtable > exe_base + 0x00600000u)
    {
        return;
    }

    draw_fn = *(uintptr_t*)vtable;
    if (draw_fn == 0 || draw_fn == (uintptr_t)arcane_community_quest_shortcut_draw_hook)
    {
        return;
    }
    if (draw_fn < exe_base || draw_fn > exe_base + 0x00600000u)
    {
        return;
    }

    __asm
    {
        mov eax, button
        call draw_fn
    }
}

static void __stdcall arcane_dispatch_community_quest_shortcut_draw(uintptr_t widget)
{
    uintptr_t exe_base;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || widget == 0)
        {
            return;
        }

        arcane_draw_shortcut_button_if_visible(
            exe_base,
            widget,
            g_community_quest_button,
            g_community_quest_button_root);
        arcane_draw_shortcut_button_if_visible(
            exe_base,
            widget,
            g_status_timer_button,
            g_status_timer_button_root);
        arcane_specialist_build_set_sync_overlay_from_draw();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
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

static uintptr_t arcane_community_quest_create_progress_gauge(
    uintptr_t parent,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    uintptr_t exe_base;
    uintptr_t gauge;
    uintptr_t track_descriptor_slot;
    uintptr_t fill_descriptor_slot;
    uintptr_t track_descriptor;
    uintptr_t fill_descriptor;
    uintptr_t set_track_fn;
    uintptr_t set_fill_fn;
    uintptr_t set_max_fn;

    gauge = arcane_community_quest_construct_widget(
        ARCANE_TEW_GAUGE_CLASS_RVA,
        ARCANE_TEW_GAUGE_CTOR_RVA,
        parent);
    if (gauge == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }
    track_descriptor_slot = exe_base + ARCANE_TEW_GAUGE_TRACK_DESC_PTR_RVA;
    fill_descriptor_slot = exe_base + ARCANE_TEW_GAUGE_FILL_DESC_PTR_RVA;
    set_track_fn = exe_base + ARCANE_TEW_GAUGE_SET_TRACK_RVA;
    set_fill_fn = exe_base + ARCANE_TEW_GAUGE_SET_FILL_RVA;
    set_max_fn = exe_base + ARCANE_TEW_GAUGE_SET_MAX_RVA;
    if (!arcane_native_pointer_is_readable_object(track_descriptor_slot, sizeof(uintptr_t)) ||
        !arcane_native_pointer_is_readable_object(fill_descriptor_slot, sizeof(uintptr_t)) ||
        !arcane_native_pointer_is_executable(set_track_fn) ||
        !arcane_native_pointer_is_executable(set_fill_fn) ||
        !arcane_native_pointer_is_executable(set_max_fn))
    {
        return 0;
    }
    track_descriptor = *(uintptr_t*)track_descriptor_slot;
    fill_descriptor = *(uintptr_t*)fill_descriptor_slot;
    if (track_descriptor == 0 || fill_descriptor == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(gauge, left, top, right, bottom);
    *(uint32_t*)(gauge + 0x51) = ARCANE_TEW_GAUGE_SHEET;
    __asm
    {
        mov eax, gauge
        mov edx, track_descriptor
        call set_track_fn
        mov eax, gauge
        mov edx, fill_descriptor
        call set_fill_fn
        mov eax, gauge
        mov edx, 100
        call set_max_fn
    }
    return gauge;
}

static void arcane_community_quest_set_progress_percent(uintptr_t gauge, uint32_t percent)
{
    uintptr_t exe_base;
    uintptr_t set_value_fn;

    if (gauge == 0)
    {
        return;
    }
    if (percent > 100)
    {
        percent = 100;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }
    set_value_fn = exe_base + ARCANE_TEW_GAUGE_SET_VALUE_RVA;
    if (!arcane_native_pointer_is_executable(set_value_fn))
    {
        return;
    }
    __asm
    {
        mov eax, gauge
        mov edx, percent
        call set_value_fn
    }
}

static void arcane_gold_eater_read_parent_area(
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

    *width = ARCANE_GOLD_EATER_WINDOW_WIDTH;
    *height = ARCANE_GOLD_EATER_WINDOW_HEIGHT;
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

    arcane_gold_eater_read_parent_area(parent_widget, &modal_width, &modal_height);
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

static void arcane_status_timer_center_window(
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

    arcane_gold_eater_read_parent_area(parent_widget, &modal_width, &modal_height);
    centered_left = ((int32_t)modal_width - ARCANE_STATUS_TIMER_WINDOW_WIDTH) / 2;
    centered_top = ((int32_t)modal_height - ARCANE_STATUS_TIMER_WINDOW_HEIGHT) / 2;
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
    *right = (int16_t)(centered_left + ARCANE_STATUS_TIMER_WINDOW_WIDTH);
    *bottom = (int16_t)(centered_top + ARCANE_STATUS_TIMER_WINDOW_HEIGHT);
}

static void arcane_gold_eater_style_native_caption_bar(uintptr_t caption_bar)
{
    if (caption_bar == 0)
    {
        return;
    }

    arcane_community_quest_set_bounds(
        caption_bar,
        0,
        0,
        ARCANE_GOLD_EATER_WINDOW_WIDTH,
        ARCANE_GOLD_EATER_WINDOW_DRAG_HEIGHT);
    *(uint8_t*)(caption_bar + 0x83) = 0;
    *(uint32_t*)(caption_bar + 0x86) = ARCANE_GOLD_EATER_CAPTION_ACTIVE_COLOR;
    *(uint32_t*)(caption_bar + 0x8A) = ARCANE_GOLD_EATER_CAPTION_DARK_COLOR;
    *(uint32_t*)(caption_bar + 0x8E) = ARCANE_GOLD_EATER_CAPTION_LIGHT_COLOR;
    *(uint32_t*)(caption_bar + 0x92) = ARCANE_GOLD_EATER_CAPTION_ACTIVE_COLOR;
    *(uint32_t*)(caption_bar + 0x96) = ARCANE_GOLD_EATER_CAPTION_EDGE_COLOR;
    *(uint32_t*)(caption_bar + 0x9A) = ARCANE_GOLD_EATER_CAPTION_DARK_COLOR;
    *(uint32_t*)(caption_bar + 0xA0) = ARCANE_GOLD_EATER_CAPTION_TEXT_COLOR;
    *(uint32_t*)(caption_bar + 0xA4) = ARCANE_GOLD_EATER_CAPTION_TEXT_SHADOW_COLOR;
    *(uint8_t*)(caption_bar + 0xB8) = 0;
    arcane_native_set_widget_interactive(caption_bar, 1);
}

static void arcane_gold_eater_configure_native_form_header(uintptr_t form)
{
    uintptr_t exe_base;
    uintptr_t enable_move_fn;
    uintptr_t caption_bar;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || form == 0)
    {
        return;
    }

    enable_move_fn = exe_base + ARCANE_TEW_FORM_ENABLE_MOVE_RVA;
    __asm
    {
        mov edx, 1
        mov eax, form
        call enable_move_fn
    }

    *(uint8_t*)(form + 0xB6) = 7;
    *(uint8_t*)(form + 0xC8) = 0;
    caption_bar = *(uintptr_t*)(form + 0xB0);
    arcane_gold_eater_style_native_caption_bar(caption_bar);
}

static void arcane_status_timer_style_native_caption_bar(uintptr_t caption_bar)
{
    if (caption_bar == 0)
    {
        return;
    }

    arcane_community_quest_set_bounds(
        caption_bar,
        0,
        0,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH,
        ARCANE_STATUS_TIMER_WINDOW_DRAG_HEIGHT);
    *(uint8_t*)(caption_bar + 0x83) = 0;
    *(uint32_t*)(caption_bar + 0x86) = ARCANE_GOLD_EATER_CAPTION_ACTIVE_COLOR;
    *(uint32_t*)(caption_bar + 0x8A) = ARCANE_GOLD_EATER_CAPTION_DARK_COLOR;
    *(uint32_t*)(caption_bar + 0x8E) = ARCANE_GOLD_EATER_CAPTION_LIGHT_COLOR;
    *(uint32_t*)(caption_bar + 0x92) = ARCANE_GOLD_EATER_CAPTION_ACTIVE_COLOR;
    *(uint32_t*)(caption_bar + 0x96) = ARCANE_GOLD_EATER_CAPTION_EDGE_COLOR;
    *(uint32_t*)(caption_bar + 0x9A) = ARCANE_GOLD_EATER_CAPTION_DARK_COLOR;
    *(uint32_t*)(caption_bar + 0xA0) = ARCANE_GOLD_EATER_CAPTION_TEXT_COLOR;
    *(uint32_t*)(caption_bar + 0xA4) = ARCANE_GOLD_EATER_CAPTION_TEXT_SHADOW_COLOR;
    *(uint8_t*)(caption_bar + 0xB8) = 0;
    arcane_native_set_widget_interactive(caption_bar, 1);
}

static void arcane_status_timer_configure_native_form_header(uintptr_t form)
{
    uintptr_t exe_base;
    uintptr_t enable_move_fn;
    uintptr_t caption_bar;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || form == 0)
    {
        return;
    }

    enable_move_fn = exe_base + ARCANE_TEW_FORM_ENABLE_MOVE_RVA;
    __asm
    {
        mov edx, 1
        mov eax, form
        call enable_move_fn
    }

    *(uint8_t*)(form + 0xB6) = 0;
    *(uint8_t*)(form + 0xC8) = 0;
    caption_bar = *(uintptr_t*)(form + 0xB0);
    arcane_status_timer_style_native_caption_bar(caption_bar);
}

static void arcane_gold_eater_show_native_modal_cover(uintptr_t form)
{
    uintptr_t exe_base;
    uintptr_t show_modal_cover_fn;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || form == 0)
    {
        return;
    }

    show_modal_cover_fn = exe_base + ARCANE_TEW_FORM_SHOW_MODAL_COVER_RVA;
    __asm
    {
        mov eax, form
        call show_modal_cover_fn
    }
}

static void arcane_gold_eater_set_native_form_visible(uintptr_t form, uint8_t visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || form == 0)
    {
        return;
    }

    set_visible_fn = exe_base + ARCANE_TEW_FORM_SET_VISIBLE_RVA;
    __asm
    {
        mov dl, visible
        mov eax, form
        call set_visible_fn
    }
}

static uintptr_t arcane_gold_eater_create_native_form(
    uintptr_t parent_widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    uintptr_t form;

    form = arcane_community_quest_construct_widget(
        ARCANE_TEW_CUSTOM_FORM_CLASS_RVA,
        ARCANE_TEW_CUSTOM_FORM_CTOR_RVA,
        parent_widget);
    if (form == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(form, left, top, right, bottom);
    arcane_community_quest_apply_panel_skin(
        form,
        ARCANE_COMMUNITY_QUEST_FRAME_SHEET,
        ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA);
    arcane_gold_eater_configure_native_form_header(form);
    return form;
}

static uintptr_t arcane_status_timer_create_native_form(
    uintptr_t parent_widget,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    uintptr_t form;

    form = arcane_community_quest_construct_widget(
        ARCANE_TEW_CUSTOM_FORM_CLASS_RVA,
        ARCANE_TEW_CUSTOM_FORM_CTOR_RVA,
        parent_widget);
    if (form == 0)
    {
        return 0;
    }

    arcane_community_quest_set_bounds(form, left, top, right, bottom);
    arcane_community_quest_apply_panel_skin(
        form,
        ARCANE_COMMUNITY_QUEST_FRAME_SHEET,
        ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA);
    arcane_status_timer_configure_native_form_header(form);
    return form;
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

static void arcane_native_style_window_caption_title(uintptr_t label)
{
    uint8_t* style;

    if (label == 0)
    {
        return;
    }

    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE;
    style[1] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT;
    style[10] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT;
}

static void arcane_specialist_build_set_reset_selector(ArcaneSpecialistBuildSetSelector* selector)
{
    if (selector == NULL)
    {
        return;
    }

    memset(selector, 0, sizeof(*selector));
    selector->active = 1;
    selector->second_unlocked = 1;
}

static uintptr_t arcane_specialist_build_set_allocate_click_context_token(void)
{
    uintptr_t token;

    token = g_specialist_build_set_next_click_context_token;
    if (token == 0)
    {
        token = 1;
    }

    g_specialist_build_set_next_click_context_token = token + 1;
    if (g_specialist_build_set_next_click_context_token == 0)
    {
        g_specialist_build_set_next_click_context_token = 1;
    }

    return token;
}

static void arcane_specialist_build_set_drop_selector(ArcaneSpecialistBuildSetSelector* selector)
{
    arcane_specialist_build_set_hide_selector_buttons(selector);
    arcane_specialist_build_set_reset_selector(selector);
}

static void arcane_specialist_build_set_hide_selector_buttons(ArcaneSpecialistBuildSetSelector* selector)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t index;

    if (selector == NULL)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    for (index = 0; index < 2; ++index)
    {
        if (ARCANE_LEASE_OBJECT(selector->buttons[index]) == 0)
        {
            continue;
        }

        if (!arcane_specialist_build_set_button_is_live(selector, ARCANE_LEASE_OBJECT(selector->buttons[index])))
        {
            ARCANE_LEASE_OBJECT(selector->buttons[index]) = 0;
            continue;
        }

        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(selector->buttons[index]), 0);
        arcane_native_set_widget_interactive(ARCANE_LEASE_OBJECT(selector->buttons[index]), 0);
    }
}

static uint8_t arcane_specialist_build_set_window_is_valid(uintptr_t window)
{
    if (window == 0 || !arcane_native_pointer_is_writable_object(window, 0x19))
    {
        return 0;
    }

    return 1;
}

static uint8_t arcane_sl_info_window_matches_vtable(uintptr_t window, uintptr_t expected_vtable)
{
    uintptr_t exe_base;
    uintptr_t vtable;

    if (!arcane_specialist_build_set_window_is_valid(window))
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
        vtable = *(uintptr_t*)window;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }

    if (vtable < exe_base || vtable > exe_base + 0x00600000u)
    {
        return 0;
    }
    if (expected_vtable != 0 && vtable != expected_vtable)
    {
        return 0;
    }
    if (g_sl_info_window_vtable != 0 && vtable != g_sl_info_window_vtable)
    {
        return 0;
    }

    return 1;
}

/*
 * Writability alone cannot tell a live slinfo window from a freed block that the heap re-used
 * (screen teardown on map change / act4 relog frees the whole widget tree while the selector
 * cache keeps the raw pointers). Require the object to still carry the slinfo class vtable that
 * was captured when the draw hook was installed; a recycled allocation practically never does.
 */
static uint8_t arcane_specialist_build_set_window_is_live(uintptr_t window)
{
    if (!arcane_specialist_build_set_window_is_valid(window))
    {
        return 0;
    }

    return arcane_sl_info_window_matches_vtable(window, g_sl_info_window_vtable);
}

/*
 * Same idea for the selector buttons: only touch them while their click-handler field still
 * points at our handlers. A freed/re-used allocation fails this identity check, which keeps the
 * per-frame styling writes from stamping foreign heap blocks (observed as 0x88xxxxxx garbage in
 * Delphi allocator headers followed by FreeMem access violations during asset loads).
 */
static uint8_t arcane_specialist_build_set_button_is_live(
    ArcaneSpecialistBuildSetSelector* selector,
    uintptr_t button)
{
    uintptr_t handler;

    if (selector == NULL || ARCANE_LEASE_OBJECT(selector->parent) == 0 || selector->click_context_token == 0 ||
        button == 0 || !arcane_native_pointer_is_writable_object(button, 0x104))
    {
        return 0;
    }

    if (*(uintptr_t*)(button + 0x08) != ARCANE_LEASE_OBJECT(selector->parent) ||
        *(uintptr_t*)(button + 0xBC) != selector->click_context_token)
    {
        return 0;
    }

    handler = *(uintptr_t*)(button + 0xB8);
    return handler == (uintptr_t)arcane_specialist_build_set_button_one_click_handler ||
        handler == (uintptr_t)arcane_specialist_build_set_button_two_click_handler
        ? 1
        : 0;
}

static uint8_t arcane_specialist_build_set_window_is_visible(ArcaneSpecialistBuildSetSelector* selector)
{
    if (selector == NULL || !arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window)))
    {
        return 0;
    }

    return *(uint8_t*)(ARCANE_LEASE_OBJECT(selector->window) + 0x18) != 0 ? 1 : 0;
}

static void arcane_specialist_build_set_mark_window_drawn(ArcaneSpecialistBuildSetSelector* selector)
{
    if (selector == NULL)
    {
        return;
    }

    selector->last_draw_tick_ms = (uint32_t)GetTickCount();
}

static uint8_t arcane_specialist_build_set_window_is_recently_drawn(ArcaneSpecialistBuildSetSelector* selector)
{
    uint32_t now_ms;

    if (selector == NULL || selector->last_draw_tick_ms == 0)
    {
        return 0;
    }

    now_ms = (uint32_t)GetTickCount();
    return (uint32_t)(now_ms - selector->last_draw_tick_ms) <= ARCANE_SLINFO_BUILD_SELECTOR_STALE_DRAW_MS ? 1 : 0;
}

static void arcane_specialist_build_set_move_widget_after(uintptr_t parent, uintptr_t widget, uintptr_t anchor)
{
    uintptr_t exe_base;
    uintptr_t child_list;
    uintptr_t index_of_fn;
    uintptr_t move_fn;
    int32_t widget_index;
    int32_t anchor_index;
    int32_t target_index;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || parent == 0 || widget == 0 || anchor == 0 ||
        !arcane_native_pointer_is_writable_object(parent, 0x20) ||
        !arcane_native_pointer_is_writable_object(widget, 0x104) ||
        !arcane_native_pointer_is_writable_object(anchor, 0x20) ||
        !arcane_widget_pointer_looks_valid(exe_base, parent) ||
        !arcane_widget_pointer_looks_valid(exe_base, widget) ||
        !arcane_widget_pointer_looks_valid(exe_base, anchor) ||
        *(uintptr_t*)(widget + 0x08) != parent ||
        *(uintptr_t*)(anchor + 0x08) != parent)
    {
        return;
    }

    child_list = *(uintptr_t*)(parent + ARCANE_WIDGET_CHILD_LIST_OFFSET);
    if (child_list == 0 || !arcane_native_pointer_is_writable_object(child_list, 0x0C))
    {
        return;
    }

    index_of_fn = exe_base + ARCANE_WIDGET_CHILD_LIST_INDEX_OF_RVA;
    move_fn = exe_base + ARCANE_WIDGET_CHILD_LIST_MOVE_RVA;
    __asm
    {
        mov edx, widget
        mov eax, child_list
        call index_of_fn
        mov widget_index, eax
    }
    __asm
    {
        mov edx, anchor
        mov eax, child_list
        call index_of_fn
        mov anchor_index, eax
    }

    if (widget_index < 0 || anchor_index < 0)
    {
        return;
    }

    if (widget_index < anchor_index)
    {
        --anchor_index;
    }
    target_index = anchor_index + 1;
    if (widget_index == target_index)
    {
        return;
    }

    __asm
    {
        mov ecx, target_index
        mov edx, widget_index
        mov eax, child_list
        call move_fn
    }
}

static void arcane_specialist_build_set_sync_button_z_order(ArcaneSpecialistBuildSetSelector* selector)
{
    if (selector == NULL || ARCANE_LEASE_OBJECT(selector->parent) == 0 || ARCANE_LEASE_OBJECT(selector->window) == 0)
    {
        return;
    }

    if (ARCANE_LEASE_OBJECT(selector->buttons[0]) != 0)
    {
        arcane_specialist_build_set_move_widget_after(ARCANE_LEASE_OBJECT(selector->parent), ARCANE_LEASE_OBJECT(selector->buttons[0]), ARCANE_LEASE_OBJECT(selector->window));
    }
    if (ARCANE_LEASE_OBJECT(selector->buttons[1]) != 0)
    {
        arcane_specialist_build_set_move_widget_after(ARCANE_LEASE_OBJECT(selector->parent), ARCANE_LEASE_OBJECT(selector->buttons[1]), ARCANE_LEASE_OBJECT(selector->buttons[0]));
    }
}

static uintptr_t arcane_specialist_build_set_root_parent_for_window(uintptr_t window)
{
    uintptr_t parent;

    if (!arcane_specialist_build_set_window_is_valid(window) ||
        !arcane_native_pointer_is_writable_object(window, 0x0C))
    {
        return 0;
    }

    parent = *(uintptr_t*)(window + 0x08);
    if (parent != 0 && arcane_native_pointer_is_writable_object(parent, 0x19))
    {
        return parent;
    }

    return window;
}

static ArcaneSpecialistBuildSetSelector* arcane_specialist_build_set_selector_from_context(uintptr_t selector_context)
{
    uint32_t index;

    if (selector_context == 0)
    {
        return NULL;
    }

    for (index = 0; index < ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT; ++index)
    {
        if (g_specialist_build_set_selectors[index].click_context_token != 0 &&
            g_specialist_build_set_selectors[index].click_context_token == selector_context)
        {
            return &g_specialist_build_set_selectors[index];
        }
    }

    return NULL;
}

static ArcaneSpecialistBuildSetSelector* arcane_specialist_build_set_selector_for_existing_window(uintptr_t window)
{
    uint32_t index;

    if (window == 0)
    {
        return NULL;
    }

    for (index = 0; index < ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT; ++index)
    {
        if (ARCANE_LEASE_OBJECT(g_specialist_build_set_selectors[index].window) == window)
        {
            return &g_specialist_build_set_selectors[index];
        }
    }

    return NULL;
}

static ArcaneSpecialistBuildSetSelector* arcane_specialist_build_set_selector_for_window(uintptr_t window)
{
    ArcaneSpecialistBuildSetSelector* selector;
    ArcaneSpecialistBuildSetSelector* empty_selector;
    uint32_t index;

    if (!arcane_specialist_build_set_window_is_valid(window))
    {
        return NULL;
    }

    empty_selector = NULL;
    for (index = 0; index < ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT; ++index)
    {
        selector = &g_specialist_build_set_selectors[index];
        if (ARCANE_LEASE_OBJECT(selector->window) == window)
        {
            return selector;
        }

        if (ARCANE_LEASE_OBJECT(selector->window) != 0 && !arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window)))
        {
            arcane_specialist_build_set_hide_selector_buttons(selector);
            arcane_specialist_build_set_reset_selector(selector);
        }

        if (ARCANE_LEASE_OBJECT(selector->window) == 0 && empty_selector == NULL)
        {
            empty_selector = selector;
        }
    }

    if (empty_selector == NULL)
    {
        for (index = 0; index < ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT; ++index)
        {
            selector = &g_specialist_build_set_selectors[index];
            if (!arcane_specialist_build_set_window_is_visible(selector))
            {
                arcane_specialist_build_set_reset_selector(selector);
                empty_selector = selector;
                break;
            }
        }
    }

    if (empty_selector == NULL)
    {
        return NULL;
    }

    arcane_specialist_build_set_reset_selector(empty_selector);
    ARCANE_LEASE_OBJECT(empty_selector->window) = window;
    empty_selector->click_context_token = arcane_specialist_build_set_allocate_click_context_token();
    return empty_selector;
}

static uint8_t arcane_specialist_build_set_get_tab_bounds(
    ArcaneSpecialistBuildSetSelector* selector,
    uint32_t set_index,
    uint8_t active,
    int16_t* left,
    int16_t* top,
    int16_t* right,
    int16_t* bottom)
{
    int32_t form_left;
    int32_t form_top;
    int32_t form_right;
    int32_t form_bottom;
    int32_t parent_left;
    int32_t parent_top;
    int32_t parent_right;
    int32_t parent_bottom;
    int16_t slot_top;
    int16_t size;

    if (selector == NULL || left == NULL || top == NULL || right == NULL || bottom == NULL ||
        set_index == 0 || set_index > 2 || !arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window)) ||
        ARCANE_LEASE_OBJECT(selector->parent) == 0)
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(
            ARCANE_LEASE_OBJECT(selector->window),
            &form_left,
            &form_top,
            &form_right,
            &form_bottom))
    {
        return 0;
    }

    if (!arcane_community_quest_read_widget_absolute_rect(
            ARCANE_LEASE_OBJECT(selector->parent),
            &parent_left,
            &parent_top,
            &parent_right,
            &parent_bottom))
    {
        return 0;
    }

    size = active != 0
        ? ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE
        : ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE;
    slot_top = ARCANE_SLINFO_BUILD_SELECTOR_TOP;
    if (set_index == 2)
    {
        slot_top = (int16_t)(
            slot_top +
            (selector->active == 1
                ? ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE
                : ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE) +
            ARCANE_SLINFO_BUILD_SELECTOR_GAP);
    }

    *left = (int16_t)(form_right - parent_left + ARCANE_SLINFO_BUILD_SELECTOR_SIDE_OFFSET);
    *top = (int16_t)(form_top - parent_top + slot_top);
    *right = (int16_t)(*left + size);
    *bottom = (int16_t)(*top + size);
    return 1;
}

static void arcane_specialist_build_set_update_tab_bounds(
    ArcaneSpecialistBuildSetSelector* selector,
    uint32_t set_index)
{
    uint32_t index;
    uint8_t active;
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;

    if (selector == NULL || set_index == 0 || set_index > 2)
    {
        return;
    }

    index = set_index - 1;
    active = selector->active == set_index ? 1 : 0;
    if (!arcane_specialist_build_set_get_tab_bounds(selector, set_index, active, &left, &top, &right, &bottom))
    {
        return;
    }

    if (ARCANE_LEASE_OBJECT(selector->buttons[index]) != 0)
    {
        arcane_community_quest_set_bounds(ARCANE_LEASE_OBJECT(selector->buttons[index]), left, top, right, bottom);
    }
}

static void arcane_specialist_build_set_style_button(
    ArcaneSpecialistBuildSetSelector* selector,
    uintptr_t button,
    uint32_t set_index)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t descriptor_base;
    uintptr_t descriptor;
    uint8_t locked;
    uint8_t active;
    uint32_t tint;
    uint32_t border_dark;
    uint32_t border_light;
    uint16_t state_index;

    if (selector == NULL || button == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    locked = set_index == 2 && selector->second_unlocked == 0 ? 1 : 0;
    active = selector->active == set_index ? 1 : 0;
    if (locked != 0)
    {
        tint = ARCANE_SLINFO_BUILD_SELECTOR_LOCKED_BUTTON_TINT;
        border_dark = ARCANE_SLINFO_BUILD_SELECTOR_LOCKED_BUTTON_BORDER_DARK;
        border_light = ARCANE_SLINFO_BUILD_SELECTOR_LOCKED_BUTTON_BORDER_LIGHT;
    }
    else if (active != 0)
    {
        tint = ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_TINT;
        border_dark = ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_BORDER_DARK;
        border_light = ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_BORDER_LIGHT;
    }
    else
    {
        tint = ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_TINT;
        border_dark = ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_BORDER_DARK;
        border_light = ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_BORDER_LIGHT;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    descriptor_base = *(uintptr_t*)(exe_base + ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_DESC_PTR_RVA);
    if (descriptor_base == 0)
    {
        return;
    }

    *(uint32_t*)(button + 0x51) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_SHEET;

    __asm
    {
        mov dx, 2
        mov eax, button
        call set_state_count_fn
    }

    for (state_index = 0; state_index < 2; ++state_index)
    {
        descriptor = descriptor_base + state_index * 8u;
        __asm
        {
            mov ecx, descriptor
            mov dx, state_index
            mov eax, button
            call set_state_image_fn
        }
    }

    *(uint8_t*)(button + 0xE8) = 0;
    *(uint32_t*)(button + 0xE0) = border_dark;
    *(uint32_t*)(button + 0xE4) = border_light;
    *(uint32_t*)(button + 0xEC) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_COLOR;
    *(uint32_t*)(button + 0xF0) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_COLOR;
    *(uint8_t*)(button + 0xEB) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_FONT;
    *(uint8_t*)(button + 0xF4) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_MODE;
    *(uint8_t*)(button + 0xC8) = 0;
    *(uint8_t*)(button + 0x40) = ARCANE_SLINFO_BUILD_SELECTOR_BUTTON_ALPHA;
    *(uint32_t*)(button + 0x41) = tint;
}

static void arcane_specialist_build_set_update_visual_state(ArcaneSpecialistBuildSetSelector* selector)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t index;
    uint8_t visible;

    exe_base = arcane_main_module_base();
    if (selector == NULL || exe_base == 0)
    {
        return;
    }

    if (ARCANE_LEASE_OBJECT(selector->window) != 0 && !arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window)))
    {
        // The slinfo window was freed (screen teardown on map change / act4 relog) while the
        // selector cache kept the pointer. Drop the cache entry instead of styling through
        // dangling pointers every frame.
        arcane_specialist_build_set_drop_selector(selector);
        return;
    }

    if (selector->last_draw_tick_ms != 0 &&
        !arcane_specialist_build_set_window_is_recently_drawn(selector))
    {
        arcane_specialist_build_set_drop_selector(selector);
        return;
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    visible = arcane_specialist_build_set_window_is_visible(selector) &&
        arcane_specialist_build_set_window_is_recently_drawn(selector);
    if (visible == 0)
    {
        return;
    }

    for (index = 0; index < 2; ++index)
    {
        uintptr_t button;
        uint8_t interactive;

        button = ARCANE_LEASE_OBJECT(selector->buttons[index]);
        if (button != 0 && !arcane_specialist_build_set_button_is_live(selector, button))
        {
            ARCANE_LEASE_OBJECT(selector->buttons[index]) = 0;
            button = 0;
        }

        interactive = visible != 0;

        arcane_specialist_build_set_update_tab_bounds(selector, index + 1);
        if (button != 0)
        {
            arcane_specialist_build_set_style_button(selector, button, index + 1);
            arcane_native_set_widget_visible(set_visible_fn, button, visible);
            arcane_native_set_widget_interactive(button, interactive);
        }
    }

    if (visible != 0)
    {
        arcane_specialist_build_set_sync_button_z_order(selector);
    }
}

static void arcane_specialist_build_set_sync_overlay_from_draw(void)
{
    uint32_t index;

    __try
    {
        for (index = 0; index < ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT; ++index)
        {
            if (ARCANE_LEASE_OBJECT(g_specialist_build_set_selectors[index].window) != 0)
            {
                ArcaneSpecialistBuildSetSelector* selector;

                selector = &g_specialist_build_set_selectors[index];
                if (!arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window)) ||
                    (selector->last_draw_tick_ms != 0 &&
                        !arcane_specialist_build_set_window_is_recently_drawn(selector)))
                {
                    arcane_specialist_build_set_drop_selector(selector);
                }
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

__declspec(dllexport) void arcane_sync_specialist_build_set_selector_overlays(void)
{
    arcane_specialist_build_set_sync_overlay_from_draw();
}

static void __stdcall arcane_dispatch_sl_info_draw(uintptr_t widget)
{
    ArcaneSpecialistBuildSetSelector* selector;

    __try
    {
        if (widget == 0)
        {
            return;
        }

        selector = arcane_specialist_build_set_selector_for_window(widget);
        if (selector != NULL)
        {
            arcane_specialist_build_set_mark_window_drawn(selector);
            arcane_specialist_build_set_update_visual_state(selector);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static int arcane_install_sl_info_draw_hook(uintptr_t widget)
{
    uintptr_t exe_base;
    uintptr_t vtable;
    uintptr_t* draw_slot;
    uintptr_t current_draw;
    DWORD old_protect;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || widget == 0 || !arcane_widget_pointer_looks_valid(exe_base, widget))
    {
        return 0;
    }

    vtable = *(uintptr_t*)widget;
    if (vtable < exe_base || vtable > exe_base + 0x00600000u)
    {
        return 0;
    }

    draw_slot = (uintptr_t*)vtable;
    current_draw = *draw_slot;
    if (current_draw == (uintptr_t)arcane_sl_info_draw_hook)
    {
        g_sl_info_draw_slot = draw_slot;
        g_sl_info_draw_hook_installed = 1;
        g_sl_info_window_vtable = vtable;
        return 1;
    }
    if (g_sl_info_draw_hook_installed != 0)
    {
        return 1;
    }
    if (current_draw < exe_base || current_draw > exe_base + 0x00600000u)
    {
        return 0;
    }

    if (!VirtualProtect(draw_slot, sizeof(uintptr_t), PAGE_EXECUTE_READWRITE, &old_protect))
    {
        return 0;
    }

    g_sl_info_draw_original = current_draw;
    g_sl_info_draw_slot = draw_slot;
    *draw_slot = (uintptr_t)arcane_sl_info_draw_hook;
    FlushInstructionCache(GetCurrentProcess(), draw_slot, sizeof(uintptr_t));
    VirtualProtect(draw_slot, sizeof(uintptr_t), old_protect, &old_protect);
    g_sl_info_draw_hook_installed = 1;
    g_sl_info_window_vtable = vtable;
    return 1;
}

static void arcane_specialist_build_set_assign_button_text(uintptr_t button, const char* text)
{
    uintptr_t exe_base;
    char* delphi_text;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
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
        button + 0x100,
        delphi_text);
    arcane_free_delphi_string(delphi_text);
}

static uintptr_t arcane_specialist_build_set_create_button(
    ArcaneSpecialistBuildSetSelector* selector,
    uint32_t set_index)
{
    uintptr_t button;
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
    uint8_t active;

    if (selector == NULL || ARCANE_LEASE_OBJECT(selector->parent) == 0)
    {
        return 0;
    }

    button = arcane_community_quest_construct_widget(
        ARCANE_TEW_TEXT_BUTTON_CLASS_RVA,
        ARCANE_TEW_TEXT_BUTTON_CTOR_RVA,
        ARCANE_LEASE_OBJECT(selector->parent));
    if (button == 0)
    {
        return 0;
    }

    active = selector->active == set_index ? 1 : 0;
    if (arcane_specialist_build_set_get_tab_bounds(selector, set_index, active, &left, &top, &right, &bottom))
    {
        arcane_community_quest_set_bounds(button, left, top, right, bottom);
    }

    arcane_specialist_build_set_style_button(selector, button, set_index);
    arcane_specialist_build_set_assign_button_text(button, set_index == 2 ? "2" : "1");
    *(uint32_t*)(button + 0x60) = set_index;
    if (selector->click_context_token == 0)
    {
        selector->click_context_token = arcane_specialist_build_set_allocate_click_context_token();
    }
    *(uintptr_t*)(button + 0xBC) = selector->click_context_token;
    *(uintptr_t*)(button + 0xB8) =
        set_index == 2
            ? (uintptr_t)arcane_specialist_build_set_button_two_click_handler
            : (uintptr_t)arcane_specialist_build_set_button_one_click_handler;
    return button;
}

static void arcane_sync_specialist_build_set_selector(uintptr_t widget)
{
    uintptr_t exe_base;
    uint32_t transport_id;
    uintptr_t previous_parent;
    ArcaneSpecialistBuildSetSelector* selector;

    if (widget == 0 ||
        !arcane_sl_info_window_matches_vtable(widget, g_sl_info_window_vtable) ||
        !arcane_native_pointer_is_writable_object(
            widget,
            ARCANE_SLINFO_TRANSPORT_ID_OFFSET + sizeof(uint32_t)))
    {
        return;
    }

    transport_id = *(uint32_t*)(widget + ARCANE_SLINFO_TRANSPORT_ID_OFFSET);
    if (transport_id == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    selector = arcane_specialist_build_set_selector_for_window(widget);
    if (selector == NULL)
    {
        return;
    }

    (void)arcane_install_community_quest_shortcut_draw_hook(exe_base);
    (void)arcane_install_sl_info_draw_hook(widget);
    previous_parent = ARCANE_LEASE_OBJECT(selector->parent);
    ARCANE_LEASE_OBJECT(selector->parent) = arcane_specialist_build_set_root_parent_for_window(widget);
    if (ARCANE_LEASE_OBJECT(selector->parent) == 0)
    {
        return;
    }
    if (previous_parent != 0 && previous_parent != ARCANE_LEASE_OBJECT(selector->parent))
    {
        arcane_specialist_build_set_hide_selector_buttons(selector);
        ARCANE_LEASE_OBJECT(selector->buttons[0]) = 0;
        ARCANE_LEASE_OBJECT(selector->buttons[1]) = 0;
    }

    if (selector->transport_id != transport_id)
    {
        selector->transport_id = transport_id;
        if (!arcane_specialist_build_set_try_apply_cached_state(selector, transport_id))
        {
            selector->active = 1;
            selector->second_unlocked = 1;
        }
    }

    if (ARCANE_LEASE_OBJECT(selector->buttons[0]) == 0)
    {
        ARCANE_LEASE_OBJECT(selector->buttons[0]) = arcane_specialist_build_set_create_button(selector, 1);
    }
    if (ARCANE_LEASE_OBJECT(selector->buttons[1]) == 0)
    {
        ARCANE_LEASE_OBJECT(selector->buttons[1]) = arcane_specialist_build_set_create_button(selector, 2);
    }

    arcane_specialist_build_set_update_visual_state(selector);
}

static void arcane_specialist_build_set_apply_state(
    ArcaneSpecialistBuildSetSelector* selector,
    uint32_t active_set,
    int second_unlocked,
    uint64_t transport_id)
{
    if (selector == NULL)
    {
        return;
    }

    selector->active = active_set == 2 ? 2 : 1;
    selector->second_unlocked = second_unlocked != 0 ? 1 : 0;
    if (transport_id != 0)
    {
        selector->transport_id = transport_id;
    }
    arcane_specialist_build_set_update_visual_state(selector);
}

static uint8_t arcane_specialist_build_set_try_apply_cached_state(
    ArcaneSpecialistBuildSetSelector* selector,
    uint64_t transport_id)
{
    if (selector == NULL || g_specialist_build_set_cached_state_valid == 0)
    {
        return 0;
    }
    if (g_specialist_build_set_cached_transport_id != 0 && transport_id != 0 &&
        g_specialist_build_set_cached_transport_id != transport_id)
    {
        return 0;
    }

    selector->active = g_specialist_build_set_cached_active == 2 ? 2 : 1;
    selector->second_unlocked = g_specialist_build_set_cached_second_unlocked != 0 ? 1 : 0;
    if (transport_id != 0)
    {
        selector->transport_id = transport_id;
    }
    else if (g_specialist_build_set_cached_transport_id != 0)
    {
        selector->transport_id = g_specialist_build_set_cached_transport_id;
    }
    return 1;
}

__declspec(dllexport) void arcane_set_specialist_build_set_selector_state(
    uint32_t active_set,
    int second_unlocked,
    uint64_t transport_id)
{
    uint32_t index;
    uint8_t matched;

    matched = 0;
    g_specialist_build_set_cached_state_valid = 1;
    g_specialist_build_set_cached_active = active_set == 2 ? 2 : 1;
    g_specialist_build_set_cached_second_unlocked = second_unlocked != 0 ? 1 : 0;
    g_specialist_build_set_cached_transport_id = transport_id;
    for (index = 0; index < ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT; ++index)
    {
        ArcaneSpecialistBuildSetSelector* selector;

        selector = &g_specialist_build_set_selectors[index];
        if (ARCANE_LEASE_OBJECT(selector->window) == 0)
        {
            continue;
        }
        if (transport_id != 0 && selector->transport_id != 0 &&
            transport_id != selector->transport_id)
        {
            continue;
        }

        arcane_specialist_build_set_apply_state(
            selector,
            active_set,
            second_unlocked,
            transport_id);
        matched = 1;
    }

    if (matched == 0 && transport_id == 0)
    {
        arcane_specialist_build_set_sync_overlay_from_draw();
    }
}

static uintptr_t arcane_live_minimap_widget(uintptr_t exe_base)
{
    if (exe_base == 0)
    {
        return 0;
    }

    return *(uintptr_t*)(exe_base + ARCANE_MINIMAP_WIDGET_GLOBAL_RVA);
}

static void arcane_sync_minimap_selector_layout(uintptr_t minimap)
{
    uintptr_t map_image;
    int16_t selector_count;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;

    if (minimap == 0)
    {
        return;
    }

    map_image = *(uintptr_t*)(minimap + ARCANE_MINIMAP_IMAGE_WIDGET_OFFSET);
    if (map_image == 0)
    {
        return;
    }

    selector_count = *(int16_t*)(minimap + ARCANE_MINIMAP_SELECTOR_COUNT_OFFSET);
    if (selector_count <= 1)
    {
        if (arcane_community_quest_read_widget_local_rect(map_image, &left, &top, &right, &bottom) &&
            left == ARCANE_MINIMAP_IMAGE_COMPACT_LEFT &&
            top == ARCANE_MINIMAP_IMAGE_COMPACT_TOP &&
            right == ARCANE_MINIMAP_IMAGE_COMPACT_RIGHT &&
            bottom == ARCANE_MINIMAP_IMAGE_COMPACT_BOTTOM)
        {
            return;
        }

        arcane_community_quest_set_bounds(
            map_image,
            ARCANE_MINIMAP_IMAGE_COMPACT_LEFT,
            ARCANE_MINIMAP_IMAGE_COMPACT_TOP,
            ARCANE_MINIMAP_IMAGE_COMPACT_RIGHT,
            ARCANE_MINIMAP_IMAGE_COMPACT_BOTTOM);
        return;
    }

    if (arcane_community_quest_read_widget_local_rect(map_image, &left, &top, &right, &bottom) &&
        left == ARCANE_MINIMAP_IMAGE_STOCK_LEFT &&
        top == ARCANE_MINIMAP_IMAGE_STOCK_TOP &&
        right == ARCANE_MINIMAP_IMAGE_STOCK_RIGHT &&
        bottom == ARCANE_MINIMAP_IMAGE_STOCK_BOTTOM)
    {
        return;
    }

    arcane_community_quest_set_bounds(
        map_image,
        ARCANE_MINIMAP_IMAGE_STOCK_LEFT,
        ARCANE_MINIMAP_IMAGE_STOCK_TOP,
        ARCANE_MINIMAP_IMAGE_STOCK_RIGHT,
        ARCANE_MINIMAP_IMAGE_STOCK_BOTTOM);
}

__declspec(dllexport) int arcane_sync_minimap_selector_layout_now(void)
{
    uintptr_t exe_base;
    uintptr_t minimap;

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    minimap = arcane_live_minimap_widget(exe_base);
    if (minimap == 0)
    {
        return 0;
    }

    arcane_sync_minimap_selector_layout(minimap);
    return 1;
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

    minimap = arcane_live_minimap_widget(exe_base);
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
    int16_t top_inset;
    uintptr_t exe_base;
    uintptr_t minimap;
    uintptr_t minimap_image;
    int32_t image_left;
    int32_t image_top;
    int32_t image_right;
    int32_t image_bottom;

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

    /* The minimap widget includes the clock + "Channel : N" strip on its left, with the map image
       child offset past it. So the map image's local left marks where the clock block ends, and its
       top marks where the clock/channel rows end. Align the boss widget's RIGHT edge with the map
       image left (= the clock's right edge) and drop its TOP below the channel line. Falls back to
       the container edge + stock insets if the image child can't be read. */
    widget_right = (int16_t)(minimap_left - ARCANE_MAP_BOSS_WIDGET_GAP);
    top_inset = ARCANE_MINIMAP_IMAGE_STOCK_TOP;
    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        minimap = arcane_live_minimap_widget(exe_base);
        if (arcane_widget_pointer_looks_valid(exe_base, minimap))
        {
            minimap_image = *(uintptr_t*)(minimap + ARCANE_MINIMAP_IMAGE_WIDGET_OFFSET);
            if (arcane_widget_pointer_looks_valid(exe_base, minimap_image)
                && arcane_community_quest_read_widget_local_rect(
                    minimap_image, &image_left, &image_top, &image_right, &image_bottom)
                && image_right > image_left && image_top > 0)
            {
                widget_right = (int16_t)(minimap_left + image_left - ARCANE_MAP_BOSS_WIDGET_CLOCK_RIGHT_GUTTER);
                top_inset = (int16_t)image_top;
            }
        }
    }

    widget_left = (int16_t)(widget_right - ARCANE_MAP_BOSS_WIDGET_WIDTH);
    if (widget_left < ARCANE_MAP_BOSS_WIDGET_MIN_LEFT)
    {
        widget_left = ARCANE_MAP_BOSS_WIDGET_MIN_LEFT;
        widget_right = (int16_t)(widget_left + ARCANE_MAP_BOSS_WIDGET_WIDTH);
    }

    widget_top = (int16_t)(minimap_top + top_inset + ARCANE_MAP_BOSS_WIDGET_CLOCK_CLEARANCE);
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
    if (!arcane_native_pointer_is_executable(release_fn))
    {
        return;
    }
    __asm
    {
        push slot_data
        call release_fn
        pop ecx
    }
}

static void arcane_community_quest_clear_detail_reward_slot(void)
{
    uintptr_t exe_base;
    uintptr_t reward_slot;
    uintptr_t set_interactive_fn;
    uintptr_t slot_data;
    uint8_t* slot;

    arcane_community_quest_clear_reward_buff_hover_info();
    g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    if (reward_slot == 0)
    {
        ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) = 0;
        g_community_quest_detail_reward.row_index = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        g_community_quest_detail_reward.reward_buff_card_id = 0;
        return;
    }

    slot = (uint8_t*)(reward_slot + ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET);
    slot_data = *(uintptr_t*)slot;
    if (slot_data != 0)
    {
        arcane_community_quest_release_reward_slot(slot_data);
    }

    memset(slot, 0, 0x20);
    ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) = 0;
    g_community_quest_detail_reward.row_index = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    g_community_quest_detail_reward.reward_buff_card_id = 0;

    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
        if (arcane_native_pointer_is_executable(set_interactive_fn))
        {
            __asm
            {
                xor edx, edx
                mov eax, reward_slot
                call set_interactive_fn
            }
        }
    }

    *(uint32_t*)(reward_slot + 0x41) = 0xFFFFFFFFu;
    *(uint8_t*)(reward_slot + 0x8C) = 0;
    *(uint8_t*)(reward_slot + 0xD0) = 0;
    *(uint8_t*)(reward_slot + 0x19) = 0;
}

static int arcane_community_quest_configure_detail_reward_slot(
    uint32_t row_index,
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

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        g_community_quest_rows[row_index].visible == 0 ||
        ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot) == 0 ||
        reward_buff_card_id == 0)
    {
        arcane_community_quest_clear_detail_reward_slot();
        return 0;
    }

    arcane_community_quest_clear_detail_reward_slot();

    card_data = arcane_community_quest_lookup_buff_card(reward_buff_card_id);
    if (card_data == 0)
    {
        return 0;
    }
    arcane_community_quest_patch_custom_buff_card_info(card_data);

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    if (!arcane_native_pointer_is_readable_object(
            exe_base + ARCANE_COMMUNITY_QUEST_SLOT_CONTEXT_PTR_RVA,
            sizeof(uintptr_t)))
    {
        return 0;
    }
    slot_context = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_SLOT_CONTEXT_PTR_RVA);
    init_slot_fn = exe_base + ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA;
    set_interactive_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_INTERACTIVE_RVA;
    if (slot_context == 0 ||
        !arcane_native_pointer_is_executable(init_slot_fn) ||
        !arcane_native_pointer_is_executable(set_interactive_fn))
    {
        return 0;
    }

    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    slot = (uint8_t*)(reward_slot + ARCANE_COMMUNITY_QUEST_REWARD_WIDGET_SLOT_OFFSET);
    *(uint32_t*)(reward_slot + 0x60) = 0;
    *(uint8_t*)(reward_slot + 0xB4) = 9;
    *(uint16_t*)(reward_slot + 0xB6) = 0;
    *(uint16_t*)(reward_slot + 0xB8) = *(uint16_t*)card_data;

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

    __asm
    {
        mov edx, 1
        mov eax, reward_slot
        call set_interactive_fn
    }

    ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) = slot_data;
    g_community_quest_detail_reward.row_index = row_index;
    g_community_quest_detail_reward.reward_buff_card_id = reward_buff_card_id;
    *(uint8_t*)(reward_slot + 0x8C) = 1;
    *(uint8_t*)(reward_slot + 0xD0) = 0;
    *(uint8_t*)(reward_slot + 0x19) = 1;
    return 1;
}

static void arcane_configure_close_button_visual_states(uintptr_t button)
{
    static const uintptr_t close_descriptor_rvas[3] = {
        ARCANE_COMMUNITY_QUEST_CLOSE_NORMAL_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_CLOSE_HOVER_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_CLOSE_DOWN_DESC_PTR_RVA,
    };
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t descriptor;
    uint16_t state_index;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
    {
        return;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_FRAME_SHEET;
    __asm
    {
        mov dx, 3
        mov eax, button
        call set_state_count_fn
    }

    for (state_index = 0; state_index < 3; ++state_index)
    {
        descriptor = *(uintptr_t*)(exe_base + close_descriptor_rvas[state_index]);
        if (descriptor == 0)
        {
            continue;
        }

        __asm
        {
            mov ecx, descriptor
            mov dx, state_index
            mov eax, button
            call set_state_image_fn
        }
    }

    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
}

static void arcane_community_quest_configure_close_button(uintptr_t button)
{
    if (button == 0)
    {
        return;
    }

    arcane_configure_close_button_visual_states(button);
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
    arcane_community_quest_reset_local_window_state();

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
    arcane_native_style_window_caption_title(g_community_quest_window_title);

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

    g_community_quest_window_navigation_panel = arcane_community_quest_create_panel(
        g_community_quest_window_body,
        ARCANE_COMMUNITY_QUEST_NAV_LEFT,
        ARCANE_COMMUNITY_QUEST_NAV_TOP,
        ARCANE_COMMUNITY_QUEST_NAV_RIGHT,
        ARCANE_COMMUNITY_QUEST_NAV_BOTTOM,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    g_community_quest_window_detail_panel = arcane_community_quest_create_panel(
        g_community_quest_window_body,
        ARCANE_COMMUNITY_QUEST_DETAIL_LEFT,
        ARCANE_COMMUNITY_QUEST_DETAIL_TOP,
        ARCANE_COMMUNITY_QUEST_DETAIL_RIGHT,
        ARCANE_COMMUNITY_QUEST_DETAIL_BOTTOM,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);

    g_community_quest_window_detail_title = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel, 12, 10, 350, 30, 0xFFFFD46Au, "");
    g_community_quest_window_detail_objective = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel, 12, 34, 350, 72, 0xFFE5D7B7u, "");
    g_community_quest_window_detail_progress = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel, 12, 82, 350, 100, 0xFF84A2FFu, "");
    g_community_quest_window_detail_gauge = arcane_community_quest_create_progress_gauge(
        g_community_quest_window_detail_panel, 12, 104, 350, 116);
    g_community_quest_window_detail_remaining = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel, 12, 124, 350, 143, 0xFF84A2FFu, "");
    ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot) = arcane_community_quest_create_reward_slot(
        g_community_quest_window_detail_panel, 12, 158, 48, 194);
    g_community_quest_window_detail_reward_name = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel, 58, 158, 350, 179, 0xFFFFFFFFu, "");
    g_community_quest_window_detail_status = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel, 58, 181, 350, 202, 0xFFE5D7B7u, "");
    g_community_quest_window_waiting_label = arcane_community_quest_create_label(
        g_community_quest_window_detail_panel,
        12,
        92,
        350,
        121,
        0xFFE5D7B7u,
        "Waiting for mission data...");
    g_community_quest_detail_reward.row_index = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    g_community_quest_detail_reward.reward_buff_card_id = 0;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row_top = (int16_t)(6 + row_index *
            (ARCANE_COMMUNITY_QUEST_NAV_ROW_HEIGHT + ARCANE_COMMUNITY_QUEST_NAV_ROW_GAP));
        row = &g_community_quest_rows[row_index];
        row->visible = 0;
        row->title[0] = '\0';
        row->objective[0] = '\0';
        row->progress[0] = '\0';
        row->reward_name[0] = '\0';
        row->progress_percent = 0;
        row->completed = 0;
        row->reward_buff_card_id = 0;
        ARCANE_LEASE_OBJECT(row->panel) = arcane_community_quest_create_panel(
            g_community_quest_window_navigation_panel,
            6,
            row_top,
            ARCANE_COMMUNITY_QUEST_NAV_RIGHT - ARCANE_COMMUNITY_QUEST_NAV_LEFT - 6,
            (int16_t)(row_top + ARCANE_COMMUNITY_QUEST_NAV_ROW_HEIGHT),
            ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
        ARCANE_LEASE_OBJECT(row->title_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            8,
            8,
            160,
            27,
            0xFFFFFFFFu,
            "");
        ARCANE_LEASE_OBJECT(row->progress_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            8,
            32,
            160,
            50,
            ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR,
            "");
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 0);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 0);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 0);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 0);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 0);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_reward_name, 0);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 0);
    arcane_native_set_widget_visible(
        set_visible_fn,
        ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot),
        0);

    arcane_set_community_quest_window_tab(g_community_quest_active_tab);
    arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, g_community_quest_window, 0);
    return g_community_quest_window;
}

static void arcane_gold_eater_configure_close_button(uintptr_t button)
{
    if (button == 0)
    {
        return;
    }

    arcane_configure_close_button_visual_states(button);
    *(uintptr_t*)(button + 0xBC) = g_gold_eater_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_gold_eater_window_close_handler;
}

static void arcane_gold_eater_assign_action_button_text(uintptr_t button, const char* text)
{
    uintptr_t exe_base;
    char* delphi_text;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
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
        button + 0x100,
        delphi_text);
    arcane_free_delphi_string(delphi_text);
}

static void arcane_gold_eater_style_action_button(uintptr_t button, uint32_t action_mode)
{
    uintptr_t exe_base;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t descriptor_base;
    uintptr_t descriptor;
    const char* text;
    uint32_t tint;
    uint32_t border_dark;
    uint32_t border_light;
    uint16_t state_index;
    uint8_t interactive;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || button == 0)
    {
        return;
    }

    switch (action_mode)
    {
        case ARCANE_GOLD_EATER_ACTION_MODE_SPINNING:
            text = "SPINNING...";
            tint = ARCANE_GOLD_EATER_ACTION_SPINNING_TINT;
            border_dark = ARCANE_GOLD_EATER_ACTION_SPINNING_BORDER_DARK;
            border_light = ARCANE_GOLD_EATER_ACTION_SPINNING_BORDER_LIGHT;
            interactive = 0;
            break;
        case ARCANE_GOLD_EATER_ACTION_MODE_CLEAR:
            text = "CLEAR";
            tint = ARCANE_GOLD_EATER_ACTION_CLEAR_TINT;
            border_dark = ARCANE_GOLD_EATER_ACTION_CLEAR_BORDER_DARK;
            border_light = ARCANE_GOLD_EATER_ACTION_CLEAR_BORDER_LIGHT;
            interactive = 1;
            break;
        case ARCANE_GOLD_EATER_ACTION_MODE_ERROR:
            text = "TRY AGAIN";
            tint = ARCANE_GOLD_EATER_ACTION_ERROR_TINT;
            border_dark = ARCANE_GOLD_EATER_ACTION_ERROR_BORDER_DARK;
            border_light = ARCANE_GOLD_EATER_ACTION_ERROR_BORDER_LIGHT;
            interactive = 1;
            break;
        case ARCANE_GOLD_EATER_ACTION_MODE_READY:
        default:
            action_mode = ARCANE_GOLD_EATER_ACTION_MODE_READY;
            text = "SPIN";
            tint = ARCANE_GOLD_EATER_ACTION_READY_TINT;
            border_dark = ARCANE_GOLD_EATER_ACTION_READY_BORDER_DARK;
            border_light = ARCANE_GOLD_EATER_ACTION_READY_BORDER_LIGHT;
            interactive = 1;
            break;
    }

    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    descriptor_base = *(uintptr_t*)(exe_base + ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_DESC_PTR_RVA);
    if (descriptor_base != 0)
    {
        *(uint32_t*)(button + 0x51) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_SHEET;
        __asm
        {
            mov dx, 2
            mov eax, button
            call set_state_count_fn
        }
        for (state_index = 0; state_index < 2; ++state_index)
        {
            descriptor = descriptor_base + state_index * 8u;
            __asm
            {
                mov ecx, descriptor
                mov dx, state_index
                mov eax, button
                call set_state_image_fn
            }
        }
    }

    *(uint8_t*)(button + 0xE8) = 0;
    *(uint32_t*)(button + 0xE0) = border_dark;
    *(uint32_t*)(button + 0xE4) = border_light;
    *(uint32_t*)(button + 0xEC) = ARCANE_GOLD_EATER_ACTION_TEXT_COLOR;
    *(uint32_t*)(button + 0xF0) = ARCANE_GOLD_EATER_ACTION_TEXT_SHADOW_COLOR;
    *(uint8_t*)(button + 0xEB) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_FONT;
    *(uint8_t*)(button + 0xF4) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_MODE;
    *(uint8_t*)(button + 0xC8) = 0;
    *(uint8_t*)(button + 0x40) = ARCANE_SLINFO_BUILD_SELECTOR_BUTTON_ALPHA;
    *(uint32_t*)(button + 0x41) = tint;
    arcane_gold_eater_assign_action_button_text(button, text);
    arcane_native_set_widget_interactive(button, interactive);
    g_gold_eater_action_mode = (uint8_t)action_mode;
}

static void arcane_gold_eater_configure_spin_button(uintptr_t button)
{
    if (button == 0)
    {
        return;
    }

    *(uintptr_t*)(button + 0xBC) = g_gold_eater_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_gold_eater_spin_button_click_handler;
    arcane_gold_eater_style_action_button(button, g_gold_eater_action_mode);
}

static void arcane_gold_eater_style_info_label(uintptr_t label)
{
    uint8_t* style;

    if (label == 0)
    {
        return;
    }

    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = 1;
    style[1] = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_FONT;
    style[10] = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_MODE;
    arcane_native_set_widget_interactive(label, 0);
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
    uintptr_t cell_panel;
    uint32_t reward_index;
    uint8_t* slot;

    if (reward == NULL || ARCANE_LEASE_OBJECT(reward->slot) == 0)
    {
        return;
    }

    slot_widget = ARCANE_LEASE_OBJECT(reward->slot);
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
    ARCANE_LEASE_OBJECT(reward->slot_data) = 0;
    reward->item_vnum = 0;
    reward->amount = 0;
    reward->tier = 0;
    reward->visible = 0;
    reward->selected = 0;
    reward_index = (uint32_t)(reward - &g_gold_eater_rewards[0]);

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

        cell_panel = reward_index < ARCANE_GOLD_EATER_REWARD_COUNT
            ? g_gold_eater_reel_cell_panels[reward_index]
            : 0;
        if (cell_panel != 0)
        {
            *(uint32_t*)(cell_panel + 0x41) = ARCANE_GOLD_EATER_CELL_TINT;
            arcane_native_set_widget_visible(set_visible_fn, cell_panel, 1);
        }
    }

    *(uint32_t*)(slot_widget + 0x41) = ARCANE_GOLD_EATER_REWARD_IDLE_TINT;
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
    if (ARCANE_LEASE_OBJECT(reward->slot) == 0)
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

    slot_widget = ARCANE_LEASE_OBJECT(reward->slot);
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
    *(uint32_t*)(slot_widget + 0x41) = selected != 0
        ? ARCANE_GOLD_EATER_SELECTOR_TINT
        : ARCANE_GOLD_EATER_REWARD_IDLE_TINT;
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

    ARCANE_LEASE_OBJECT(reward->slot_data) = slot_data;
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
    int16_t slot_left;
    int16_t slot_top;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || g_gold_eater_selector_panel == 0)
    {
        return;
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    if (selected_index >= ARCANE_GOLD_EATER_REWARD_COUNT)
    {
        arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_selector_panel, 0);
        return;
    }

    slot_left = g_gold_eater_reward_positions[selected_index][0];
    slot_top = g_gold_eater_reward_positions[selected_index][1];
    arcane_community_quest_set_bounds(
        g_gold_eater_selector_panel,
        (int16_t)(slot_left - ARCANE_GOLD_EATER_REEL_CELL_INSET),
        (int16_t)(slot_top - ARCANE_GOLD_EATER_REEL_CELL_INSET),
        (int16_t)(slot_left - ARCANE_GOLD_EATER_REEL_CELL_INSET + ARCANE_GOLD_EATER_REEL_CELL_SIZE),
        (int16_t)(slot_top - ARCANE_GOLD_EATER_REEL_CELL_INSET + ARCANE_GOLD_EATER_REEL_CELL_SIZE));
    arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_selector_panel, 1);
}

static void arcane_gold_eater_set_reward_highlight(uint32_t selected_index)
{
    uint32_t reward_index;

    arcane_gold_eater_set_wheel_highlight(selected_index);
    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        ArcaneGoldEaterRewardSlot* reward = &g_gold_eater_rewards[reward_index];
        uint32_t color = reward_index == selected_index
            ? ARCANE_GOLD_EATER_SELECTOR_TINT
            : ARCANE_GOLD_EATER_REWARD_IDLE_TINT;

        reward->selected = reward_index == selected_index ? 1 : 0;
        if (ARCANE_LEASE_OBJECT(reward->slot) != 0)
        {
            *(uint32_t*)(ARCANE_LEASE_OBJECT(reward->slot) + 0x41) = color;
        }
    }
    g_gold_eater_selected_index = selected_index;
}

static void arcane_gold_eater_set_visual_offset(uint32_t offset)
{
    /* ABI retained for older callers; reel reward widgets intentionally never move. */
    (void)offset;
}

static uintptr_t arcane_create_gold_eater_window(uintptr_t root_widget)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t content_parent;
    uintptr_t set_visible_fn;
    uintptr_t close_button;
    uint32_t reward_index;
    int16_t window_left;
    int16_t window_top;
    int16_t window_right;
    int16_t window_bottom;

    if (root_widget == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }
    if (arcane_gold_eater_cached_window_is_live(exe_base, root_widget))
    {
        return g_gold_eater_window;
    }
    arcane_gold_eater_clear_cached_window();

    parent_widget = *(uintptr_t*)(root_widget + 0x08);
    if (parent_widget == 0)
    {
        parent_widget = root_widget;
    }

    arcane_gold_eater_center_window(
        parent_widget,
        &window_left,
        &window_top,
        &window_right,
        &window_bottom);
    g_gold_eater_window = arcane_gold_eater_create_native_form(
        parent_widget,
        window_left,
        window_top,
        window_right,
        window_bottom);
    if (g_gold_eater_window == 0)
    {
        return 0;
    }
    g_gold_eater_window_root = root_widget;

    g_gold_eater_window_title = arcane_community_quest_create_label(
        g_gold_eater_window,
        12,
        5,
        ARCANE_GOLD_EATER_WINDOW_WIDTH - 34,
        28,
        ARCANE_GOLD_EATER_CAPTION_TEXT_COLOR,
        "Fortuna's Wheel");
    arcane_native_style_window_caption_title(g_gold_eater_window_title);
    arcane_native_set_widget_interactive(g_gold_eater_window_title, 0);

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
        *(uint32_t*)(g_gold_eater_window_body + 0x41) = ARCANE_GOLD_EATER_BODY_TINT;
        arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_window_body, 1);
    }
    content_parent = g_gold_eater_window_body != 0
        ? g_gold_eater_window_body
        : g_gold_eater_window;

    g_gold_eater_cost_label = arcane_community_quest_create_label(
        content_parent,
        16,
        11,
        220,
        32,
        ARCANE_GOLD_EATER_COST_TEXT_COLOR,
        "");
    arcane_gold_eater_style_info_label(g_gold_eater_cost_label);
    g_gold_eater_status_label = arcane_community_quest_create_label(
        content_parent,
        226,
        11,
        528,
        32,
        ARCANE_GOLD_EATER_STATUS_TEXT_COLOR,
        "Spin to reveal the rewards.");
    arcane_gold_eater_style_info_label(g_gold_eater_status_label);

    g_gold_eater_reel_panel = arcane_community_quest_create_panel(
        content_parent,
        ARCANE_GOLD_EATER_REEL_LEFT,
        ARCANE_GOLD_EATER_REEL_TOP,
        ARCANE_GOLD_EATER_REEL_RIGHT,
        ARCANE_GOLD_EATER_REEL_BOTTOM,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    if (g_gold_eater_reel_panel != 0)
    {
        *(uint32_t*)(g_gold_eater_reel_panel + 0x41) = ARCANE_GOLD_EATER_REEL_TINT;
        arcane_native_set_widget_interactive(g_gold_eater_reel_panel, 0);
    }

    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        int16_t slot_left = g_gold_eater_reward_positions[reward_index][0];
        int16_t slot_top = g_gold_eater_reward_positions[reward_index][1];
        int16_t cell_left = (int16_t)(slot_left - ARCANE_GOLD_EATER_REEL_CELL_INSET);
        int16_t cell_top = (int16_t)(slot_top - ARCANE_GOLD_EATER_REEL_CELL_INSET);

        g_gold_eater_reel_cell_panels[reward_index] = arcane_community_quest_create_panel(
            content_parent,
            cell_left,
            cell_top,
            (int16_t)(cell_left + ARCANE_GOLD_EATER_REEL_CELL_SIZE),
            (int16_t)(cell_top + ARCANE_GOLD_EATER_REEL_CELL_SIZE),
            ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
        if (g_gold_eater_reel_cell_panels[reward_index] != 0)
        {
            *(uint32_t*)(g_gold_eater_reel_cell_panels[reward_index] + 0x41) =
                ARCANE_GOLD_EATER_CELL_TINT;
            arcane_native_set_widget_interactive(g_gold_eater_reel_cell_panels[reward_index], 0);
        }
    }

    g_gold_eater_selector_panel = arcane_community_quest_create_panel(
        content_parent,
        g_gold_eater_reward_positions[0][0] - ARCANE_GOLD_EATER_REEL_CELL_INSET,
        g_gold_eater_reward_positions[0][1] - ARCANE_GOLD_EATER_REEL_CELL_INSET,
        g_gold_eater_reward_positions[0][0] - ARCANE_GOLD_EATER_REEL_CELL_INSET +
            ARCANE_GOLD_EATER_REEL_CELL_SIZE,
        g_gold_eater_reward_positions[0][1] - ARCANE_GOLD_EATER_REEL_CELL_INSET +
            ARCANE_GOLD_EATER_REEL_CELL_SIZE,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    if (g_gold_eater_selector_panel != 0)
    {
        *(uint32_t*)(g_gold_eater_selector_panel + 0x41) = ARCANE_GOLD_EATER_SELECTOR_TINT;
        arcane_native_set_widget_interactive(g_gold_eater_selector_panel, 0);
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_selector_panel, 0);
    }

    for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
    {
        int16_t left = g_gold_eater_reward_positions[reward_index][0];
        int16_t top = g_gold_eater_reward_positions[reward_index][1];
        ARCANE_LEASE_OBJECT(g_gold_eater_rewards[reward_index].slot) = arcane_community_quest_create_reward_slot(
            content_parent,
            left,
            top,
            (int16_t)(left + 34),
            (int16_t)(top + 34));
        arcane_gold_eater_clear_reward_slot(&g_gold_eater_rewards[reward_index]);
    }

    g_gold_eater_spin_button = arcane_community_quest_construct_widget(
        ARCANE_TEW_TEXT_BUTTON_CLASS_RVA,
        ARCANE_TEW_TEXT_BUTTON_CTOR_RVA,
        content_parent);
    if (g_gold_eater_spin_button != 0)
    {
        arcane_community_quest_set_bounds(
            g_gold_eater_spin_button,
            ARCANE_GOLD_EATER_ACTION_LEFT,
            ARCANE_GOLD_EATER_ACTION_TOP,
            ARCANE_GOLD_EATER_ACTION_RIGHT,
            ARCANE_GOLD_EATER_ACTION_BOTTOM);
        arcane_gold_eater_configure_spin_button(g_gold_eater_spin_button);
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_gold_eater_spin_button, 1);
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_gold_eater_set_native_form_visible(g_gold_eater_window, 0);
    if (!arcane_gold_eater_cached_window_is_live(exe_base, root_widget))
    {
        arcane_gold_eater_clear_cached_window();
        return 0;
    }
    return g_gold_eater_window;
}

static void arcane_status_timer_configure_close_button(uintptr_t button)
{
    if (button == 0)
    {
        return;
    }

    arcane_configure_close_button_visual_states(button);
    *(uintptr_t*)(button + 0xBC) = g_status_timer_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_status_timer_window_close_handler;
}

static void arcane_status_timer_style_row_panel(uintptr_t panel, uint32_t row_index)
{
    if (panel == 0)
    {
        return;
    }

    *(uint32_t*)(panel + 0x41) = (row_index % 2u) == 0
        ? ARCANE_STATUS_TIMER_ROW_PANEL_TINT_EVEN
        : ARCANE_STATUS_TIMER_ROW_PANEL_TINT_ODD;
    arcane_native_set_widget_interactive(panel, 0);
}

static void arcane_status_timer_style_large_label_text(uintptr_t label)
{
    uint8_t* style;

    if (label == 0)
    {
        return;
    }

    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = ARCANE_STATUS_TIMER_TEXT_SCALE;
    style[1] = ARCANE_STATUS_TIMER_TEXT_FONT;
    style[10] = ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE;
}

static void arcane_status_timer_style_countdown_text(uintptr_t label)
{
    uint8_t* style;

    if (label == 0)
    {
        return;
    }

    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_SCALE;
    style[1] = ARCANE_STATUS_TIMER_TEXT_FONT;
    style[10] = ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE;
}

static void arcane_status_timer_reset_local_window_state(void)
{
    uint32_t row_index;

    g_status_timer_update_active = 0;
    g_status_timer_update_loading = 0;
    g_status_timer_update_row_count = 0;
    g_status_timer_committed_row_count = ARCANE_STATUS_TIMER_ROW_CAPACITY + 1u;
    g_status_timer_committed_loading = 2u;
    for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
    {
        ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
        memset(&row->committed, 0, sizeof(row->committed));
        row->committed.visible = 2u;
        memset(&row->staged, 0, sizeof(row->staged));
        row->staged_received = 0;
    }
}

static uintptr_t arcane_create_status_timer_window(uintptr_t root_widget)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t set_visible_fn;
    uintptr_t close_button;
    uint32_t row_index;
    int16_t window_left;
    int16_t window_top;
    int16_t window_right;
    int16_t window_bottom;

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_status_timer_window != 0 && g_status_timer_window_root == root_widget)
    {
        return g_status_timer_tree_ready ? g_status_timer_window : 0;
    }
    arcane_status_timer_reset_local_window_state();
    g_status_timer_tree_ready = 0;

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

    arcane_status_timer_center_window(
        parent_widget,
        &window_left,
        &window_top,
        &window_right,
        &window_bottom);
    g_status_timer_window = arcane_status_timer_create_native_form(
        parent_widget,
        window_left,
        window_top,
        window_right,
        window_bottom);
    if (g_status_timer_window == 0)
    {
        return 0;
    }
    g_status_timer_window_root = root_widget;

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    g_status_timer_window_title = arcane_community_quest_create_label(
        g_status_timer_window,
        12, 5,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 34, 28,
        ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR,
        "Event timers");
    if (g_status_timer_window_title == 0)
    {
        return 0;
    }
    arcane_native_style_window_caption_title(g_status_timer_window_title);
    arcane_native_set_widget_interactive(g_status_timer_window_title, 0);

    close_button = arcane_community_quest_construct_widget(
        ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
        ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA,
        g_status_timer_window);
    g_status_timer_window_close_button = close_button;
    if (close_button == 0)
    {
        return 0;
    }
    arcane_community_quest_set_bounds(
        close_button,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 24, 4,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 4, 24);
    arcane_status_timer_configure_close_button(close_button);
    arcane_native_set_widget_visible(set_visible_fn, close_button, 1);

    g_status_timer_window_body = arcane_community_quest_create_panel(
        g_status_timer_window,
        8, 33,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 8,
        ARCANE_STATUS_TIMER_WINDOW_HEIGHT - 8,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    if (g_status_timer_window_body == 0)
    {
        return 0;
    }
    arcane_native_set_widget_visible(set_visible_fn, g_status_timer_window_body, 1);

    g_status_timer_window_waiting_label = arcane_community_quest_create_label(
        g_status_timer_window_body,
        18,
        104,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 34,
        136,
        ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR,
        "Waiting for server timers...");
    if (g_status_timer_window_waiting_label == 0)
    {
        return 0;
    }
    arcane_status_timer_style_large_label_text(g_status_timer_window_waiting_label);

    for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
    {
        int16_t row_top = (int16_t)(ARCANE_STATUS_TIMER_ROW_TOP +
            row_index * (ARCANE_STATUS_TIMER_ROW_HEIGHT + ARCANE_STATUS_TIMER_ROW_GAP));
        ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
        memset(&row->committed, 0, sizeof(row->committed));
        memset(&row->staged, 0, sizeof(row->staged));
        row->staged_received = 0;
        ARCANE_LEASE_OBJECT(row->panel) = arcane_community_quest_create_panel(
            g_status_timer_window_body,
            10,
            row_top,
            ARCANE_STATUS_TIMER_WINDOW_WIDTH - 26,
            (int16_t)(row_top + ARCANE_STATUS_TIMER_ROW_HEIGHT),
            ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
        if (ARCANE_LEASE_OBJECT(row->panel) == 0)
        {
            return 0;
        }
        arcane_status_timer_style_row_panel(ARCANE_LEASE_OBJECT(row->panel), row_index);
        ARCANE_LEASE_OBJECT(row->accent_panel) = arcane_community_quest_create_panel(
            ARCANE_LEASE_OBJECT(row->panel),
            5, 5, 9, 49,
            ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
        ARCANE_LEASE_OBJECT(row->title_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            15, 5, 330, 25,
            ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR, "");
        ARCANE_LEASE_OBJECT(row->detail_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            15, 28, 330, 49,
            ARCANE_STATUS_TIMER_DETAIL_TEXT_COLOR, "");
        ARCANE_LEASE_OBJECT(row->countdown_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            340, 4, 470, 29,
            ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR, "");
        ARCANE_LEASE_OBJECT(row->phase_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            340, 31, 470, 50,
            ARCANE_STATUS_TIMER_PHASE_TEXT_COLOR, "");
        if (ARCANE_LEASE_OBJECT(row->accent_panel) == 0 ||
            ARCANE_LEASE_OBJECT(row->title_label) == 0 ||
            ARCANE_LEASE_OBJECT(row->detail_label) == 0 ||
            ARCANE_LEASE_OBJECT(row->countdown_label) == 0 ||
            ARCANE_LEASE_OBJECT(row->phase_label) == 0)
        {
            return 0;
        }
        *(uint32_t*)(ARCANE_LEASE_OBJECT(row->accent_panel) + 0x41) = ARCANE_STATUS_TIMER_ACCENT_TINT;
        arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->title_label));
        arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->detail_label));
        arcane_status_timer_style_countdown_text(ARCANE_LEASE_OBJECT(row->countdown_label));
        arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->phase_label));
    }
    g_status_timer_tree_ready = 1;

    arcane_native_set_widget_visible(
        set_visible_fn,
        g_status_timer_window_waiting_label,
        0);
    for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
    {
        ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->accent_panel), 0);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), 0);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->detail_label), 0);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->countdown_label), 0);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->phase_label), 0);
    }
    arcane_gold_eater_set_native_form_visible(g_status_timer_window, 0);
    return g_status_timer_window;
}

static void arcane_status_timer_copy_text(char* destination, size_t capacity, const char* source)
{
    size_t index;

    if (destination == NULL || capacity == 0)
    {
        return;
    }
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }
    for (index = 0; index + 1 < capacity && source[index] != '\0'; ++index)
    {
        destination[index] = source[index];
    }
    destination[index] = '\0';
}

static int16_t arcane_status_timer_height_for_rows(uint32_t row_count)
{
    uint32_t clamped = row_count > ARCANE_STATUS_TIMER_ROW_CAPACITY
        ? ARCANE_STATUS_TIMER_ROW_CAPACITY
        : row_count;
    uint32_t gaps = clamped > 0 ? clamped - 1 : 0;
    return (int16_t)(ARCANE_STATUS_TIMER_FIXED_CHROME_HEIGHT +
        clamped * ARCANE_STATUS_TIMER_ROW_HEIGHT +
        gaps * ARCANE_STATUS_TIMER_ROW_GAP);
}

static void arcane_status_timer_resize_window_for_rows(uint32_t row_count)
{
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int16_t parent_width;
    int16_t parent_height;
    int16_t window_height;
    uintptr_t parent_widget;

    if (g_status_timer_window == 0 ||
        !arcane_community_quest_read_widget_local_rect(
            g_status_timer_window, &left, &top, &right, &bottom))
    {
        return;
    }
    window_height = arcane_status_timer_height_for_rows(row_count);
    parent_widget = *(uintptr_t*)(g_status_timer_window + 0x08);
    arcane_gold_eater_read_parent_area(parent_widget, &parent_width, &parent_height);
    if (left + ARCANE_STATUS_TIMER_WINDOW_WIDTH > parent_width)
    {
        left = parent_width - ARCANE_STATUS_TIMER_WINDOW_WIDTH;
    }
    if (top + window_height > parent_height)
    {
        top = parent_height - window_height;
    }
    if (left < 0)
    {
        left = 0;
    }
    if (top < 0)
    {
        top = 0;
    }
    arcane_community_quest_set_bounds(
        g_status_timer_window,
        (int16_t)left,
        (int16_t)top,
        (int16_t)(left + ARCANE_STATUS_TIMER_WINDOW_WIDTH),
        (int16_t)(top + window_height));
    arcane_community_quest_set_bounds(
        g_status_timer_window_body,
        8, 33,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 8,
        (int16_t)(window_height - 8));
}

static void arcane_status_timer_apply_row(
    uintptr_t set_visible_fn,
    ArcaneStatusTimerRowWidgets* row)
{
    uint32_t title_color;
    uint32_t detail_color;
    uint32_t countdown_color;
    uint32_t phase_color;
    uint8_t style_changed;
    uint8_t visibility_changed;

    if (row == NULL)
    {
        return;
    }
    if (strcmp(row->committed.title, row->staged.title) != 0)
    {
        arcane_community_quest_assign_label_text(
            ARCANE_LEASE_OBJECT(row->title_label), row->staged.title);
    }
    if (strcmp(row->committed.detail, row->staged.detail) != 0)
    {
        arcane_community_quest_assign_label_text(
            ARCANE_LEASE_OBJECT(row->detail_label), row->staged.detail);
    }
    if (strcmp(row->committed.countdown, row->staged.countdown) != 0)
    {
        arcane_community_quest_assign_label_text(
            ARCANE_LEASE_OBJECT(row->countdown_label), row->staged.countdown);
    }
    if (strcmp(row->committed.phase, row->staged.phase) != 0)
    {
        arcane_community_quest_assign_label_text(
            ARCANE_LEASE_OBJECT(row->phase_label), row->staged.phase);
    }

    title_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : (row->staged.highlighted
            ? ARCANE_STATUS_TIMER_HIGHLIGHT_TITLE_COLOR
            : ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR);
    detail_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : ARCANE_STATUS_TIMER_DETAIL_TEXT_COLOR;
    countdown_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR;
    phase_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : ARCANE_STATUS_TIMER_PHASE_TEXT_COLOR;
    style_changed = row->committed.inactive != row->staged.inactive ||
        row->committed.highlighted != row->staged.highlighted ||
        row->committed.visible != row->staged.visible;
    visibility_changed = row->committed.visible != row->staged.visible;
    if (style_changed)
    {
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->title_label), title_color);
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->detail_label), detail_color);
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->countdown_label), countdown_color);
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->phase_label), phase_color);
    }
    if (visibility_changed)
    {
        arcane_native_set_widget_visible(
            set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), row->staged.visible);
        arcane_native_set_widget_visible(
            set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), row->staged.visible);
        arcane_native_set_widget_visible(
            set_visible_fn, ARCANE_LEASE_OBJECT(row->detail_label), row->staged.visible);
        arcane_native_set_widget_visible(
            set_visible_fn, ARCANE_LEASE_OBJECT(row->countdown_label), row->staged.visible);
        arcane_native_set_widget_visible(
            set_visible_fn, ARCANE_LEASE_OBJECT(row->phase_label), row->staged.visible);
    }
    if (style_changed)
    {
        arcane_native_set_widget_visible(
            set_visible_fn,
            ARCANE_LEASE_OBJECT(row->accent_panel),
            row->staged.visible && row->staged.highlighted && !row->staged.inactive);
    }
    row->committed = row->staged;
}

__declspec(dllexport) int arcane_set_status_timer_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }
        if (visible == 0)
        {
            if (g_status_timer_window != 0)
            {
                arcane_gold_eater_set_native_form_visible(g_status_timer_window, 0);
            }
            arcane_status_timer_reset_local_window_state();
            return 1;
        }
        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0 || arcane_create_status_timer_window(root_widget) == 0)
        {
            return 0;
        }
        arcane_gold_eater_set_native_form_visible(g_status_timer_window, 1);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_hide_existing_status_timer_window(void)
{
    __try
    {
        if (g_status_timer_window != 0)
        {
            arcane_gold_eater_set_native_form_visible(g_status_timer_window, 0);
        }
        arcane_status_timer_reset_local_window_state();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_begin_status_timer_window_update(
    uint32_t visible_row_count,
    int loading)
{
    uint32_t row_index;

    __try
    {
        if (g_status_timer_window == 0 ||
            !g_status_timer_tree_ready ||
            visible_row_count > ARCANE_STATUS_TIMER_ROW_CAPACITY)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        g_status_timer_update_active = 1;
        g_status_timer_update_row_count = visible_row_count;
        g_status_timer_update_loading = loading != 0;
        for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
        {
            ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
            memset(&row->staged, 0, sizeof(row->staged));
            row->staged_received = 0;
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_update_status_timer_window_row(
    uint32_t row_index,
    const char* title,
    const char* detail,
    const char* countdown,
    const char* phase,
    uint32_t phase_kind,
    int highlighted,
    int inactive,
    int visible)
{
    ArcaneStatusTimerRowWidgets* row;

    __try
    {
        if (!g_status_timer_update_active ||
            row_index >= g_status_timer_update_row_count ||
            row_index >= ARCANE_STATUS_TIMER_ROW_CAPACITY ||
            title == NULL || detail == NULL || countdown == NULL || phase == NULL)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        row = &g_status_timer_rows[row_index];
        arcane_status_timer_copy_text(row->staged.title, sizeof(row->staged.title), title);
        arcane_status_timer_copy_text(row->staged.detail, sizeof(row->staged.detail), detail);
        arcane_status_timer_copy_text(
            row->staged.countdown, sizeof(row->staged.countdown), countdown);
        arcane_status_timer_copy_text(row->staged.phase, sizeof(row->staged.phase), phase);
        row->staged.phase_kind = phase_kind;
        row->staged.highlighted = highlighted != 0;
        row->staged.inactive = inactive != 0;
        row->staged.visible = visible != 0;
        row->staged_received = 1;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_commit_status_timer_window_update(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t row_index;

    __try
    {
        if (!g_status_timer_update_active ||
            g_status_timer_window == 0 ||
            !g_status_timer_tree_ready)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        if (!g_status_timer_update_loading)
        {
            for (row_index = 0; row_index < g_status_timer_update_row_count; ++row_index)
            {
                ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
                if (!row->staged_received)
                {
                    g_status_timer_update_active = 0;
                    return 0;
                }
            }
        }
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (g_status_timer_committed_row_count != g_status_timer_update_row_count)
        {
            arcane_status_timer_resize_window_for_rows(g_status_timer_update_row_count);
        }
        for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
        {
            ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
            if (g_status_timer_update_loading ||
                row_index >= g_status_timer_update_row_count)
            {
                memset(&row->staged, 0, sizeof(row->staged));
            }
            arcane_status_timer_apply_row(set_visible_fn, row);
        }
        if (g_status_timer_committed_loading != g_status_timer_update_loading)
        {
            arcane_native_set_widget_visible(
                set_visible_fn,
                g_status_timer_window_waiting_label,
                g_status_timer_update_loading);
        }
        g_status_timer_committed_row_count = g_status_timer_update_row_count;
        g_status_timer_committed_loading = g_status_timer_update_loading;
        g_status_timer_update_active = 0;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_handle_status_timer_window_key_message(
    uint32_t message,
    uint32_t virtual_key)
{
    __try
    {
        if ((message != 0x0100u && message != 0x0104u) || virtual_key != 0x1Bu)
        {
            return 0;
        }
        if (!arcane_status_timer_native_window_is_visible())
        {
            return 0;
        }

        arcane_set_status_timer_window_visible(0);
        arcane_dispatch_status_timer_window_closed();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

/* ===================== Raid box drop-preview window =====================
 * A native VCL form listing a raid box's drop table (item icon + name + drop %),
 * mirroring the status-timer window (title/close/body + vertical rows) and the
 * gold-eater reward slot (item icon resolved by vnum). Driven from Rust via the
 * exports below. Trigger is wired separately (temp keybind for now). */
#define ARCANE_RAID_BOX_DROP_WINDOW_WIDTH 360
#define ARCANE_RAID_BOX_DROP_WINDOW_HEIGHT 420
#define ARCANE_RAID_BOX_DROP_ROW_COUNT 8u
#define ARCANE_RAID_BOX_DROP_ROW_HEIGHT 40
#define ARCANE_RAID_BOX_DROP_ROW_GAP 4
#define ARCANE_RAID_BOX_DROP_ROW_FIRST_TOP 8

typedef struct ArcaneRaidBoxDropRowWidgets
{
    ArcaneNativeLease panel;
    ArcaneNativeLease icon_slot;
    ArcaneNativeLease name_label;
    ArcaneNativeLease chance_label;
    uint32_t item_vnum;
    uint8_t visible;
} ArcaneRaidBoxDropRowWidgets;

static ArcaneNativeLease g_raid_box_drop_window_lease = {0};
static ArcaneNativeLease g_raid_box_drop_window_root_lease = {0};
static ArcaneNativeLease g_raid_box_drop_window_title_lease = {0};
static ArcaneNativeLease g_raid_box_drop_window_body_lease = {0};
static ArcaneNativeLease g_raid_box_drop_window_close_button_lease = {0};
#define g_raid_box_drop_window ARCANE_LEASE_OBJECT(g_raid_box_drop_window_lease)
#define g_raid_box_drop_window_root ARCANE_LEASE_OBJECT(g_raid_box_drop_window_root_lease)
#define g_raid_box_drop_window_title ARCANE_LEASE_OBJECT(g_raid_box_drop_window_title_lease)
#define g_raid_box_drop_window_body ARCANE_LEASE_OBJECT(g_raid_box_drop_window_body_lease)
#define g_raid_box_drop_window_close_button ARCANE_LEASE_OBJECT(g_raid_box_drop_window_close_button_lease)
static ArcaneRaidBoxDropRowWidgets g_raid_box_drop_rows[ARCANE_RAID_BOX_DROP_ROW_COUNT];

static int __cdecl arcane_raid_box_drop_native_window_is_visible(void)
{
    int visible;

    __try
    {
        visible = g_raid_box_drop_window != 0 && *(uint8_t*)(g_raid_box_drop_window + 0x18) != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        visible = 0;
    }

    return visible;
}

static void arcane_raid_box_drop_center_window(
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

    arcane_gold_eater_read_parent_area(parent_widget, &modal_width, &modal_height);
    centered_left = ((int32_t)modal_width - ARCANE_RAID_BOX_DROP_WINDOW_WIDTH) / 2;
    centered_top = ((int32_t)modal_height - ARCANE_RAID_BOX_DROP_WINDOW_HEIGHT) / 2;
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
    *right = (int16_t)(centered_left + ARCANE_RAID_BOX_DROP_WINDOW_WIDTH);
    *bottom = (int16_t)(centered_top + ARCANE_RAID_BOX_DROP_WINDOW_HEIGHT);
}

static void arcane_raid_box_drop_configure_close_button(uintptr_t button)
{
    if (button == 0)
    {
        return;
    }

    arcane_configure_close_button_visual_states(button);
    *(uintptr_t*)(button + 0xBC) = g_raid_box_drop_window;
    *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_raid_box_drop_window_close_handler;
}

/* Mirror of arcane_gold_eater_clear_reward_slot operating on a row's icon slot. */
static void arcane_raid_box_drop_clear_row_icon(uintptr_t slot_widget)
{
    uintptr_t exe_base;
    uintptr_t set_interactive_fn;
    uintptr_t set_visible_fn;
    uintptr_t slot_data;
    uint8_t* slot;

    if (slot_widget == 0)
    {
        return;
    }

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
    }

    *(uint32_t*)(slot_widget + 0x41) = 0xFFFFFFFFu;
    *(uint8_t*)(slot_widget + 0x8C) = 0;
    *(uint8_t*)(slot_widget + 0xD0) = 0;
    *(uint8_t*)(slot_widget + 0x19) = 0;
}

/* Mirror of arcane_gold_eater_configure_reward_slot operating on a row's icon slot. */
static int arcane_raid_box_drop_set_row_icon(uintptr_t slot_widget, uint32_t item_vnum, uint32_t amount)
{
    uintptr_t exe_base;
    uintptr_t item_data;
    uintptr_t slot_context;
    uintptr_t init_slot_fn;
    uintptr_t set_interactive_fn;
    uintptr_t set_visible_fn;
    uintptr_t slot_data;
    uint8_t* slot;
    uint32_t slot_aux;
    uint16_t display_amount;

    if (slot_widget == 0)
    {
        return 0;
    }

    arcane_raid_box_drop_clear_row_icon(slot_widget);
    if (item_vnum == 0)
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
    *(uint32_t*)(slot_widget + 0x41) = 0xFFFFFFFFu;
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

    *(uint8_t*)(slot_widget + 0x8C) = 1;
    *(uint8_t*)(slot_widget + 0xD0) = 0;
    *(uint8_t*)(slot_widget + 0x19) = 1;
    return 1;
}

static uintptr_t arcane_create_raid_box_drop_window(uintptr_t root_widget)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t set_visible_fn;
    uintptr_t close_button;
    uint32_t row_index;
    int16_t window_left;
    int16_t window_top;
    int16_t window_right;
    int16_t window_bottom;

    if (root_widget == 0)
    {
        return 0;
    }
    if (g_raid_box_drop_window != 0 && g_raid_box_drop_window_root == root_widget)
    {
        return g_raid_box_drop_window;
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

    arcane_raid_box_drop_center_window(
        parent_widget,
        &window_left,
        &window_top,
        &window_right,
        &window_bottom);
    g_raid_box_drop_window = arcane_status_timer_create_native_form(
        parent_widget,
        window_left,
        window_top,
        window_right,
        window_bottom);
    if (g_raid_box_drop_window == 0)
    {
        return 0;
    }
    g_raid_box_drop_window_root = root_widget;

    g_raid_box_drop_window_title = arcane_community_quest_create_label(
        g_raid_box_drop_window,
        12,
        5,
        ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 34,
        24,
        0xFFFFFFFFu,
        "Box Drops");
    arcane_native_set_widget_interactive(g_raid_box_drop_window_title, 0);

    close_button = arcane_community_quest_construct_widget(
        ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
        ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA,
        g_raid_box_drop_window);
    g_raid_box_drop_window_close_button = close_button;
    if (close_button != 0)
    {
        arcane_community_quest_set_bounds(
            close_button,
            ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 24,
            4,
            ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 4,
            24);
        arcane_raid_box_drop_configure_close_button(close_button);
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, close_button, 1);
    }

    g_raid_box_drop_window_body = arcane_community_quest_create_panel(
        g_raid_box_drop_window,
        8,
        31,
        ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 8,
        ARCANE_RAID_BOX_DROP_WINDOW_HEIGHT - 8,
        ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
    if (g_raid_box_drop_window_body != 0)
    {
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_raid_box_drop_window_body, 1);
    }

    for (row_index = 0; row_index < ARCANE_RAID_BOX_DROP_ROW_COUNT; ++row_index)
    {
        int16_t row_top = (int16_t)(ARCANE_RAID_BOX_DROP_ROW_FIRST_TOP
            + row_index * (ARCANE_RAID_BOX_DROP_ROW_HEIGHT + ARCANE_RAID_BOX_DROP_ROW_GAP));
        ArcaneRaidBoxDropRowWidgets* row = &g_raid_box_drop_rows[row_index];
        uintptr_t row_parent = g_raid_box_drop_window_body != 0 ? g_raid_box_drop_window_body : g_raid_box_drop_window;

        row->visible = 0;
        row->item_vnum = 0;
        ARCANE_LEASE_OBJECT(row->panel) = arcane_community_quest_create_panel(
            row_parent,
            11,
            row_top,
            ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 27,
            (int16_t)(row_top + ARCANE_RAID_BOX_DROP_ROW_HEIGHT),
            ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
            ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
        if (ARCANE_LEASE_OBJECT(row->panel) == 0)
        {
            continue;
        }
        arcane_native_set_widget_interactive(ARCANE_LEASE_OBJECT(row->panel), 0);

        ARCANE_LEASE_OBJECT(row->icon_slot) = arcane_community_quest_create_reward_slot(
            ARCANE_LEASE_OBJECT(row->panel),
            4,
            3,
            38,
            37);
        arcane_raid_box_drop_clear_row_icon(ARCANE_LEASE_OBJECT(row->icon_slot));

        ARCANE_LEASE_OBJECT(row->name_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            46,
            3,
            ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 36,
            21,
            0xFFFFFFFFu,
            "");
        arcane_native_set_widget_interactive(ARCANE_LEASE_OBJECT(row->name_label), 0);

        ARCANE_LEASE_OBJECT(row->chance_label) = arcane_community_quest_create_label(
            ARCANE_LEASE_OBJECT(row->panel),
            46,
            21,
            ARCANE_RAID_BOX_DROP_WINDOW_WIDTH - 36,
            38,
            0xFFFFD46Au,
            "");
        arcane_native_set_widget_interactive(ARCANE_LEASE_OBJECT(row->chance_label), 0);

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
    }

    arcane_gold_eater_set_native_form_visible(g_raid_box_drop_window, 0);
    return g_raid_box_drop_window;
}

__declspec(dllexport) int arcane_set_raid_box_drop_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_raid_box_drop_window(root_widget) == 0)
        {
            return 0;
        }

        arcane_gold_eater_set_native_form_visible(g_raid_box_drop_window, visible != 0 ? 1 : 0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_hide_existing_raid_box_drop_window(void)
{
    __try
    {
        if (g_raid_box_drop_window != 0)
        {
            arcane_gold_eater_set_native_form_visible(g_raid_box_drop_window, 0);
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_clear_raid_box_drop_window_rows(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t row_index;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_raid_box_drop_window == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        for (row_index = 0; row_index < ARCANE_RAID_BOX_DROP_ROW_COUNT; ++row_index)
        {
            ArcaneRaidBoxDropRowWidgets* row = &g_raid_box_drop_rows[row_index];
            arcane_raid_box_drop_clear_row_icon(ARCANE_LEASE_OBJECT(row->icon_slot));
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->name_label), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->chance_label), 0);
            row->visible = 0;
            row->item_vnum = 0;
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_update_raid_box_drop_window_row(
    uint32_t row_index,
    uint32_t item_vnum,
    uint32_t amount,
    const char* name,
    const char* chance,
    int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t set_visible_fn;
    ArcaneRaidBoxDropRowWidgets* row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || row_index >= ARCANE_RAID_BOX_DROP_ROW_COUNT)
        {
            return 0;
        }

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }
        if (arcane_create_raid_box_drop_window(root_widget) == 0)
        {
            return 0;
        }

        row = &g_raid_box_drop_rows[row_index];
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (visible == 0)
        {
            arcane_raid_box_drop_clear_row_icon(ARCANE_LEASE_OBJECT(row->icon_slot));
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->name_label), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->chance_label), 0);
            row->visible = 0;
            row->item_vnum = 0;
            return 1;
        }

        arcane_raid_box_drop_set_row_icon(ARCANE_LEASE_OBJECT(row->icon_slot), item_vnum, amount);
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->name_label), name);
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->chance_label), chance);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 1);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->name_label), 1);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->chance_label), 1);
        row->visible = 1;
        row->item_vnum = item_vnum;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_handle_raid_box_drop_window_key_message(
    uint32_t message,
    uint32_t virtual_key)
{
    __try
    {
        if ((message != 0x0100u && message != 0x0104u) || virtual_key != 0x1Bu)
        {
            return 0;
        }
        if (!arcane_raid_box_drop_native_window_is_visible())
        {
            return 0;
        }

        arcane_set_raid_box_drop_window_visible(0);
        arcane_dispatch_raid_box_drop_window_closed();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t parent_widget;
    int gold_eater_window_was_visible;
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

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (visible == 0)
        {
            if (arcane_gold_eater_cached_window_is_live(exe_base, root_widget))
            {
                arcane_gold_eater_set_native_form_visible(g_gold_eater_window, 0);
            }
            else
            {
                arcane_gold_eater_clear_cached_window();
            }
            return 1;
        }
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_gold_eater_window(root_widget) == 0)
        {
            return 0;
        }

        gold_eater_window_was_visible =
            g_gold_eater_window != 0 && *(uint8_t*)(g_gold_eater_window + 0x18) != 0 ? 1 : 0;
        parent_widget = *(uintptr_t*)(g_gold_eater_window + 0x08);
        if (!gold_eater_window_was_visible)
        {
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
            arcane_gold_eater_set_native_form_visible(g_gold_eater_window, 1);
            arcane_gold_eater_show_native_modal_cover(g_gold_eater_window);
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_gold_eater_clear_cached_window();
        return 0;
    }
}

__declspec(dllexport) int arcane_hide_existing_gold_eater_window(void)
{
    return arcane_set_gold_eater_window_visible(0);
}

__declspec(dllexport) int arcane_close_gold_eater_window_for_transition(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;

    __try
    {
        exe_base = arcane_main_module_base();
        root_widget = exe_base != 0 ? arcane_community_quest_live_root_widget(exe_base) : 0;
        if (arcane_gold_eater_cached_window_is_live(exe_base, root_widget))
        {
            arcane_gold_eater_set_native_form_visible(g_gold_eater_window, 0);
        }
        arcane_gold_eater_clear_cached_window();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_gold_eater_clear_cached_window();
        return 0;
    }
}

__declspec(dllexport) int arcane_clear_gold_eater_rewards(void)
{
    uint32_t reward_index;

    __try
    {
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
        for (reward_index = 0; reward_index < ARCANE_GOLD_EATER_REWARD_COUNT; ++reward_index)
        {
            arcane_gold_eater_clear_reward_slot(&g_gold_eater_rewards[reward_index]);
        }
        arcane_gold_eater_set_visual_offset(0);
        arcane_gold_eater_set_wheel_highlight(ARCANE_GOLD_EATER_NO_REWARD_INDEX);
        g_gold_eater_selected_index = ARCANE_GOLD_EATER_NO_REWARD_INDEX;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_wheel_visual_offset(uint32_t offset)
{
    __try
    {
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
        arcane_gold_eater_set_visual_offset(offset);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_visual_highlight_index(uint32_t reward_index)
{
    __try
    {
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
        if (reward_index >= ARCANE_GOLD_EATER_REWARD_COUNT)
        {
            arcane_gold_eater_set_wheel_highlight(ARCANE_GOLD_EATER_NO_REWARD_INDEX);
            return 1;
        }

        arcane_gold_eater_set_wheel_highlight(reward_index);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_gold_eater_action_mode(int action_mode)
{
    __try
    {
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
        if (g_gold_eater_spin_button == 0)
        {
            return 0;
        }
        if (action_mode < ARCANE_GOLD_EATER_ACTION_MODE_READY ||
            action_mode > ARCANE_GOLD_EATER_ACTION_MODE_ERROR)
        {
            action_mode = ARCANE_GOLD_EATER_ACTION_MODE_READY;
        }
        arcane_gold_eater_style_action_button(g_gold_eater_spin_button, (uint32_t)action_mode);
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
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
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
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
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
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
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
        if (!arcane_gold_eater_cached_window_is_current())
        {
            return 0;
        }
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

static void arcane_community_quest_reset_local_window_state(void)
{
    uint32_t row_index;
    ArcaneCommunityQuestRowWidgets* row;

    arcane_community_quest_clear_detail_reward_slot();
    g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    g_community_quest_window_dragging = 0;
    g_community_quest_window_drag_offset_x = 0;
    g_community_quest_window_drag_offset_y = 0;
    g_community_quest_remaining_text[0] = '\0';
    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row = &g_community_quest_rows[row_index];
        row->visible = 0;
        row->title[0] = '\0';
        row->objective[0] = '\0';
        row->progress[0] = '\0';
        row->reward_name[0] = '\0';
        row->progress_percent = 0;
        row->reward_buff_card_id = 0;
        row->completed = 0;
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

        if (visible == 0)
        {
            if (g_community_quest_window != 0)
            {
                set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
                arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window, 0);
            }
            arcane_community_quest_reset_local_window_state();
            return 1;
        }

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }

        if (arcane_create_community_quest_window(root_widget) == 0)
        {
            return 0;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window, 1);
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
        if (exe_base != 0 && g_community_quest_window != 0)
        {
            set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
            arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window, 0);
        }
        arcane_community_quest_reset_local_window_state();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        g_community_quest_window_dragging = 0;
        g_community_quest_remaining_text[0] = '\0';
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

__declspec(dllexport) int arcane_handle_gold_eater_window_key_message(
    uint32_t message,
    uint32_t virtual_key)
{
    __try
    {
        if ((message != 0x0100u && message != 0x0104u) || virtual_key != 0x1Bu)
        {
            return 0;
        }
        if (!arcane_gold_eater_native_window_is_visible())
        {
            return 0;
        }

        arcane_set_gold_eater_window_visible(0);
        arcane_dispatch_gold_eater_window_closed();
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
        g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
        {
            row = &g_community_quest_rows[row_index];
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->progress_label), 0);
            row->visible = 0;
            row->title[0] = '\0';
            row->objective[0] = '\0';
            row->progress[0] = '\0';
            row->reward_name[0] = '\0';
            row->progress_percent = 0;
            row->completed = 0;
            row->reward_buff_card_id = 0;
        }
        arcane_community_quest_clear_detail_reward_slot();
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_reward_name, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 0);
        arcane_native_set_widget_visible(
            set_visible_fn,
            ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot),
            0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void arcane_community_quest_copy_text(char* destination, size_t capacity, const char* source)
{
    size_t index;

    if (destination == NULL || capacity == 0)
    {
        return;
    }
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }
    for (index = 0; index + 1 < capacity && source[index] != '\0'; ++index)
    {
        destination[index] = source[index];
    }
    destination[index] = '\0';
}

static uint32_t arcane_community_quest_select_first_visible_row(void)
{
    uint32_t row_index;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        if (g_community_quest_rows[row_index].visible != 0)
        {
            return row_index;
        }
    }
    return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
}

__declspec(dllexport) int arcane_begin_community_quest_window_update(
    uint32_t active_tab,
    const char* remaining)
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
        g_community_quest_active_tab = active_tab != 0 ? 1 : 0;
        arcane_set_community_quest_window_tab(g_community_quest_active_tab);
        arcane_community_quest_copy_text(
            g_community_quest_remaining_text,
            sizeof(g_community_quest_remaining_text),
            remaining);
        arcane_community_quest_clear_detail_reward_slot();

        for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
        {
            row = &g_community_quest_rows[row_index];
            row->visible = 0;
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->progress_label), 0);
        }

        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_reward_name, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 0);
        arcane_native_set_widget_visible(
            set_visible_fn,
            ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot),
            0);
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
    const char* objective,
    const char* progress,
    const char* reward_name,
    uint32_t progress_percent,
    int completed,
    uint32_t reward_buff_card_id,
    int visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    ArcaneCommunityQuestRowWidgets* row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_window == 0 ||
            row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
        {
            return 0;
        }
        row = &g_community_quest_rows[row_index];
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        row->visible = visible != 0 ? 1 : 0;
        row->completed = completed != 0 ? 1 : 0;
        row->progress_percent = progress_percent > 100 ? 100 : progress_percent;
        row->reward_buff_card_id = reward_buff_card_id;
        arcane_community_quest_copy_text(row->title, sizeof(row->title), title);
        arcane_community_quest_copy_text(row->objective, sizeof(row->objective), objective);
        arcane_community_quest_copy_text(row->progress, sizeof(row->progress), progress);
        arcane_community_quest_copy_text(row->reward_name, sizeof(row->reward_name), reward_name);
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->title_label), row->title);
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->progress_label), row->progress);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), row->visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), row->visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->progress_label), row->visible);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void arcane_community_quest_refresh_navigation_style(void)
{
    uint32_t row_index;
    ArcaneCommunityQuestRowWidgets* row;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row = &g_community_quest_rows[row_index];
        if (row->visible == 0)
        {
            continue;
        }
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->title_label),
            row_index == g_community_quest_selected_row
                ? ARCANE_COMMUNITY_QUEST_SELECTED_TITLE_COLOR
                : ARCANE_COMMUNITY_QUEST_NORMAL_TITLE_COLOR);
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->progress_label),
            row->completed != 0
                ? ARCANE_COMMUNITY_QUEST_COMPLETED_TEXT_COLOR
                : ARCANE_COMMUNITY_QUEST_PROGRESS_TEXT_COLOR);
    }
}

static uint32_t arcane_community_quest_hit_test_navigation_row(
    int32_t mouse_x,
    int32_t mouse_y)
{
    uint32_t row_index;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        if (g_community_quest_rows[row_index].visible == 0)
        {
            continue;
        }
        if (!arcane_community_quest_read_widget_absolute_rect(
                ARCANE_LEASE_OBJECT(g_community_quest_rows[row_index].panel),
                &left,
                &top,
                &right,
                &bottom))
        {
            continue;
        }
        if (mouse_x >= left && mouse_x < right && mouse_y >= top && mouse_y < bottom)
        {
            return row_index;
        }
    }
    return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
}

static void arcane_community_quest_select_row(uint32_t row_index)
{
    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        g_community_quest_rows[row_index].visible == 0)
    {
        return;
    }
    if (g_community_quest_selected_row == row_index)
    {
        return;
    }
    arcane_community_quest_clear_reward_buff_hover_info();
    g_community_quest_selected_row = row_index;
    arcane_community_quest_refresh_navigation_style();
    arcane_community_quest_refresh_selected_detail();
}

static void arcane_community_quest_refresh_selected_detail(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    ArcaneCommunityQuestRowWidgets* row;
    int has_reward_slot;
    int show_reward_name;

    if (g_community_quest_selected_row >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
    {
        return;
    }
    row = &g_community_quest_rows[g_community_quest_selected_row];
    if (row->visible == 0)
    {
        return;
    }
    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_title, row->title);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_objective, row->objective);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_progress, row->progress);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_remaining, g_community_quest_remaining_text);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_reward_name, row->reward_name);
    arcane_community_quest_assign_label_text(
        g_community_quest_window_detail_status,
        g_community_quest_active_tab != 0
            ? (row->completed != 0 ? "Contribution completed" : "Your contribution")
            : (row->completed != 0 ? "Completed" : "In progress"));
    arcane_community_quest_set_progress_percent(g_community_quest_window_detail_gauge, row->progress_percent);
    has_reward_slot = 0;
    show_reward_name = 0;
    if (g_community_quest_active_tab == 0 && row->reward_buff_card_id != 0)
    {
        show_reward_name = 1;
        has_reward_slot = arcane_community_quest_configure_detail_reward_slot(
            g_community_quest_selected_row,
            row->reward_buff_card_id);
    }
    else
    {
        arcane_community_quest_clear_detail_reward_slot();
    }
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 1);
    arcane_native_set_widget_visible(
        set_visible_fn,
        g_community_quest_window_detail_reward_name,
        show_reward_name);
    arcane_native_set_widget_visible(
        set_visible_fn,
        ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot),
        has_reward_slot);
}

__declspec(dllexport) int arcane_commit_community_quest_window_update(void)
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
        if (g_community_quest_selected_row >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
            g_community_quest_rows[g_community_quest_selected_row].visible == 0)
        {
            g_community_quest_selected_row = arcane_community_quest_select_first_visible_row();
        }
        if (g_community_quest_selected_row == ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
        {
            arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
            return 1;
        }
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 0);
        arcane_community_quest_refresh_navigation_style();
        arcane_community_quest_refresh_selected_detail();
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
    uintptr_t reward_slot;
    int32_t reward_left;
    int32_t reward_top;
    int32_t reward_right;
    int32_t reward_bottom;

    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    if (g_community_quest_detail_reward.row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        reward_slot == 0 ||
        ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) == 0)
    {
        return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    }
    if (!arcane_community_quest_read_widget_absolute_rect(
            reward_slot,
            &reward_left,
            &reward_top,
            &reward_right,
            &reward_bottom))
    {
        return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    }
    if (mouse_x < reward_left || mouse_x >= reward_right ||
        mouse_y < reward_top || mouse_y >= reward_bottom)
    {
        return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
    }
    if (out_left != NULL)
    {
        *out_left = reward_left;
    }
    if (out_top != NULL)
    {
        *out_top = reward_top;
    }
    return g_community_quest_detail_reward.row_index;
}

static void arcane_community_quest_show_reward_buff_info(uint32_t row_index)
{
    uintptr_t exe_base;
    uintptr_t slot_mouse_fn;
    uintptr_t reward_slot;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        row_index != g_community_quest_detail_reward.row_index)
    {
        return;
    }

    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    if (reward_slot == 0 || ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    slot_mouse_fn = exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA;
    if (!arcane_native_pointer_is_executable(slot_mouse_fn))
    {
        return;
    }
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

static void arcane_community_quest_release_reward_buff_mouse(uint32_t row_index)
{
    uintptr_t exe_base;
    uintptr_t slot_mouse_release_fn;
    uintptr_t reward_slot;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        row_index != g_community_quest_detail_reward.row_index)
    {
        return;
    }

    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    if (reward_slot == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return;
    }

    slot_mouse_release_fn = exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RELEASE_RVA;
    if (!arcane_native_pointer_is_executable(slot_mouse_release_fn))
    {
        return;
    }
    __asm
    {
        xor edx, edx
        mov eax, reward_slot
        call slot_mouse_release_fn
    }
}

static void arcane_community_quest_show_reward_buff_hover_info(uint32_t row_index)
{
    uintptr_t exe_base;
    uintptr_t hover_info_manager;
    uintptr_t set_visible_fn;
    uintptr_t show_hover_info_fn;
    uintptr_t reward_slot;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        row_index != g_community_quest_detail_reward.row_index)
    {
        return;
    }

    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    if (reward_slot == 0 || ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) == 0)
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
    if (!arcane_native_pointer_is_writable_object(hover_info_manager, 0xE2))
    {
        return;
    }

    show_hover_info_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHOW_HOVER_INFO_RVA;
    if (!arcane_native_pointer_is_executable(show_hover_info_fn))
    {
        return;
    }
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
    if (hover_info_manager != 0 &&
        arcane_native_pointer_is_writable_object(hover_info_manager, 0xE2))
    {
        hide_hover_info_fn = exe_base + ARCANE_COMMUNITY_QUEST_HIDE_HOVER_INFO_RVA;
        if (arcane_native_pointer_is_executable(hide_hover_info_fn))
        {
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
    }

    slot_manager = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MANAGER_GLOBAL_RVA);
    if (slot_manager != 0 && arcane_native_pointer_is_writable_object(slot_manager, 0x04))
    {
        refresh_widget_fn = exe_base + ARCANE_COMMUNITY_QUEST_REFRESH_WIDGET_RVA;
        if (arcane_native_pointer_is_executable(refresh_widget_fn))
        {
            __asm
            {
                mov eax, slot_manager
                call refresh_widget_fn
            }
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
    uint32_t mouse_flags;

    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        row_index != g_community_quest_detail_reward.row_index)
    {
        return;
    }

    reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
    if (reward_slot == 0 || ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) == 0)
    {
        return;
    }

    exe_base = arcane_main_module_base();
    if (exe_base != 0)
    {
        slot_mouse_fn = exe_base + ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA;
        if (!arcane_native_pointer_is_executable(slot_mouse_fn))
        {
            return;
        }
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
    uint32_t navigation_row;
    uint32_t reward_row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            g_community_quest_window_dragging = 0;
            return 0;
        }

        if (g_community_quest_window == 0)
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

        if (message == 0x0201u)
        {
            navigation_row = arcane_community_quest_hit_test_navigation_row(
                native_mouse_x,
                native_mouse_y);
            if (navigation_row != ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
            {
                arcane_community_quest_select_row(navigation_row);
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
            g_community_quest_pressed_reward_row = reward_row;
            arcane_community_quest_show_reward_buff_info(reward_row);
            return 1;
        }
        if (message == 0x0205u && g_community_quest_pressed_reward_row != ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
        {
            arcane_community_quest_release_reward_buff_mouse(g_community_quest_pressed_reward_row);
            g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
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

static uintptr_t arcane_create_community_quest_button(
    uintptr_t root_widget,
    uintptr_t parent_widget,
    uintptr_t battle_pass_button)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t set_primary_image_fn;
    uintptr_t set_secondary_image_fn;
    uintptr_t button;
    uintptr_t bottom_button_owner;
    uintptr_t bottom_owner_battle_pass_button;
    uintptr_t bottom_owner_parent_widget;
    uintptr_t shortcut_widget;
    uintptr_t descriptor;
    uint32_t rect[2];
    int16_t button_left;
    int16_t button_top;
    int16_t button_right;
    int16_t button_bottom;
    uint8_t button_visible;
    uint8_t using_bottom_button_layer;
    uint8_t using_shortcut_layer;
    int32_t button_size;
    uint16_t state_index;

    if (g_community_quest_button_creation_enabled == 0)
    {
        return 0;
    }

    if (root_widget == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    bottom_button_owner = arcane_community_quest_live_bottom_button_owner(exe_base);
    if (bottom_button_owner != 0)
    {
        bottom_owner_battle_pass_button =
            arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner);
        if (bottom_owner_battle_pass_button != 0)
        {
            bottom_owner_parent_widget = arcane_widget_parent_if_valid(exe_base, bottom_owner_battle_pass_button);
            if (bottom_owner_parent_widget != 0)
            {
                battle_pass_button = bottom_owner_battle_pass_button;
                parent_widget = bottom_owner_parent_widget;
                root_widget = bottom_owner_parent_widget;
            }
        }
    }

    if (battle_pass_button == 0 || !arcane_community_quest_anchor_button_looks_valid(exe_base, parent_widget, battle_pass_button))
    {
        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, parent_widget);
    }
    if (battle_pass_button == 0)
    {
        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, root_widget);
    }
    if (battle_pass_button == 0)
    {
        return 0;
    }
    if (parent_widget == 0 || arcane_widget_parent_if_valid(exe_base, battle_pass_button) != parent_widget)
    {
        parent_widget = arcane_community_quest_shortcut_button_parent_widget(exe_base, root_widget, battle_pass_button);
    }
    if (parent_widget == 0)
    {
        return 0;
    }

    shortcut_widget = arcane_community_quest_live_shortcut_widget(exe_base);
    using_bottom_button_layer =
        bottom_button_owner != 0 &&
                battle_pass_button ==
                    arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner)
            ? 1
            : 0;
    using_shortcut_layer = using_bottom_button_layer == 0 && shortcut_widget != 0 && parent_widget == shortcut_widget ? 1 : 0;
    button_size = using_shortcut_layer != 0 ? ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SIZE : ARCANE_COMMUNITY_QUEST_BUTTON_SIZE;

    if (g_community_quest_button != 0 && g_community_quest_button_root == parent_widget)
    {
        if (battle_pass_button != 0)
        {
            g_community_quest_battle_pass_button = battle_pass_button;
        }
        if (using_shortcut_layer != 0)
        {
            (void)arcane_install_community_quest_shortcut_draw_hook(exe_base);
        }
        return g_community_quest_button;
    }
    if (g_community_quest_button != 0)
    {
        arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, g_community_quest_button, 0);
        g_community_quest_button = 0;
        g_community_quest_button_root = 0;
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    set_primary_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_PRIMARY_IMAGE_RVA;
    set_secondary_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_SECONDARY_IMAGE_RVA;
    if (using_shortcut_layer != 0)
    {
        button = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_CTOR_RVA,
            parent_widget);
    }
    else if (using_bottom_button_layer != 0)
    {
        button = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CTOR_RVA,
            parent_widget);
    }
    else
    {
        button = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA,
            parent_widget);
    }
    if (button == 0)
    {
        return 0;
    }

    if (using_shortcut_layer != 0)
    {
        (void)arcane_install_community_quest_shortcut_draw_hook(exe_base);
    }

    if (battle_pass_button == 0 || !arcane_community_quest_calculate_button_rect(
                                     parent_widget,
                                     battle_pass_button,
                                     rect,
                                     button_size))
    {
        button_left = ARCANE_COMMUNITY_QUEST_BUTTON_LEFT;
        button_top = ARCANE_COMMUNITY_QUEST_BUTTON_TOP;
        button_right = (int16_t)(button_left + button_size);
        button_bottom = (int16_t)(button_top + button_size);
        rect[0] = ((uint32_t)(uint16_t)button_left) | ((uint32_t)(uint16_t)button_top << 16);
        rect[1] = ((uint32_t)(uint16_t)button_right) | ((uint32_t)(uint16_t)button_bottom << 16);
    }
    arcane_community_quest_expand_parent_for_child_rect(parent_widget, rect);
    button_visible = 0;
    if (arcane_community_quest_button_should_be_visible(exe_base, battle_pass_button) != 0)
    {
        button_visible = 1;
    }

    arcane_community_quest_set_bounds(
        button,
        (int16_t)(rect[0] & 0xFFFFu),
        (int16_t)(rect[0] >> 16),
        (int16_t)(rect[1] & 0xFFFFu),
        (int16_t)(rect[1] >> 16));

    *(uint32_t*)(button + 0x51) = ARCANE_COMMUNITY_QUEST_BUTTON_IMAGE_SHEET;
    *(uint32_t*)(button + 0x41) = 0xFFFFFFFFu;
    if (using_shortcut_layer != 0)
    {
        *(uint8_t*)(button + 0xB4) = ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_KIND;
        *(uint32_t*)(button + 0x60) = 2;
        *(uint8_t*)(button + 0x11C) = 1;
        *(uintptr_t*)(button + 0xA4) = parent_widget;
        *(uintptr_t*)(button + 0xA0) = (uintptr_t)arcane_community_quest_button_click_handler;

        descriptor = (uintptr_t)&g_community_quest_button_descriptors[0][0];
        __asm
        {
            mov edx, descriptor
            mov eax, button
            call set_primary_image_fn
        }

        descriptor = (uintptr_t)&g_community_quest_button_descriptors[1][0];
        __asm
        {
            mov edx, descriptor
            mov eax, button
            call set_secondary_image_fn
        }
    }
    else
    {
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

        *(uint32_t*)(button + 0x60) = 0;
        *(uintptr_t*)(button + 0xBC) = using_bottom_button_layer != 0 ? bottom_button_owner : parent_widget;
        *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_community_quest_button_click_handler;
        *(uintptr_t*)(button + 0xEC) = using_bottom_button_layer != 0 ? bottom_button_owner : parent_widget;
        *(uintptr_t*)(button + 0xE8) = (uintptr_t)arcane_community_quest_button_noop_handler;
        *(uintptr_t*)(button + 0xF4) = using_bottom_button_layer != 0 ? bottom_button_owner : parent_widget;
        *(uintptr_t*)(button + 0xF0) = (uintptr_t)arcane_community_quest_button_noop_handler;
    }

    arcane_native_set_widget_visible(set_visible_fn, button, button_visible);

    g_community_quest_button = button;
    g_community_quest_button_root = parent_widget;
    g_community_quest_battle_pass_button = battle_pass_button;
    return button;
}

__declspec(dllexport) int arcane_set_community_quest_button_creation_enabled(int enabled)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        g_community_quest_button_creation_enabled = enabled != 0 ? 1 : 0;
        if (g_community_quest_button_creation_enabled != 0)
        {
            return 1;
        }

        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_button == 0)
        {
            return 1;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        __asm
        {
            xor dl, dl
            mov eax, dword ptr [g_community_quest_button_lease]
            call set_visible_fn
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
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
            mov eax, dword ptr [g_community_quest_button_lease]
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
        if (g_community_quest_button_creation_enabled == 0)
        {
            return 0;
        }

        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        if (g_community_quest_button != 0 &&
            arcane_widget_pointer_looks_valid(exe_base, g_community_quest_button_root))
        {
            return 1;
        }
        g_community_quest_button = 0;
        g_community_quest_button_root = 0;

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }

        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, 0);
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
    uintptr_t parent_widget;
    uintptr_t shortcut_widget;
    uintptr_t battle_pass_button;
    uintptr_t set_visible_fn;
    uint32_t rect[2];
    int32_t button_size;
    int32_t button_visible;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_button == 0)
        {
            return 0;
        }
        if (g_community_quest_button_creation_enabled == 0)
        {
            arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, g_community_quest_button, 0);
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }

        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, g_community_quest_button_root);
        if (battle_pass_button == 0)
        {
            __asm
            {
                xor dl, dl
                mov eax, dword ptr [g_community_quest_button_lease]
                call set_visible_fn
            }
            return 0;
        }

        parent_widget = arcane_community_quest_shortcut_button_parent_widget(exe_base, root_widget, battle_pass_button);
        if (parent_widget == 0)
        {
            return 0;
        }
        if (parent_widget != g_community_quest_button_root)
        {
            __asm
            {
                xor dl, dl
                mov eax, dword ptr [g_community_quest_button_lease]
                call set_visible_fn
            }
            g_community_quest_button = 0;
            g_community_quest_button_root = 0;
            return arcane_create_community_quest_button(root_widget, parent_widget, battle_pass_button) != 0 ? 1 : 0;
        }

        button_visible = arcane_community_quest_button_should_be_visible(exe_base, battle_pass_button);
        if (button_visible == 0)
        {
            __asm
            {
                xor dl, dl
                mov eax, dword ptr [g_community_quest_button_lease]
                call set_visible_fn
            }
            return 1;
        }

        shortcut_widget = arcane_community_quest_live_shortcut_widget(exe_base);
        button_size = shortcut_widget != 0 && parent_widget == shortcut_widget
            ? ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SIZE
            : ARCANE_COMMUNITY_QUEST_BUTTON_SIZE;
        if (!arcane_community_quest_calculate_button_rect(
                parent_widget,
                battle_pass_button,
                rect,
                button_size))
        {
            __asm
            {
                xor dl, dl
                mov eax, dword ptr [g_community_quest_button_lease]
                call set_visible_fn
            }
            return 0;
        }
        arcane_community_quest_expand_parent_for_child_rect(parent_widget, rect);

        if (*(uint32_t*)(g_community_quest_button + 0x10) == rect[0] &&
            *(uint32_t*)(g_community_quest_button + 0x14) == rect[1])
        {
            __asm
            {
                mov dl, byte ptr button_visible
                mov eax, dword ptr [g_community_quest_button_lease]
                call set_visible_fn
            }
            return 1;
        }

        arcane_community_quest_set_bounds(
            g_community_quest_button,
            (int16_t)(rect[0] & 0xFFFFu),
            (int16_t)(rect[0] >> 16),
            (int16_t)(rect[1] & 0xFFFFu),
            (int16_t)(rect[1] >> 16));

        __asm
        {
            mov dl, byte ptr button_visible
            mov eax, dword ptr [g_community_quest_button_lease]
            call set_visible_fn
        }

        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void arcane_status_timer_clear_button_cache(void)
{
    g_status_timer_button = 0;
    g_status_timer_button_root = 0;
    g_status_timer_battle_pass_button = 0;
}

static int arcane_status_timer_cached_button_is_live(uintptr_t exe_base)
{
    uintptr_t parent_widget;

    if (g_status_timer_button == 0)
    {
        return 0;
    }
    if (!arcane_widget_pointer_looks_valid(exe_base, g_status_timer_button))
    {
        return 0;
    }
    if (g_status_timer_button_root == 0 ||
        !arcane_widget_pointer_looks_valid(exe_base, g_status_timer_button_root))
    {
        return 0;
    }

    parent_widget = arcane_widget_parent_if_valid(exe_base, g_status_timer_button);
    return parent_widget == g_status_timer_button_root ? 1 : 0;
}

static int arcane_status_timer_hide_cached_button(uintptr_t exe_base)
{
    uintptr_t button;

    if (!arcane_status_timer_cached_button_is_live(exe_base))
    {
        arcane_status_timer_clear_button_cache();
        return 0;
    }

    button = g_status_timer_button;
    __try
    {
        arcane_native_set_widget_visible(exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA, button, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_status_timer_clear_button_cache();
        return 0;
    }

    return 1;
}

static uintptr_t arcane_create_status_timer_button(
    uintptr_t root_widget,
    uintptr_t parent_widget,
    uintptr_t battle_pass_button)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uintptr_t set_state_count_fn;
    uintptr_t set_state_image_fn;
    uintptr_t set_primary_image_fn;
    uintptr_t set_secondary_image_fn;
    uintptr_t button;
    uintptr_t bottom_button_owner;
    uintptr_t bottom_owner_battle_pass_button;
    uintptr_t bottom_owner_parent_widget;
    uintptr_t shortcut_widget;
    uintptr_t descriptor;
    uint32_t rect[2];
    int16_t button_left;
    int16_t button_top;
    int16_t button_right;
    int16_t button_bottom;
    uint8_t button_visible;
    uint8_t using_bottom_button_layer;
    uint8_t using_shortcut_layer;
    int32_t button_size;
    uint16_t state_index;

    if (g_status_timer_button_creation_enabled == 0)
    {
        return 0;
    }
    if (root_widget == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }

    bottom_button_owner = arcane_community_quest_live_bottom_button_owner(exe_base);
    if (bottom_button_owner != 0)
    {
        bottom_owner_battle_pass_button =
            arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner);
        if (bottom_owner_battle_pass_button != 0)
        {
            bottom_owner_parent_widget = arcane_widget_parent_if_valid(exe_base, bottom_owner_battle_pass_button);
            if (bottom_owner_parent_widget != 0)
            {
                battle_pass_button = bottom_owner_battle_pass_button;
                parent_widget = bottom_owner_parent_widget;
                root_widget = bottom_owner_parent_widget;
            }
        }
    }

    if (battle_pass_button == 0 || !arcane_community_quest_anchor_button_looks_valid(exe_base, parent_widget, battle_pass_button))
    {
        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, parent_widget);
    }
    if (battle_pass_button == 0)
    {
        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, root_widget);
    }
    if (battle_pass_button == 0)
    {
        return 0;
    }
    if (parent_widget == 0 || arcane_widget_parent_if_valid(exe_base, battle_pass_button) != parent_widget)
    {
        parent_widget = arcane_community_quest_shortcut_button_parent_widget(exe_base, root_widget, battle_pass_button);
    }
    if (parent_widget == 0)
    {
        return 0;
    }

    shortcut_widget = arcane_community_quest_live_shortcut_widget(exe_base);
    using_bottom_button_layer =
        bottom_button_owner != 0 &&
                battle_pass_button ==
                    arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner)
            ? 1
            : 0;
    using_shortcut_layer = using_bottom_button_layer == 0 && shortcut_widget != 0 && parent_widget == shortcut_widget ? 1 : 0;
    button_size = using_shortcut_layer != 0 ? ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SIZE : ARCANE_COMMUNITY_QUEST_BUTTON_SIZE;

    if (arcane_status_timer_cached_button_is_live(exe_base) && g_status_timer_button_root == parent_widget)
    {
        if (battle_pass_button != 0)
        {
            g_status_timer_battle_pass_button = battle_pass_button;
        }
        if (using_shortcut_layer != 0)
        {
            (void)arcane_install_community_quest_shortcut_draw_hook(exe_base);
        }
        return g_status_timer_button;
    }
    if (g_status_timer_button != 0)
    {
        (void)arcane_status_timer_hide_cached_button(exe_base);
        arcane_status_timer_clear_button_cache();
    }

    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    set_state_count_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_COUNT_RVA;
    set_state_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_STATE_IMAGE_RVA;
    set_primary_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_PRIMARY_IMAGE_RVA;
    set_secondary_image_fn = exe_base + ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_SECONDARY_IMAGE_RVA;
    if (using_shortcut_layer != 0)
    {
        button = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_CTOR_RVA,
            parent_widget);
    }
    else if (using_bottom_button_layer != 0)
    {
        button = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CTOR_RVA,
            parent_widget);
    }
    else
    {
        button = arcane_community_quest_construct_widget(
            ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA,
            ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA,
            parent_widget);
    }
    if (button == 0)
    {
        return 0;
    }

    if (using_shortcut_layer != 0)
    {
        (void)arcane_install_community_quest_shortcut_draw_hook(exe_base);
    }

    if (!arcane_status_timer_calculate_button_rect(parent_widget, battle_pass_button, rect, button_size))
    {
        button_left = (int16_t)(ARCANE_COMMUNITY_QUEST_BUTTON_LEFT - button_size - 2);
        button_top = (int16_t)(ARCANE_COMMUNITY_QUEST_BUTTON_TOP + button_size + 2);
        if (button_left < 0)
        {
            button_left = ARCANE_COMMUNITY_QUEST_BUTTON_LEFT;
        }
        button_right = (int16_t)(button_left + button_size);
        button_bottom = (int16_t)(button_top + button_size);
        rect[0] = ((uint32_t)(uint16_t)button_left) | ((uint32_t)(uint16_t)button_top << 16);
        rect[1] = ((uint32_t)(uint16_t)button_right) | ((uint32_t)(uint16_t)button_bottom << 16);
    }
    arcane_community_quest_expand_parent_for_child_rect(parent_widget, rect);
    button_visible = 0;
    if (arcane_community_quest_button_should_be_visible(exe_base, battle_pass_button) != 0)
    {
        button_visible = 1;
    }

    arcane_community_quest_set_bounds(
        button,
        (int16_t)(rect[0] & 0xFFFFu),
        (int16_t)(rect[0] >> 16),
        (int16_t)(rect[1] & 0xFFFFu),
        (int16_t)(rect[1] >> 16));

    *(uint32_t*)(button + 0x51) = ARCANE_STATUS_TIMER_BUTTON_IMAGE_SHEET;
    *(uint32_t*)(button + 0x41) = ARCANE_STATUS_TIMER_BUTTON_TINT;
    if (using_shortcut_layer != 0)
    {
        *(uint8_t*)(button + 0xB4) = ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_KIND;
        *(uint32_t*)(button + 0x60) = 2;
        *(uint8_t*)(button + 0x11C) = 1;
        *(uintptr_t*)(button + 0xA4) = parent_widget;
        *(uintptr_t*)(button + 0xA0) = (uintptr_t)arcane_status_timer_button_click_handler;

        descriptor = (uintptr_t)&g_status_timer_button_descriptors[0][0];
        __asm
        {
            mov edx, descriptor
            mov eax, button
            call set_primary_image_fn
        }

        descriptor = (uintptr_t)&g_status_timer_button_descriptors[1][0];
        __asm
        {
            mov edx, descriptor
            mov eax, button
            call set_secondary_image_fn
        }
    }
    else
    {
        __asm
        {
            mov dx, 3
            mov eax, button
            call set_state_count_fn
        }

        for (state_index = 0; state_index < 3; ++state_index)
        {
            descriptor = (uintptr_t)&g_status_timer_button_descriptors[state_index][0];
            __asm
            {
                mov ecx, descriptor
                mov dx, state_index
                mov eax, button
                call set_state_image_fn
            }
        }

        *(uint32_t*)(button + 0x60) = 0;
        *(uintptr_t*)(button + 0xBC) = using_bottom_button_layer != 0 ? bottom_button_owner : parent_widget;
        *(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_status_timer_button_click_handler;
        *(uintptr_t*)(button + 0xEC) = using_bottom_button_layer != 0 ? bottom_button_owner : parent_widget;
        *(uintptr_t*)(button + 0xE8) = (uintptr_t)arcane_status_timer_button_noop_handler;
        *(uintptr_t*)(button + 0xF4) = using_bottom_button_layer != 0 ? bottom_button_owner : parent_widget;
        *(uintptr_t*)(button + 0xF0) = (uintptr_t)arcane_status_timer_button_noop_handler;
    }

    arcane_native_set_widget_visible(set_visible_fn, button, button_visible);

    g_status_timer_button = button;
    g_status_timer_button_root = parent_widget;
    g_status_timer_battle_pass_button = battle_pass_button;
    return button;
}

__declspec(dllexport) int arcane_set_status_timer_button_creation_enabled(int enabled)
{
    uintptr_t exe_base;

    __try
    {
        g_status_timer_button_creation_enabled = enabled != 0 ? 1 : 0;
        if (g_status_timer_button_creation_enabled != 0)
        {
            return 1;
        }

        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_status_timer_button == 0)
        {
            return 1;
        }

        (void)arcane_status_timer_hide_cached_button(exe_base);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_set_status_timer_button_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t button;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_status_timer_button == 0)
        {
            return 0;
        }
        if (!arcane_status_timer_cached_button_is_live(exe_base))
        {
            arcane_status_timer_clear_button_cache();
            return 0;
        }
        button = g_status_timer_button;
        arcane_native_set_widget_visible(
            exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA,
            button,
            visible != 0 ? 1 : 0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_status_timer_clear_button_cache();
        return 0;
    }
}

__declspec(dllexport) int arcane_try_create_status_timer_button_from_live_ui(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t battle_pass_button;

    __try
    {
        if (g_status_timer_button_creation_enabled == 0)
        {
            return 0;
        }

        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }

        if (arcane_status_timer_cached_button_is_live(exe_base))
        {
            return 1;
        }
        arcane_status_timer_clear_button_cache();

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }

        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, 0);
        if (battle_pass_button == 0)
        {
            return 0;
        }

        return arcane_create_status_timer_button(root_widget, 0, battle_pass_button) != 0 ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_try_sync_status_timer_button_bounds(void)
{
    uintptr_t exe_base;
    uintptr_t root_widget;
    uintptr_t parent_widget;
    uintptr_t shortcut_widget;
    uintptr_t battle_pass_button;
    uintptr_t button;
    uint32_t rect[2];
    int32_t button_size;
    int32_t button_visible;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_status_timer_button == 0)
        {
            return 0;
        }
        if (!arcane_status_timer_cached_button_is_live(exe_base))
        {
            arcane_status_timer_clear_button_cache();
            return 0;
        }
        button = g_status_timer_button;
        if (g_status_timer_button_creation_enabled == 0)
        {
            (void)arcane_status_timer_hide_cached_button(exe_base);
            return 0;
        }

        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0)
        {
            return 0;
        }

        battle_pass_button = arcane_community_quest_live_battle_pass_button(exe_base, g_status_timer_button_root);
        if (battle_pass_button == 0)
        {
            (void)arcane_status_timer_hide_cached_button(exe_base);
            return 0;
        }

        parent_widget = arcane_community_quest_shortcut_button_parent_widget(exe_base, root_widget, battle_pass_button);
        if (parent_widget == 0)
        {
            return 0;
        }
        if (parent_widget != g_status_timer_button_root)
        {
            (void)arcane_status_timer_hide_cached_button(exe_base);
            arcane_status_timer_clear_button_cache();
            return arcane_create_status_timer_button(root_widget, parent_widget, battle_pass_button) != 0 ? 1 : 0;
        }

        button_visible = arcane_community_quest_button_should_be_visible(exe_base, battle_pass_button);
        if (button_visible == 0)
        {
            (void)arcane_status_timer_hide_cached_button(exe_base);
            return 1;
        }

        shortcut_widget = arcane_community_quest_live_shortcut_widget(exe_base);
        button_size = shortcut_widget != 0 && parent_widget == shortcut_widget
            ? ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SIZE
            : ARCANE_COMMUNITY_QUEST_BUTTON_SIZE;
        if (!arcane_status_timer_calculate_button_rect(
                parent_widget,
                battle_pass_button,
                rect,
                button_size))
        {
            (void)arcane_status_timer_hide_cached_button(exe_base);
            return 0;
        }
        arcane_community_quest_expand_parent_for_child_rect(parent_widget, rect);

        if (*(uint32_t*)(button + 0x10) == rect[0] &&
            *(uint32_t*)(button + 0x14) == rect[1])
        {
            arcane_native_set_widget_visible(
                exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA,
                button,
                (uint8_t)button_visible);
            return 1;
        }

        arcane_community_quest_set_bounds(
            button,
            (int16_t)(rect[0] & 0xFFFFu),
            (int16_t)(rect[0] >> 16),
            (int16_t)(rect[1] & 0xFFFFu),
            (int16_t)(rect[1] >> 16));

        arcane_native_set_widget_visible(
            exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA,
            button,
            (uint8_t)button_visible);

        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_status_timer_clear_button_cache();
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
        arcane_create_status_timer_button(root_widget, parent_widget, battle_pass_button);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_community_quest_button_create_from_battle_pass(
    uintptr_t battle_pass_button)
{
    uintptr_t exe_base;
    uintptr_t parent_widget;
    uintptr_t root_widget;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || !arcane_widget_pointer_looks_valid(exe_base, battle_pass_button))
        {
            return;
        }

        parent_widget = *(uintptr_t*)(battle_pass_button + 0x08);
        if (!arcane_widget_pointer_looks_valid(exe_base, parent_widget))
        {
            parent_widget = 0;
        }
        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0 && arcane_widget_pointer_looks_valid(exe_base, parent_widget))
        {
            root_widget = parent_widget;
        }
        if (root_widget == 0)
        {
            return;
        }

        arcane_create_community_quest_button(root_widget, parent_widget, battle_pass_button);
        arcane_create_status_timer_button(root_widget, parent_widget, battle_pass_button);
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

static void __stdcall arcane_dispatch_status_timer_button_clicked(void)
{
    __try
    {
        arcane_status_timer_native_button_clicked();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_specialist_build_set_button_clicked(
    uint32_t set_index,
    uintptr_t selector_context)
{
    ArcaneSpecialistBuildSetSelector* selector;

    __try
    {
        selector = arcane_specialist_build_set_selector_from_context(selector_context);
        if (selector == NULL || selector->transport_id == 0 ||
            !arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window)) ||
            !arcane_specialist_build_set_window_is_recently_drawn(selector))
        {
            return;
        }

        arcane_specialist_build_set_native_button_clicked(
            set_index == 2 ? 2 : 1,
            selector->transport_id);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_capture_sl_info_update_identity(uintptr_t widget)
{
    uintptr_t vtable;

    g_sl_info_update_identity_valid = 0;
    g_sl_info_update_widget_vtable = 0;

    __try
    {
        if (widget == 0 ||
            !arcane_native_pointer_is_writable_object(
                widget,
                ARCANE_SLINFO_TRANSPORT_ID_OFFSET + sizeof(uint32_t)))
        {
            return;
        }

        vtable = *(uintptr_t*)widget;
        if (!arcane_sl_info_window_matches_vtable(widget, vtable))
        {
            return;
        }

        g_sl_info_update_widget_vtable = vtable;
        g_sl_info_update_identity_valid = 1;
        if (g_sl_info_window_vtable == 0)
        {
            g_sl_info_window_vtable = vtable;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_sl_info_update_identity_valid = 0;
        g_sl_info_update_widget_vtable = 0;
    }
}

static uint8_t arcane_sl_info_update_widget_is_live(uintptr_t widget)
{
    if (g_sl_info_update_identity_valid == 0 || g_sl_info_update_widget_vtable == 0)
    {
        return 0;
    }

    return arcane_sl_info_window_matches_vtable(widget, g_sl_info_update_widget_vtable);
}

static void __stdcall arcane_clear_sl_info_update_identity(void)
{
    g_sl_info_update_identity_valid = 0;
    g_sl_info_update_widget_vtable = 0;
}

static void __stdcall arcane_capture_sl_info_update_rect(uintptr_t widget)
{
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int32_t width;
    int32_t height;

    g_sl_info_update_restore_rect = 0;
    __try
    {
        if (widget == 0 || !arcane_native_pointer_is_writable_object(widget, 0x18))
        {
            return;
        }

        if (!arcane_community_quest_read_widget_local_rect(widget, &left, &top, &right, &bottom))
        {
            return;
        }

        width = right - left;
        height = bottom - top;
        if (width < ARCANE_SLINFO_MIN_WINDOW_WIDTH || height < ARCANE_SLINFO_MIN_WINDOW_HEIGHT ||
            width > 1000 || height > 1000)
        {
            return;
        }

        g_sl_info_update_rect_left = (int16_t)left;
        g_sl_info_update_rect_top = (int16_t)top;
        g_sl_info_update_rect_right = (int16_t)right;
        g_sl_info_update_rect_bottom = (int16_t)bottom;
        g_sl_info_update_restore_rect = 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_sl_info_update_restore_rect = 0;
    }
}

static void __stdcall arcane_restore_sl_info_update_rect(uintptr_t widget)
{
    __try
    {
        if (g_sl_info_update_restore_rect == 0 || widget == 0 ||
            !arcane_sl_info_update_widget_is_live(widget) ||
            !arcane_native_pointer_is_writable_object(widget, 0x18))
        {
            return;
        }

        arcane_community_quest_set_bounds(
            widget,
            g_sl_info_update_rect_left,
            g_sl_info_update_rect_top,
            g_sl_info_update_rect_right,
            g_sl_info_update_rect_bottom);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }

    g_sl_info_update_restore_rect = 0;
}

static uint16_t arcane_sl_info_stock_page_child_offset(uint32_t index)
{
    if (index < ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_COUNT)
    {
        return (uint16_t)(ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_FIRST_OFFSET + index * 4u);
    }

    index -= ARCANE_SLINFO_STOCK_PAGE_ROOT_CHILD_COUNT;
    return (uint16_t)(ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_FIRST_OFFSET + index * 4u);
}

static uint8_t arcane_capture_sl_info_page_child_state(
    uintptr_t exe_base,
    uintptr_t widget,
    uint16_t offset,
    ArcaneSlInfoPageChildState* state)
{
    uintptr_t child;

    if (state == NULL)
    {
        return 0;
    }

    state->offset = offset;
    state->captured = 0;
    state->visible = 0;
    state->interactive = 0;

    if (exe_base == 0 || widget == 0 ||
        !arcane_native_pointer_is_writable_object(widget, (size_t)offset + sizeof(uintptr_t)))
    {
        return 0;
    }

    child = *(uintptr_t*)(widget + offset);
    if (!arcane_widget_pointer_looks_valid(exe_base, child) ||
        !arcane_native_pointer_is_writable_object(child, 0x1A))
    {
        return 0;
    }

    state->visible = *(uint8_t*)(child + 0x18) != 0 ? 1 : 0;
    state->interactive = *(uint8_t*)(child + 0x19) != 0 ? 1 : 0;
    state->captured = 1;
    return 1;
}

static void arcane_refresh_sl_info_point_page(uintptr_t widget)
{
    uintptr_t exe_base;
    uintptr_t refresh_fn;

    exe_base = arcane_main_module_base();
    if (exe_base == 0 || widget == 0 ||
        !arcane_native_pointer_is_writable_object(widget, ARCANE_SLINFO_TRANSPORT_ID_OFFSET + sizeof(uint32_t)))
    {
        return;
    }

    refresh_fn = exe_base + ARCANE_SLINFO_POINT_PAGE_REFRESH_RVA;
    if (!arcane_native_pointer_is_executable(refresh_fn))
    {
        return;
    }

    __asm
    {
        mov eax, widget
        call refresh_fn
    }
}

static void __stdcall arcane_capture_sl_info_update_stock_page_state(uintptr_t widget)
{
    uintptr_t exe_base;
    uint32_t index;
    uint32_t transport_id;
    uint8_t captured_any;

    g_sl_info_update_restore_stock_page_state = 0;
    g_sl_info_update_stock_point_page_visible = 0;
    g_sl_info_update_stock_page_transport_id = 0;
    memset(
        g_sl_info_update_stock_page_children,
        0,
        sizeof(g_sl_info_update_stock_page_children));

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || widget == 0 ||
            !arcane_native_pointer_is_writable_object(
                widget,
                ARCANE_SLINFO_TRANSPORT_ID_OFFSET + sizeof(uint32_t)))
        {
            return;
        }

        transport_id = *(uint32_t*)(widget + ARCANE_SLINFO_TRANSPORT_ID_OFFSET);
        if (transport_id == 0)
        {
            return;
        }

        captured_any = 0;
        for (index = 0; index < ARCANE_SLINFO_POINT_PAGE_CHILD_COUNT; ++index)
        {
            uint16_t offset;
            ArcaneSlInfoPageChildState* state;

            offset = arcane_sl_info_stock_page_child_offset(index);
            state = &g_sl_info_update_stock_page_children[index];
            if (arcane_capture_sl_info_page_child_state(exe_base, widget, offset, state))
            {
                captured_any = 1;
                if (offset == ARCANE_SLINFO_STOCK_PAGE_PANEL_CHILD_FIRST_OFFSET &&
                    state->visible != 0)
                {
                    g_sl_info_update_stock_point_page_visible = 1;
                }
            }
        }

        if (captured_any == 0)
        {
            return;
        }

        g_sl_info_update_stock_page_transport_id = transport_id;
        g_sl_info_update_restore_stock_page_state = 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_sl_info_update_restore_stock_page_state = 0;
        g_sl_info_update_stock_point_page_visible = 0;
        g_sl_info_update_stock_page_transport_id = 0;
    }
}

static void __stdcall arcane_restore_sl_info_update_stock_page_state(uintptr_t widget)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t index;
    uint32_t widget_transport_id;
    uint8_t restore_stock_page_state;
    uint8_t point_page_visible;
    uint64_t page_transport_id;

    restore_stock_page_state = g_sl_info_update_restore_stock_page_state;
    point_page_visible = g_sl_info_update_stock_point_page_visible;
    page_transport_id = g_sl_info_update_stock_page_transport_id;
    g_sl_info_update_restore_stock_page_state = 0;
    g_sl_info_update_stock_point_page_visible = 0;
    g_sl_info_update_stock_page_transport_id = 0;

    __try
    {
        exe_base = arcane_main_module_base();
        if (restore_stock_page_state == 0 || exe_base == 0 || widget == 0 ||
            !arcane_sl_info_update_widget_is_live(widget) ||
            !arcane_native_pointer_is_writable_object(
                widget,
                ARCANE_SLINFO_TRANSPORT_ID_OFFSET + sizeof(uint32_t)))
        {
            return;
        }

        widget_transport_id = *(uint32_t*)(widget + ARCANE_SLINFO_TRANSPORT_ID_OFFSET);
        if (widget_transport_id == 0 || page_transport_id != (uint64_t)widget_transport_id)
        {
            return;
        }

        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        for (index = 0; index < ARCANE_SLINFO_POINT_PAGE_CHILD_COUNT; ++index)
        {
            uintptr_t child;
            ArcaneSlInfoPageChildState* state;

            state = &g_sl_info_update_stock_page_children[index];
            if (state->captured == 0 ||
                !arcane_native_pointer_is_writable_object(
                    widget,
                    (size_t)state->offset + sizeof(uintptr_t)))
            {
                continue;
            }

            child = *(uintptr_t*)(widget + state->offset);
            if (!arcane_widget_pointer_looks_valid(exe_base, child) ||
                !arcane_native_pointer_is_writable_object(child, 0x1A))
            {
                continue;
            }

            arcane_native_set_widget_visible(set_visible_fn, child, state->visible);
            arcane_native_set_widget_interactive(child, state->interactive);
        }

        if (point_page_visible != 0)
        {
            arcane_refresh_sl_info_point_page(widget);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_capture_sl_info_update_page_state(uintptr_t widget)
{
    ArcaneSpecialistBuildSetSelector* selector;

    g_sl_info_update_restore_page_state = 0;
    __try
    {
        selector = arcane_specialist_build_set_selector_for_existing_window(widget);
        if (selector == NULL || selector->transport_id == 0 ||
            (selector->active != 1 && selector->active != 2))
        {
            return;
        }

        g_sl_info_update_page_transport_id = selector->transport_id;
        g_sl_info_update_page_active = selector->active;
        g_sl_info_update_page_second_unlocked = selector->second_unlocked != 0 ? 1 : 0;
        g_sl_info_update_restore_page_state = 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_sl_info_update_restore_page_state = 0;
    }
}

static void __stdcall arcane_restore_sl_info_update_page_state(uintptr_t widget)
{
    ArcaneSpecialistBuildSetSelector* selector;
    uint32_t widget_transport_id;
    uint8_t restore_page_state;
    uint64_t page_transport_id;
    uint32_t page_active;
    uint8_t page_second_unlocked;

    restore_page_state = g_sl_info_update_restore_page_state;
    page_transport_id = g_sl_info_update_page_transport_id;
    page_active = g_sl_info_update_page_active;
    page_second_unlocked = g_sl_info_update_page_second_unlocked;
    g_sl_info_update_restore_page_state = 0;
    __try
    {
        if (restore_page_state == 0 || widget == 0 ||
            !arcane_sl_info_update_widget_is_live(widget) ||
            !arcane_native_pointer_is_writable_object(
                widget,
                ARCANE_SLINFO_TRANSPORT_ID_OFFSET + sizeof(uint32_t)))
        {
            return;
        }

        widget_transport_id = *(uint32_t*)(widget + ARCANE_SLINFO_TRANSPORT_ID_OFFSET);
        if (widget_transport_id == 0 || page_transport_id != (uint64_t)widget_transport_id)
        {
            return;
        }

        selector = arcane_specialist_build_set_selector_for_existing_window(widget);
        if (selector == NULL || selector->transport_id != page_transport_id)
        {
            return;
        }

        selector->active = page_active == 2 ? 2 : 1;
        selector->second_unlocked = page_second_unlocked != 0 ? 1 : 0;
        arcane_specialist_build_set_update_visual_state(selector);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_sl_info_updated(uintptr_t widget)
{
    __try
    {
        if (!arcane_sl_info_update_widget_is_live(widget))
        {
            return;
        }

        arcane_sync_specialist_build_set_selector(widget);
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

static void __stdcall arcane_dispatch_sl_info_visibility_changed(uintptr_t widget, uint32_t visible)
{
    ArcaneSpecialistBuildSetSelector* selector;

    __try
    {
        if (widget == 0 || visible != 0)
        {
            return;
        }

        selector = arcane_specialist_build_set_selector_for_existing_window(widget);
        if (selector == NULL)
        {
            return;
        }

        selector->last_draw_tick_ms = 0;
        arcane_specialist_build_set_drop_selector(selector);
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

static void __stdcall arcane_dispatch_status_timer_window_closed(void)
{
    __try
    {
        arcane_status_timer_native_window_closed();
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

static void __stdcall arcane_dispatch_raid_box_drop_window_closed(void)
{
    __try
    {
        arcane_raid_box_drop_native_window_closed();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_title_favorite_clicked(void)
{
    __try
    {
        (void)arcane_title_favorite_handle_click(
            g_title_favorite_click_parent,
            g_title_favorite_click_button);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __cdecl arcane_dispatch_title_window_refreshing(void* widget)
{
    __try
    {
        (void)arcane_title_favorite_apply_favorite_order((uintptr_t)widget);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_title_window_refreshed(void)
{
    __try
    {
        (void)arcane_sync_title_favorite_controls();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_gold_eater_spin_clicked(void)
{
    __try
    {
        if (g_gold_eater_action_mode == ARCANE_GOLD_EATER_ACTION_MODE_SPINNING)
        {
            return;
        }
        arcane_gold_eater_native_spin_clicked();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_reputation_icon_draw(
    uint32_t layout_pointer,
    uint32_t player_object,
    uint32_t renderer_slot_offset)
{
    __try
    {
        arcane_draw_extra_left_reputation_icon(layout_pointer, player_object, renderer_slot_offset);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __stdcall arcane_dispatch_role_icon_draw(
    uint32_t layout_pointer,
    uint32_t player_object)
{
    __try
    {
        arcane_draw_extra_left_role_icon(layout_pointer, player_object);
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

static void __cdecl arcane_dispatch_title_window_created(void* widget)
{
    __try
    {
        arcane_title_favorite_note_candidate((uintptr_t)widget);
        (void)arcane_title_favorite_try_attach_pending();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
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

static int __cdecl arcane_dispatch_wing_override(void* wing, void* owner)
{
    return arcane_resolve_wing_override(wing, owner);
}

static int __cdecl arcane_dispatch_wing_pre_override(void* wing, void* owner, int style_id, int level)
{
    return arcane_resolve_wing_pre_override(wing, owner, style_id, level);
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

        inc ebx
        cmp ebx, 9
        jne continue_loop
        jmp dword ptr [g_battle_pass_row_render_loop_exit]

    continue_loop:
        jmp dword ptr [g_battle_pass_row_render_loop_continue]
    }
}

__declspec(naked) void arcane_community_quest_button_create_hook(void)
{
    __asm
    {
        mov dl, 1
        mov eax, ebx
        call dword ptr [g_community_quest_button_visible_call]

        pushad
        pushfd

        push ebx
        call arcane_dispatch_community_quest_button_create_from_battle_pass

        popfd
        popad
        jmp dword ptr [g_community_quest_button_create_jump_back]
    }
}

__declspec(naked) void arcane_community_quest_shortcut_draw_hook(void)
{
    __asm
    {
        push eax
        call dword ptr [g_community_quest_shortcut_draw_original]
        pop eax

        pushad
        pushfd
        push eax
        call arcane_dispatch_community_quest_shortcut_draw
        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_sl_info_draw_hook(void)
{
    __asm
    {
        push eax
        call dword ptr [g_sl_info_draw_original]
        pop eax

        pushad
        pushfd
        push eax
        call arcane_dispatch_sl_info_draw
        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_sl_info_visibility_hook(void)
{
    __asm
    {
        push ebx
        push esi
        mov ebx, edx
        mov esi, eax

        mov edx, ebx
        mov eax, esi
        call dword ptr [g_sl_info_visibility_set_visible_fn]

        test bl, bl
        jnz visibility_done
        mov eax, dword ptr [esi + 0xC0]
        test eax, eax
        jz visibility_done
        call dword ptr [g_sl_info_visibility_clear_capture_fn]
        xor edx, edx
        mov eax, dword ptr [esi + 0xC0]
        call dword ptr [g_sl_info_visibility_set_visible_fn]
        xor edx, edx
        mov eax, dword ptr [esi + 0xC0]
        call dword ptr [g_sl_info_visibility_set_active_control_fn]

    visibility_done:
        pushad
        pushfd
        push ebx
        push esi
        call arcane_dispatch_sl_info_visibility_changed
        popfd
        popad
        pop esi
        pop ebx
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

__declspec(naked) void arcane_community_quest_button_noop_handler(void)
{
    __asm
    {
        ret
    }
}

__declspec(naked) void arcane_status_timer_button_click_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_status_timer_button_clicked
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_status_timer_button_noop_handler(void)
{
    __asm
    {
        ret
    }
}

__declspec(naked) void arcane_specialist_build_set_button_one_click_handler(void)
{
    __asm
    {
        mov g_specialist_build_set_click_context, eax
        pushad
        pushfd
        push dword ptr [g_specialist_build_set_click_context]
        push 1
        call arcane_dispatch_specialist_build_set_button_clicked
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_specialist_build_set_button_two_click_handler(void)
{
    __asm
    {
        mov g_specialist_build_set_click_context, eax
        pushad
        pushfd
        push dword ptr [g_specialist_build_set_click_context]
        push 2
        call arcane_dispatch_specialist_build_set_button_clicked
        popfd
        popad
        mov eax, 1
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

__declspec(naked) void arcane_status_timer_window_close_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_status_timer_window_closed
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

__declspec(naked) void arcane_raid_box_drop_window_close_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_raid_box_drop_window_closed
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_gold_eater_spin_button_click_handler(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_dispatch_gold_eater_spin_clicked
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_title_favorite_button_click_handler(void)
{
    __asm
    {
        mov dword ptr [g_title_favorite_click_parent_lease], eax
        mov dword ptr [g_title_favorite_click_button_lease], edx

        pushad
        pushfd
        call arcane_dispatch_title_favorite_clicked
        popfd
        popad
        mov eax, 1
        ret
    }
}

__declspec(naked) void arcane_minimap_selector_refresh_call_hook(void)
{
    __asm
    {
        mov dword ptr [g_minimap_selector_refresh_widget_lease], eax
        call dword ptr [g_minimap_selector_refresh_original]

        pushad
        pushfd

        mov eax, dword ptr [g_minimap_selector_refresh_widget_lease]
        push eax
        call arcane_sync_minimap_selector_layout
        add esp, 4

        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_companion_partner_position_call_hook(void)
{
    __asm
    {
        call dword ptr [g_companion_partner_position_original]

        pushad
        pushfd
        call arcane_sync_companion_skill_bar_layout_now
        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_companion_pet_position_call_hook(void)
{
    __asm
    {
        call dword ptr [g_companion_pet_position_original]

        pushad
        pushfd
        call arcane_sync_companion_skill_bar_layout_now
        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_gold_eater_npc_interaction_gate_hook(void)
{
    __asm
    {
        pushad
        pushfd

        call arcane_gold_eater_native_window_is_visible
        mov g_gold_eater_npc_interaction_blocked, al

        popfd
        popad

        cmp byte ptr [g_gold_eater_npc_interaction_blocked], 0
        jne blocked

        push ebx
        push esi
        push edi
        push ebp
        mov esi, edx
        mov ebp, eax
        jmp dword ptr [g_gold_eater_npc_interaction_continue]

    blocked:
        xor eax, eax
        ret
    }
}

__declspec(naked) void arcane_family_reward_fxp_active_state_hook(void)
{
    __asm
    {
        cmp dword ptr [edi], 0x261D
        jne stock_path

        mov ax, 3
        sub ax, 1
        jmp dword ptr [g_family_reward_fxp_status_continue]

    stock_path:
        mov ax, word ptr [edi + 0x04]
        sub ax, 1
        jmp dword ptr [g_family_reward_fxp_status_continue]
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
        mov edx, [esp + 0x18]
        mov eax, [esp + 0x0c]
        push 8
        push edx
        push eax
        call arcane_dispatch_reputation_icon_draw
        ret
    }
}

__declspec(naked) void arcane_player_reputation_icon_draw_slot0_hook(void)
{
    __asm
    {
        mov edx, [esp + 0x18]
        mov eax, [esp + 0x0c]
        push 0
        push edx
        push eax
        call arcane_dispatch_reputation_icon_draw
        ret
    }
}

__declspec(naked) void arcane_player_reputation_icon_draw_slot4_hook(void)
{
    __asm
    {
        mov edx, [esp + 0x18]
        mov eax, [esp + 0x0c]
        push 4
        push edx
        push eax
        call arcane_dispatch_reputation_icon_draw
        ret
    }
}

__declspec(naked) void arcane_player_role_icon_draw_hook(void)
{
    __asm
    {
        mov edx, [esp + 0x18]
        mov eax, [esp + 0x0c]
        push edx
        push eax
        call arcane_dispatch_role_icon_draw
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

__declspec(naked) void arcane_space_target_candidate_filter_hook(void)
{
    __asm
    {
        push ebp
        mov ebp, esp
        push ebx
        push esi

        mov esi, eax
        mov eax, 1
        mov edx, dword ptr [ebp + 8]
        mov ecx, dword ptr [edx - 4]
        test ecx, ecx
        jl arcane_space_target_candidate_reject

        inc ecx
        mov edx, dword ptr [edx - 8]
        mov bl, byte ptr [esi + 4]

    arcane_space_target_candidate_scan:
        cmp bl, byte ptr [edx]
        je arcane_space_target_candidate_type_match
        inc edx
        dec ecx
        jnz arcane_space_target_candidate_scan

    arcane_space_target_candidate_reject:
        xor eax, eax
        jmp arcane_space_target_candidate_done

    arcane_space_target_candidate_type_match:
        mov eax, dword ptr [esi + 8]
        push eax
        movzx eax, bl
        push eax
        call arcane_is_space_target_entity_blocked
        add esp, 8
        test eax, eax
        jz arcane_space_target_candidate_accept
        xor eax, eax
        jmp arcane_space_target_candidate_done

    arcane_space_target_candidate_accept:
        mov eax, 1

    arcane_space_target_candidate_done:
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

__declspec(naked) void arcane_target_apply_block_hook(void)
{
    __asm
    {
        push eax
        push ecx
        push edx

        cmp byte ptr [esp + 0x18], 0
        jz arcane_target_apply_allow_target
        test edx, edx
        jz arcane_target_apply_allow_target

        mov edx, dword ptr [esp]
        pushad
        mov eax, dword ptr [edx + 8]      ; entity id
        push eax
        movzx eax, byte ptr [edx + 4]     ; visual type
        push eax
        call arcane_on_target_apply
        add esp, 8
        popad

    arcane_target_apply_allow_target:
        pop edx
        pop ecx
        pop eax
        push ebp
        mov ebp, esp
        add esp, -0x4C
        jmp dword ptr [g_target_apply_continue]
    }
}

__declspec(naked) void arcane_hit_visual_update_guard_hook(void)
{
    __asm
    {
        push eax
        push edx
        push ecx
        push dword ptr [esp + 8]
        call arcane_hit_visual_update_should_drop
        add esp, 4
        pop ecx
        pop edx
        test eax, eax
        pop eax
        jnz arcane_hit_visual_update_drop

        push ebx
        push esi
        push edi
        add esp, -8
        jmp dword ptr [g_hit_visual_update_continue]

    arcane_hit_visual_update_drop:
        xor eax, eax
        ret
    }
}

__declspec(naked) void arcane_hit_visual_aux_guard_hook(void)
{
    __asm
    {
        pushad
        push 0
        push esi
        call arcane_hit_visual_aux_branch_decision
        add esp, 8
        mov dword ptr [esp + 20], eax
        popad

        cmp edx, ARCANE_HIT_AUX_POSITIVE
        je arcane_hit_visual_aux_positive
        cmp edx, ARCANE_HIT_AUX_NONPOSITIVE
        je arcane_hit_visual_aux_nonpositive

        pushad
        push ebx
        call arcane_hit_visual_update_mark_dropped
        add esp, 4
        popad
        jmp dword ptr [g_hit_visual_aux_invalid_continue]

    arcane_hit_visual_aux_positive:
        jmp dword ptr [g_hit_visual_aux_positive_continue]

    arcane_hit_visual_aux_nonpositive:
        jmp dword ptr [g_hit_visual_aux_nonpositive_continue]
    }
}

__declspec(naked) void arcane_hit_visual_callback_kind4_guard_hook(void)
{
    __asm
    {
        pushad
        push 0
        push eax
        push esi
        push ebx
        call arcane_hit_visual_call_entity_callback_guarded
        add esp, 16
        mov dword ptr [esp + 20], eax
        popad
        test edx, edx
        jz arcane_hit_visual_callback_kind4_invalid
        jmp dword ptr [g_hit_visual_callback_kind4_valid_continue]

    arcane_hit_visual_callback_kind4_invalid:
        jmp dword ptr [g_hit_visual_callback_kind4_invalid_continue]
    }
}

__declspec(naked) void arcane_hit_visual_callback_default_guard_hook(void)
{
    __asm
    {
        pushad
        push 0
        push eax
        push esi
        push ebx
        call arcane_hit_visual_call_entity_callback_guarded
        add esp, 16
        popad
        jmp dword ptr [g_hit_visual_callback_default_continue]
    }
}

__declspec(naked) void arcane_stale_target_status_guard_hook(void)
{
    __asm
    {
        pushad
        push 1
        push edx
        call arcane_stale_target_entity_is_live
        add esp, 8
        mov dword ptr [esp + 24], eax
        popad
        test ecx, ecx
        jz arcane_stale_target_status_invalid

        push ebx
        push esi
        push edi
        mov edi, edx
        mov esi, eax
        xor ebx, ebx
        jmp dword ptr [g_stale_target_status_valid_continue]

    arcane_stale_target_status_invalid:
        xor eax, eax
        ret
    }
}

__declspec(naked) void arcane_native_ui_member_refresh_guard_hook(void)
{
    __asm
    {
        pushad
        sub esp, 4
        lea eax, [esp]
        push eax
        push esi
        call arcane_native_ui_member_refresh_value
        add esp, 8
        mov edx, dword ptr [esp]
        add esp, 4
        mov dword ptr [esp + 28], edx
        mov dword ptr [esp + 24], eax
        popad
        test ecx, ecx
        jz arcane_native_ui_member_refresh_skip

        lea edx, [ebp - 8]
        jmp dword ptr [g_native_ui_member_refresh_valid_continue]

    arcane_native_ui_member_refresh_skip:
        jmp dword ptr [g_native_ui_member_refresh_skip_continue]
    }
}

__declspec(naked) void arcane_world_player_update_guard_hook(void)
{
    __asm
    {
        pushad
        mov eax, dword ptr [g_world_player_manager_global_address]
        push eax
        call arcane_world_player_is_live
        add esp, 4
        mov dword ptr [esp + 24], eax
        popad
        test ecx, ecx
        jz arcane_world_player_update_skip
        jmp dword ptr [g_world_player_update_valid_continue]

    arcane_world_player_update_skip:
        jmp dword ptr [g_world_player_update_skip_continue]
    }
}

__declspec(naked) void arcane_missing_glyph_guard_hook(void)
{
    __asm
    {
        pushad
        sub esp, 8
        lea ecx, [esp]
        lea edx, [esp + 4]
        push edx
        push ecx
        mov edx, dword ptr [g_missing_glyph_font_global_address]
        push edx
        push eax
        call arcane_missing_glyph_registers
        add esp, 16
        mov edx, dword ptr [esp]
        mov ebx, dword ptr [esp + 4]
        add esp, 8
        mov dword ptr [esp], edx
        mov dword ptr [esp + 28], ebx
        mov dword ptr [esp + 24], eax
        popad
        test ecx, ecx
        jz arcane_missing_glyph_skip
        jmp dword ptr [g_missing_glyph_valid_continue]

    arcane_missing_glyph_skip:
        jmp dword ptr [g_missing_glyph_skip_continue]
    }
}

static void __stdcall arcane_apply_dragon_fairy_visual(uintptr_t visual)
{
    uint32_t* visual_id;
    uint32_t* main_key;
    uint32_t* scale_bits;
    uint32_t* effect_front;
    uint32_t* effect_back;
    uint32_t* color;

    if (visual == 0)
    {
        return;
    }

    visual_id = (uint32_t*)(visual + 0x78);
    main_key = (uint32_t*)(visual + 0x44);
    scale_bits = (uint32_t*)(visual + 0x48);
    effect_front = (uint32_t*)(visual + 0x4C);
    effect_back = (uint32_t*)(visual + 0x50);
    color = (uint32_t*)(visual + 0x74);

    *visual_id = ARCANE_DRAGON_FAIRY_STOCK_VISUAL_ID;
    *main_key = ARCANE_DRAGON_FAIRY_RENDER_KEY;
    *scale_bits = ARCANE_DRAGON_FAIRY_SCALE_BITS;
    *effect_front = ARCANE_DRAGON_FAIRY_CUSTOM_LIGHT_TEXTURE_KEY;
    *effect_back = ARCANE_DRAGON_FAIRY_CUSTOM_LIGHT_GEOMETRY_KEY;
    *color = 0xFFFFFFFFu;
}

__declspec(naked) void arcane_fairy_visual_setup_call_hook(void)
{
    __asm
    {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        sub esp, 8

        mov dword ptr [ebp - 0x10], eax
        mov eax, dword ptr [ebp + 0x10]
        mov dword ptr [ebp - 0x14], eax

        push dword ptr [ebp + 0x14]
        push dword ptr [ebp + 0x10]
        push dword ptr [ebp + 0x0C]
        push dword ptr [ebp + 0x08]
        mov eax, dword ptr [ebp - 0x10]
        call dword ptr [g_fairy_visual_setup_original]

        cmp dword ptr [ebp - 0x14], ARCANE_DRAGON_FAIRY_CUSTOM_VISUAL_ID
        jne arcane_fairy_visual_setup_done

        mov eax, dword ptr [ebp - 0x10]
        push eax
        call arcane_apply_dragon_fairy_visual

    arcane_fairy_visual_setup_done:
        add esp, 8
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret 0x10
    }
}

// Entry hook on the effect/particle child render dispatcher (FUN_00498c14). On entry EAX is
// the render child; child+0x10 is the NStge geometry key and child+0x05 is the blend-mode
// selector. The stock fire fairy (visual 66) that the dragon reuses draws its body with a
// translucent glow blend, so a solid PBR albedo renders as a faint tinted spirit. When the
// child is the custom dragon body (key 0x4FB09103) we force the blend selector to 0x04 -- the
// exact value the solid wing/eagle bodies use, which also routes the caller onto the default
// white color matrix -- so the dragon draws as a solid, full-color model. Scoped by geometry
// key, so the fairy aura and every other effect are untouched. The overwritten prologue bytes
// (55 8B EC 83 C4 B4 = push ebp / mov ebp,esp / add esp,-0x4C) are replicated before jumping
// back, and EAX/EDX/ECX plus the stack argument are preserved for the original function.
__declspec(naked) void arcane_dragon_fairy_solid_render_hook(void)
{
    __asm
    {
        test eax, eax
        jz arcane_dragon_fairy_solid_render_passthrough
        cmp dword ptr [eax + 0x10], 0x4FB09103
        jne arcane_dragon_fairy_solid_render_passthrough
        mov byte ptr [eax + 5], 0x04

    arcane_dragon_fairy_solid_render_passthrough:
        push ebp
        mov ebp, esp
        add esp, -0x4C
        jmp dword ptr [g_dragon_fairy_solid_render_continue]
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

__declspec(naked) void arcane_quickslot_mount_inventory_gate_hook(void)
{
    __asm
    {
        mov eax, dword ptr [ebp - 4]
        mov ax, word ptr [eax + 0x0B6]
        cmp ax, 0x9
        je qset_path
        mov edx, eax
        dec edx
        sub dx, 0x2
        jnc reject_path

    qset_path:
        jmp dword ptr [g_quickslot_mount_inventory_qset_return]

    reject_path:
        jmp dword ptr [g_quickslot_mount_inventory_reject_return]
    }
}

__declspec(naked) void arcane_quickslot_mount_inventory_early_gate_hook(void)
{
    __asm
    {
        mov eax, dword ptr [ebp - 0x8]
        cmp byte ptr [eax + 0x0B4], 0x4
        jne stock_path
        mov eax, dword ptr [ebp - 0x4]
        cmp word ptr [eax + 0x0B6], 0x9
        je qset_path

    stock_path:
        mov eax, dword ptr [ebp - 0x4]
        mov al, byte ptr [eax + 0x0B4]
        and eax, 0x7F
        cmp eax, 0x27
        ja default_path
        jmp dword ptr [g_quickslot_mount_inventory_early_table_continue]

    default_path:
        jmp dword ptr [g_quickslot_mount_inventory_early_default_return]

    qset_path:
        jmp dword ptr [g_quickslot_mount_inventory_early_qset_return]
    }
}

__declspec(naked) void arcane_quickslot_mount_inventory_qset_guard_hook(void)
{
    __asm
    {
        test bl, bl
        jne allow_qset
        cmp byte ptr [esi + 0x1C], 0
        je allow_qset
        cmp word ptr [esi + 0x06], 0x9
        je allow_qset
        jmp dword ptr [g_quickslot_mount_inventory_qset_guard_reject]

    allow_qset:
        jmp dword ptr [g_quickslot_mount_inventory_qset_guard_continue]
    }
}

__declspec(naked) void arcane_sp_perfection_limited_card_accept_hook(void)
{
    __asm
    {
        cmp edx, 0x7537
        jb stock_path
        cmp edx, 0x753E
        jbe accept_path

    stock_path:
        cmp edx, 0x1191
        jmp dword ptr [g_sp_perfection_limited_card_accept_continue]

    accept_path:
        jmp dword ptr [g_sp_perfection_limited_card_accept_accept]
    }
}

__declspec(naked) void arcane_sp_perfection_limited_stone_resolver_hook(void)
{
    __asm
    {
        cmp edx, 0x7537
        je ruby_path
        cmp edx, 0x7538
        je sapphire_path
        cmp edx, 0x7539
        je sapphire_path
        cmp edx, 0x753A
        je obsidian_path
        cmp edx, 0x753B
        je ruby_path
        cmp edx, 0x753C
        je topaz_path
        cmp edx, 0x753D
        je ruby_path
        cmp edx, 0x753E
        je sapphire_path

    stock_path:
        cmp edx, 0x392
        jmp dword ptr [g_sp_perfection_stone_resolver_continue]

    ruby_path:
        mov eax, 0x9D2
        ret

    sapphire_path:
        mov eax, 0x9D3
        ret

    obsidian_path:
        mov eax, 0x9D4
        ret

    topaz_path:
        mov eax, 0x9D5
        ret
    }
}

__declspec(naked) void arcane_client_connection_close_hook(void)
{
    __asm
    {
        pushad
        pushfd
        call arcane_on_client_connection_closing
        popfd
        popad

        push ebx
        mov ebx, eax
        mov byte ptr [ebx + 0x4334], 0
        jmp dword ptr [g_client_connection_close_continue]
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

__declspec(naked) void arcane_title_window_ctor_hook(void)
{
    __asm
    {
        call dword ptr[g_title_window_ctor_original]

        pushad
        pushfd

        push eax
        call arcane_dispatch_title_window_created
        add esp, 4

        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_title_window_refresh_call_hook(void)
{
    __asm
    {
        pushad
        pushfd
        push eax
        call arcane_dispatch_title_window_refreshing
        add esp, 4
        popfd
        popad

        call dword ptr [g_title_window_refresh_original]

        pushad
        pushfd
        call arcane_dispatch_title_window_refreshed
        popfd
        popad
        ret
    }
}

__declspec(naked) void arcane_sl_info_update_call_hook(void)
{
    __asm
    {
        mov dword ptr [g_sl_info_update_widget_lease], eax

        pushad
        pushfd
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_capture_sl_info_update_identity
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_capture_sl_info_update_rect
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_capture_sl_info_update_page_state
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_capture_sl_info_update_stock_page_state
        popfd
        popad

        call dword ptr [g_sl_info_update_original]

        pushad
        pushfd
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_restore_sl_info_update_rect
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_restore_sl_info_update_stock_page_state
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_dispatch_sl_info_updated
        push dword ptr [g_sl_info_update_widget_lease]
        call arcane_restore_sl_info_update_page_state
        call arcane_clear_sl_info_update_identity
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

        push esi
        push ebx
        call arcane_dispatch_wing_override
        add esp, 8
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
        push esi
        push ebx
        call arcane_dispatch_wing_pre_override
        add esp, 16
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

__declspec(naked) void arcane_hook_transaction_test_target(void)
{
    __asm
    {
        ret
    }
}

ArcaneJumpHookHandle* arcane_install_hook_transaction_test_hook(
    void* target,
    uint32_t overwrite_len)
{
    return arcane_install_jump_hook(
        target,
        arcane_hook_transaction_test_target,
        overwrite_len);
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

ArcaneJumpHookHandle* arcane_install_nos0577_packet_send_call_hook(void* target)
{
    int32_t relative_address;
    uintptr_t original;

    if (target == NULL || *(uint8_t*)target != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)target + 1);
    original = (uintptr_t)target + 5 + relative_address;
    if (original == 0)
    {
        return NULL;
    }

    if (g_nos0577_packet_send_original != 0 && g_nos0577_packet_send_original != original)
    {
        return NULL;
    }

    g_nos0577_packet_send_original = original;
    return arcane_install_call_hook(target, arcane_nos0577_packet_send_call_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_community_quest_button_create_hook(void* target)
{
    uint8_t* code;
    int32_t relative_address;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0xB2 || code[1] != 0x01 || code[2] != 0x8B || code[3] != 0xC3 || code[4] != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)(code + 5);
    g_community_quest_button_visible_call = (uintptr_t)target + 9 + relative_address;
    if (g_community_quest_button_visible_call == 0)
    {
        return NULL;
    }

    g_community_quest_button_create_jump_back = (uintptr_t)target + 9;
    return arcane_install_jump_hook(target, arcane_community_quest_button_create_hook, 9);
}

ArcaneJumpHookHandle* arcane_install_gold_eater_npc_interaction_gate_hook(void* target)
{
    uint8_t* code;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0x53 || code[1] != 0x56 || code[2] != 0x57 || code[3] != 0x55 ||
        code[4] != 0x8B || code[5] != 0xF2 || code[6] != 0x8B || code[7] != 0xE8)
    {
        return NULL;
    }

    g_gold_eater_npc_interaction_continue = (uintptr_t)target + 8;
    return arcane_install_jump_hook(target, arcane_gold_eater_npc_interaction_gate_hook, 8);
}

ArcaneJumpHookHandle* arcane_install_family_reward_fxp_active_state_hook(void* target)
{
    uint8_t* code;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0x66 || code[1] != 0x8B || code[2] != 0x47 || code[3] != 0x04 ||
        code[4] != 0x66 || code[5] != 0x83 || code[6] != 0xE8 || code[7] != 0x01)
    {
        return NULL;
    }

    g_family_reward_fxp_status_continue = (uintptr_t)target + 8;
    return arcane_install_jump_hook(target, arcane_family_reward_fxp_active_state_hook, 8);
}

ArcaneJumpHookHandle* arcane_install_minimap_selector_layout_hook(void)
{
    ArcaneJumpHookHandle* handle;
    uintptr_t exe_base;
    void* target;
    int32_t relative_address;
    uintptr_t original;

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return NULL;
    }

    target = (void*)(exe_base + ARCANE_MINIMAP_SELECTOR_REFRESH_CALLSITE_RVA);
    if (*(uint8_t*)target != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)target + 1);
    original = (uintptr_t)target + 5 + relative_address;
    if (original == 0)
    {
        return NULL;
    }

    g_minimap_selector_refresh_original = original;
    handle = arcane_install_call_hook(target, arcane_minimap_selector_refresh_call_hook, 5);
    if (handle != NULL)
    {
        arcane_sync_minimap_selector_layout(arcane_live_minimap_widget(exe_base));
    }
    return handle;
}

static ArcaneJumpHookHandle* arcane_install_companion_skill_bar_position_call_hook(
    void* target,
    const void* hook,
    uintptr_t* original_storage)
{
    uint8_t* code;
    int32_t relative_address;
    uintptr_t original;

    if (target == NULL || hook == NULL || original_storage == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)target + 1);
    original = (uintptr_t)target + 5 + relative_address;
    if (original == 0)
    {
        return NULL;
    }

    if (*original_storage != 0 && *original_storage != original)
    {
        return NULL;
    }

    *original_storage = original;
    return arcane_install_call_hook(target, hook, 5);
}

ArcaneJumpHookHandle* arcane_install_companion_partner_skill_bar_layout_hook(void* target)
{
    return arcane_install_companion_skill_bar_position_call_hook(
        target,
        arcane_companion_partner_position_call_hook,
        &g_companion_partner_position_original);
}

ArcaneJumpHookHandle* arcane_install_companion_pet_skill_bar_layout_hook(void* target)
{
    return arcane_install_companion_skill_bar_position_call_hook(
        target,
        arcane_companion_pet_position_call_hook,
        &g_companion_pet_position_original);
}

ArcaneJumpHookHandle* arcane_install_battle_pass_row_render_tail_hook(void* target)
{
    uint8_t* code;
    int32_t relative_address;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0x43 || code[1] != 0x83 || code[2] != 0xFB || code[3] != 0x09 ||
        code[4] != 0x0F || code[5] != 0x85)
    {
        return NULL;
    }

    relative_address = *(int32_t*)(code + 6);
    g_battle_pass_row_render_loop_continue = (uintptr_t)target + 10 + relative_address;
    g_battle_pass_row_render_loop_exit = (uintptr_t)target + 10;
    if (g_battle_pass_row_render_loop_continue == 0 || g_battle_pass_row_render_loop_exit == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_battle_pass_row_render_hook, 10);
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

ArcaneJumpHookHandle* arcane_install_space_target_candidate_filter_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x55 ||
        *(uint8_t*)((uint32_t)target + 1) != 0x8B ||
        *(uint8_t*)((uint32_t)target + 2) != 0xEC ||
        *(uint8_t*)((uint32_t)target + 3) != 0x53 ||
        *(uint8_t*)((uint32_t)target + 4) != 0x56)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_space_target_candidate_filter_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_target_apply_block_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x55 ||
        *(uint8_t*)((uint32_t)target + 1) != 0x8B ||
        *(uint8_t*)((uint32_t)target + 2) != 0xEC ||
        *(uint8_t*)((uint32_t)target + 3) != 0x83 ||
        *(uint8_t*)((uint32_t)target + 4) != 0xC4 ||
        *(uint8_t*)((uint32_t)target + 5) != 0xB4)
    {
        return NULL;
    }

    g_target_apply_continue = (uintptr_t)target + 6;
    return arcane_install_jump_hook(target, arcane_target_apply_block_hook, 6);
}

ArcaneJumpHookHandle* arcane_install_hit_visual_update_guard_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x53 ||
        *(uint8_t*)((uint32_t)target + 1) != 0x56 ||
        *(uint8_t*)((uint32_t)target + 2) != 0x57 ||
        *(uint8_t*)((uint32_t)target + 3) != 0x83 ||
        *(uint8_t*)((uint32_t)target + 4) != 0xC4 ||
        *(uint8_t*)((uint32_t)target + 5) != 0xF8)
    {
        return NULL;
    }

    g_hit_visual_update_continue = (uintptr_t)target + 6;
    return arcane_install_jump_hook(target, arcane_hit_visual_update_guard_hook, 6);
}

ArcaneJumpHookHandle* arcane_install_hit_visual_aux_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 16u)
    {
        return NULL;
    }

    g_hit_visual_aux_nonpositive_continue = (uintptr_t)target + 0x10u;
    g_hit_visual_aux_invalid_continue = (uintptr_t)target + 0x411u;
    g_hit_visual_aux_positive_continue = (uintptr_t)target + 0x415u;
    return arcane_install_jump_hook(target, arcane_hit_visual_aux_guard_hook, overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_hit_visual_callback_kind4_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 11u)
    {
        return NULL;
    }

    g_hit_visual_callback_kind4_valid_continue = (uintptr_t)target + 0x0Bu;
    g_hit_visual_callback_kind4_invalid_continue = (uintptr_t)target + 0x26Eu;
    return arcane_install_jump_hook(
        target,
        arcane_hit_visual_callback_kind4_guard_hook,
        overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_hit_visual_callback_default_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 11u)
    {
        return NULL;
    }

    g_hit_visual_callback_default_continue = (uintptr_t)target + 0x0Bu;
    return arcane_install_jump_hook(
        target,
        arcane_hit_visual_callback_default_guard_hook,
        overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_stale_target_status_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 9u)
    {
        return NULL;
    }

    g_stale_target_status_valid_continue = (uintptr_t)target + 0x09u;
    return arcane_install_jump_hook(
        target,
        arcane_stale_target_status_guard_hook,
        overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_native_ui_member_refresh_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 12u)
    {
        return NULL;
    }

    g_native_ui_member_refresh_valid_continue = (uintptr_t)target + 0x0Cu;
    g_native_ui_member_refresh_skip_continue = (uintptr_t)target + 0x2Fu;
    return arcane_install_jump_hook(
        target,
        arcane_native_ui_member_refresh_guard_hook,
        overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_world_player_update_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 21u)
    {
        return NULL;
    }

    g_world_player_update_valid_continue = (uintptr_t)target + 0x15u;
    g_world_player_update_skip_continue = (uintptr_t)target + 0x9Eu;
    g_world_player_manager_global_address = (uintptr_t)target + 0x003ADD06u;
    return arcane_install_jump_hook(
        target,
        arcane_world_player_update_guard_hook,
        overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_missing_glyph_guard_hook(
    void* target,
    uint32_t overwrite_len)
{
    if (target == NULL || overwrite_len != 7u)
    {
        return NULL;
    }

    g_missing_glyph_valid_continue = (uintptr_t)target + 0x07u;
    g_missing_glyph_skip_continue = (uintptr_t)target + 0x2A1u;
    g_missing_glyph_font_global_address = (uintptr_t)target + 0x00301036u;
    return arcane_install_jump_hook(
        target,
        arcane_missing_glyph_guard_hook,
        overwrite_len);
}

ArcaneJumpHookHandle* arcane_install_fairy_visual_setup_hook(void* target)
{
    uint8_t* code;
    int32_t relative_address;
    uintptr_t original;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)(code + 1);
    original = (uintptr_t)target + 5 + relative_address;
    if (original == 0)
    {
        return NULL;
    }

    if (g_fairy_visual_setup_original != 0 && g_fairy_visual_setup_original != original)
    {
        return NULL;
    }

    g_fairy_visual_setup_original = original;
    return arcane_install_call_hook(target, arcane_fairy_visual_setup_call_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_dragon_fairy_solid_render_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    // FUN_00498c14 prologue: push ebp / mov ebp,esp / add esp,-0x4C.
    if (*(uint8_t*)((uint32_t)target) != 0x55 ||
        *(uint8_t*)((uint32_t)target + 1) != 0x8B ||
        *(uint8_t*)((uint32_t)target + 2) != 0xEC ||
        *(uint8_t*)((uint32_t)target + 3) != 0x83 ||
        *(uint8_t*)((uint32_t)target + 4) != 0xC4 ||
        *(uint8_t*)((uint32_t)target + 5) != 0xB4)
    {
        return NULL;
    }

    g_dragon_fairy_solid_render_continue = (uintptr_t)target + 6;
    return arcane_install_jump_hook(target, arcane_dragon_fairy_solid_render_hook, 6);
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

ArcaneJumpHookHandle* arcane_install_client_connection_close_hook(void* target)
{
    ArcaneJumpHookHandle* handle;
    uint8_t* code;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0x53 || code[1] != 0x8B || code[2] != 0xD8 ||
        code[3] != 0xC6 || code[4] != 0x83 || code[5] != 0x34 ||
        code[6] != 0x43 || code[7] != 0x00 || code[8] != 0x00 ||
        code[9] != 0x00)
    {
        return NULL;
    }

    if (g_client_connection_close_continue != 0 &&
        g_client_connection_close_continue != (uintptr_t)target + 10)
    {
        return NULL;
    }

    g_client_connection_close_continue = (uintptr_t)target + 10;
    handle = arcane_install_jump_hook(target, arcane_client_connection_close_hook, 10);
    if (handle == NULL)
    {
        g_client_connection_close_continue = 0;
    }
    return handle;
}

ArcaneJumpHookHandle* arcane_install_title_window_ctor_hook(void* target)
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
    g_title_window_ctor_original = (uintptr_t)callsite + 5 + relative_address;
    if (g_title_window_ctor_original == 0)
    {
        return NULL;
    }

    return arcane_install_call_hook(callsite, arcane_title_window_ctor_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_title_window_refresh_hook(void* target)
{
    int32_t relative_address;
    uintptr_t original;

    if (target == NULL || *(uint8_t*)target != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)target + 1);
    original = (uintptr_t)target + 5 + relative_address;
    if (original == 0)
    {
        return NULL;
    }

    if (g_title_window_refresh_original != 0 && g_title_window_refresh_original != original)
    {
        return NULL;
    }

    g_title_window_refresh_original = original;
    return arcane_install_call_hook(target, arcane_title_window_refresh_call_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_sl_info_update_hook(void* target)
{
    int32_t relative_address;
    uintptr_t original;

    if (target == NULL || *(uint8_t*)target != 0xE8)
    {
        return NULL;
    }

    relative_address = *(int32_t*)((uintptr_t)target + 1);
    original = (uintptr_t)target + 5 + relative_address;
    if (original == 0)
    {
        return NULL;
    }

    if (g_sl_info_update_original != 0 && g_sl_info_update_original != original)
    {
        return NULL;
    }

    g_sl_info_update_original = original;
    return arcane_install_call_hook(target, arcane_sl_info_update_call_hook, 5);
}

ArcaneJumpHookHandle* arcane_install_sl_info_visibility_hook(void* target)
{
    uintptr_t exe_base;
    uint8_t* code;

    if (target == NULL)
    {
        return NULL;
    }

    code = (uint8_t*)target;
    if (code[0] != 0x53 || code[1] != 0x56 || code[2] != 0x8B || code[3] != 0xDA ||
        code[4] != 0x8B || code[5] != 0xF0)
    {
        return NULL;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return NULL;
    }

    g_sl_info_visibility_set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    g_sl_info_visibility_clear_capture_fn = exe_base + ARCANE_WIDGET_CLEAR_CAPTURE_RVA;
    g_sl_info_visibility_set_active_control_fn = exe_base + ARCANE_WIDGET_SET_ACTIVE_CONTROL_RVA;
    return arcane_install_jump_hook(target, arcane_sl_info_visibility_hook, 6);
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

ArcaneJumpHookHandle* arcane_install_quickslot_mount_inventory_gate_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x8B ||
        *(uint8_t*)((uint32_t)target + 1) != 0x45 ||
        *(uint8_t*)((uint32_t)target + 2) != 0xFC ||
        *(uint8_t*)((uint32_t)target + 3) != 0x66 ||
        *(uint8_t*)((uint32_t)target + 4) != 0x8B ||
        *(uint8_t*)((uint32_t)target + 5) != 0x80 ||
        *(uint8_t*)((uint32_t)target + 6) != 0xB6 ||
        *(uint8_t*)((uint32_t)target + 7) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 8) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 9) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 10) != 0x8B ||
        *(uint8_t*)((uint32_t)target + 11) != 0xD0 ||
        *(uint8_t*)((uint32_t)target + 12) != 0x4A ||
        *(uint8_t*)((uint32_t)target + 13) != 0x66 ||
        *(uint8_t*)((uint32_t)target + 14) != 0x83 ||
        *(uint8_t*)((uint32_t)target + 15) != 0xEA ||
        *(uint8_t*)((uint32_t)target + 16) != 0x02 ||
        *(uint8_t*)((uint32_t)target + 17) != 0x73 ||
        *(uint8_t*)((uint32_t)target + 18) != 0x25)
    {
        return NULL;
    }

    g_quickslot_mount_inventory_qset_return = (uintptr_t)target + 0x13;
    g_quickslot_mount_inventory_reject_return = (uintptr_t)target + 0x38;

    if (g_quickslot_mount_inventory_qset_return == 0 ||
        g_quickslot_mount_inventory_reject_return == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_quickslot_mount_inventory_gate_hook, 19);
}

ArcaneJumpHookHandle* arcane_install_quickslot_mount_inventory_early_gate_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x83 ||
        *(uint8_t*)((uint32_t)target + 1) != 0xE0 ||
        *(uint8_t*)((uint32_t)target + 2) != 0x7F ||
        *(uint8_t*)((uint32_t)target + 3) != 0x83 ||
        *(uint8_t*)((uint32_t)target + 4) != 0xF8 ||
        *(uint8_t*)((uint32_t)target + 5) != 0x27 ||
        *(uint8_t*)((uint32_t)target + 6) != 0x0F ||
        *(uint8_t*)((uint32_t)target + 7) != 0x87 ||
        *(uint8_t*)((uint32_t)target + 8) != 0xAE ||
        *(uint8_t*)((uint32_t)target + 9) != 0x05 ||
        *(uint8_t*)((uint32_t)target + 10) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 11) != 0x00)
    {
        return NULL;
    }

    g_quickslot_mount_inventory_early_table_continue = (uintptr_t)target + 0x0C;
    g_quickslot_mount_inventory_early_default_return = (uintptr_t)target + 0x5BA;
    g_quickslot_mount_inventory_early_qset_return = (uintptr_t)target + 0x19B;

    if (g_quickslot_mount_inventory_early_table_continue == 0 ||
        g_quickslot_mount_inventory_early_default_return == 0 ||
        g_quickslot_mount_inventory_early_qset_return == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_quickslot_mount_inventory_early_gate_hook, 12);
}

ArcaneJumpHookHandle* arcane_install_quickslot_mount_inventory_qset_guard_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x84 ||
        *(uint8_t*)((uint32_t)target + 1) != 0xDB ||
        *(uint8_t*)((uint32_t)target + 2) != 0x75 ||
        *(uint8_t*)((uint32_t)target + 3) != 0x0A ||
        *(uint8_t*)((uint32_t)target + 4) != 0x80 ||
        *(uint8_t*)((uint32_t)target + 5) != 0x7E ||
        *(uint8_t*)((uint32_t)target + 6) != 0x1C ||
        *(uint8_t*)((uint32_t)target + 7) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 8) != 0x0F ||
        *(uint8_t*)((uint32_t)target + 9) != 0x85 ||
        *(uint8_t*)((uint32_t)target + 10) != 0x6C ||
        *(uint8_t*)((uint32_t)target + 11) != 0x01 ||
        *(uint8_t*)((uint32_t)target + 12) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 13) != 0x00)
    {
        return NULL;
    }

    g_quickslot_mount_inventory_qset_guard_continue = (uintptr_t)target + 0x0E;
    g_quickslot_mount_inventory_qset_guard_reject = (uintptr_t)target + 0x17A;

    if (g_quickslot_mount_inventory_qset_guard_continue == 0 ||
        g_quickslot_mount_inventory_qset_guard_reject == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_quickslot_mount_inventory_qset_guard_hook, 14);
}

ArcaneJumpHookHandle* arcane_install_sp_perfection_limited_card_accept_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x81 ||
        *(uint8_t*)((uint32_t)target + 1) != 0xFA ||
        *(uint8_t*)((uint32_t)target + 2) != 0x91 ||
        *(uint8_t*)((uint32_t)target + 3) != 0x11 ||
        *(uint8_t*)((uint32_t)target + 4) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 5) != 0x00)
    {
        return NULL;
    }

    g_sp_perfection_limited_card_accept_continue = (uintptr_t)target + 0x06;
    g_sp_perfection_limited_card_accept_accept = (uintptr_t)target + 0x80;

    if (g_sp_perfection_limited_card_accept_continue == 0 ||
        g_sp_perfection_limited_card_accept_accept == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_sp_perfection_limited_card_accept_hook, 6);
}

ArcaneJumpHookHandle* arcane_install_sp_perfection_limited_stone_resolver_hook(void* target)
{
    if (target == NULL)
    {
        return NULL;
    }

    if (*(uint8_t*)((uint32_t)target) != 0x81 ||
        *(uint8_t*)((uint32_t)target + 1) != 0xFA ||
        *(uint8_t*)((uint32_t)target + 2) != 0x92 ||
        *(uint8_t*)((uint32_t)target + 3) != 0x03 ||
        *(uint8_t*)((uint32_t)target + 4) != 0x00 ||
        *(uint8_t*)((uint32_t)target + 5) != 0x00)
    {
        return NULL;
    }

    g_sp_perfection_stone_resolver_continue = (uintptr_t)target + 0x06;
    if (g_sp_perfection_stone_resolver_continue == 0)
    {
        return NULL;
    }

    return arcane_install_jump_hook(target, arcane_sp_perfection_limited_stone_resolver_hook, 6);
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
