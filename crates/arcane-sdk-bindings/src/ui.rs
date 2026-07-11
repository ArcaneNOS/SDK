use crate::VerifiedClient;
use parking_lot::Mutex;
use std::collections::BTreeMap;
use std::mem::size_of;
use std::ptr::null_mut;
use std::sync::{Arc, OnceLock};
use windows_sys::Win32::Foundation::SIZE;
use windows_sys::Win32::Graphics::Gdi::{
    DEFAULT_GUI_FONT, GetDC, GetStockObject, GetTextExtentPoint32W, ReleaseDC, SelectObject,
};
use windows_sys::Win32::System::Memory::{PAGE_EXECUTE_READWRITE, VirtualProtect};

const TLBS_WIDGET_PARENT_OFFSET: usize = 0x08;
const TLBS_WIDGET_BORDER_OFFSET: usize = 0x10;
const TLBS_WIDGET_VISIBLE_OFFSET: usize = 0x18;
const TLBS_WIDGET_HANDLING_CLICK_OFFSET: usize = 0x19;
const TLBS_WIDGET_CHILDREN_OFFSET: usize = 0x20;
const TEW_CUSTOM_PANEL_IMAGE_PADDING_OFFSET: usize = 0x91;

const TLIST_ITEMS_OFFSET: usize = 0x04;
const TLIST_LENGTH_OFFSET: usize = 0x08;
const TLIST_CAPACITY_OFFSET: usize = 0x0C;

const MAX_CHILDREN: usize = 4096;
const MAIN_SKILL_GRID_FIRST_SLOT_LEFT: i16 = 2;
const MAIN_SKILL_GRID_FIRST_SLOT_TOP: i16 = 29;
const COMPANION_SKILL_COLUMNS: i16 = 2;
const COMPANION_SKILL_SLOT_COUNT: usize = 3;
const ANCELLOAN_SKILL_BAR_HIDE_MAX_DEPTH: usize = 4;
const ANCELLOAN_SKILL_BAR_HIDDEN_BORDER: WidgetBorder = WidgetBorder {
    top_left_x: -30_000,
    top_left_y: -30_000,
    bot_right_x: -29_999,
    bot_right_y: -29_999,
};
const COMPANION_SKILL_SLOT_WIDGETS_OFFSET: usize = 0xCC;
const TNT_QUICK_SLOT_ITEM_COPY_OFFSET: usize = 0xB0;
const TNT_QUICK_SLOT_ITEM_COPY_DWORDS: usize = 8;
const MAIN_SHORTCUT_EDIT_LABEL_LINE_COUNT: usize = 30;
const MAIN_SHORTCUT_LABEL_INSET_X: i16 = 5;
const MAIN_SHORTCUT_LABEL_INSET_Y: i16 = 5;
const CLASS_TEW_CUSTOM_PANEL_WIDGET: &[u8] = &[
    0xC2, 0xAC, 0x9B, 0x6C, 0x77, 0x16, 0x0C, 0x34, 0xD3, 0xC1, 0x95, 0xB9, 0x4F, 0x61, 0x37, 0x2A,
    0xC2, 0xDE, 0xF9, 0x8B,
];
const SYMBOL_TNT_NEW_CHARACTER_STANDARD_INFO_WIDGET: &[u8] = &[
    0xC2, 0xA7, 0x98, 0x61, 0x67, 0x12, 0x3B, 0x33, 0xDF, 0xE3, 0x95, 0xB4, 0x5E, 0x68, 0x12, 0x10,
    0xD2, 0xD8, 0xF2, 0x9B, 0xB3, 0x47, 0x6C, 0x22, 0x20, 0xC7, 0xEB, 0xB0, 0x93, 0xB9, 0x57, 0x76,
    0x02,
];
const SYMBOL_CHAR_CREATE_CTOR_LEVEL80_LITERAL: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xB7, 0xA3, 0x45, 0x7F, 0x2C, 0x26,
    0xD0, 0xDC, 0xF0, 0xC7, 0xE2, 0x79, 0x61, 0x1F, 0x2B, 0xD3, 0xE5, 0x8B,
];
const SYMBOL_CHAR_CREATE_CTOR_LEVEL81_LITERAL: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xB7, 0xA3, 0x45, 0x7F, 0x2C, 0x26,
    0xD0, 0xDC, 0xF0, 0xC7, 0xE3, 0x79, 0x61, 0x1F, 0x2B, 0xD3, 0xE5, 0x8B,
];
const SYMBOL_CHAR_CREATE_REFRESH_LEVEL80_LITERAL: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xA6, 0xB2, 0x4C, 0x7F, 0x05, 0x30,
    0xCE, 0xF5, 0xF9, 0x89, 0xB7, 0x59, 0x30, 0x5B, 0x02, 0xC8, 0xF0, 0x82, 0x88, 0xBC, 0x5C,
];
const SYMBOL_CHAR_CREATE_REFRESH_LEVEL81_LITERAL: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xA6, 0xB2, 0x4C, 0x7F, 0x05, 0x30,
    0xCE, 0xF5, 0xF9, 0x89, 0xB7, 0x59, 0x30, 0x5A, 0x02, 0xC8, 0xF0, 0x82, 0x88, 0xBC, 0x5C,
];
const SYMBOL_MARTIAL_ARTIST_DELETE_WARNING_BRANCH: &[u8] = &[
    0xDB, 0x88, 0xBE, 0x5B, 0x6B, 0x04, 0x14, 0x1A, 0xCC, 0xE5, 0x9D, 0xA4, 0x5E, 0x49, 0x05, 0x2F,
    0xC3, 0xCD, 0xF9, 0xA8, 0xB3, 0x47, 0x66, 0x02, 0x20, 0xC6, 0xC6, 0x95, 0x9B, 0xB3, 0x53, 0x7B,
];
const SYMBOL_CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_PATCH: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xB7, 0xA3, 0x45, 0x7F, 0x2D, 0x22,
    0xD4, 0xCD, 0xF5, 0x9E, 0xBE, 0x67, 0x6D, 0x1A, 0x3B, 0xC8, 0xF6, 0x82, 0x97, 0xB8, 0x5E, 0x67,
    0x26, 0x28, 0xD8, 0xEC, 0x8A,
];
const SYMBOL_CHAR_CREATE_SELECTION_REQUIREMENT_PATCH: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xA7, 0xB2, 0x46, 0x68, 0x03, 0x37,
    0xCF, 0xD6, 0xF2, 0xAD, 0xB7, 0x44, 0x7D, 0x02, 0x3C, 0xC4, 0xE9, 0x82, 0x94, 0xA9, 0x60, 0x72,
    0x02, 0x2A, 0xC4,
];
const SYMBOL_CHAR_CREATE_SPECIAL_CLASS_UNLOCK_PATCH: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x41, 0x17, 0x1D, 0x3A, 0xCA, 0xF4, 0xA7, 0xA7, 0x4F, 0x6E, 0x09, 0x22,
    0xCA, 0xFA, 0xF0, 0x9E, 0xA1, 0x46, 0x5D, 0x05, 0x22, 0xCE, 0xE7, 0x8C, 0xAA, 0xBC, 0x44, 0x70,
    0x1E,
];
const CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW: [u8; 9] =
    [0x80, 0xBE, 0x6C, 0x01, 0x00, 0x00, 0x00, 0x74, 0x67];
const CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW: [u8; 9] =
    [0x80, 0xBE, 0x6C, 0x01, 0x00, 0x00, 0x00, 0x90, 0x90];
const CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW: [u8; 24] = [
    0x6A, 0x01, 0x6A, 0x00, 0x6A, 0x00, 0x8D, 0x45, 0xF8, 0x50, 0xC7, 0x45, 0xF0, 0x50, 0x00, 0x00,
    0x00, 0xC6, 0x45, 0xF4, 0x00, 0x8D, 0x55, 0xF0,
];
const CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW: [u8; 24] = [
    0x6A, 0x01, 0x6A, 0x00, 0x6A, 0x00, 0x8D, 0x45, 0xF8, 0x50, 0xC7, 0x45, 0xF0, 0x38, 0x00, 0x00,
    0x00, 0xC6, 0x45, 0xF4, 0x00, 0x8D, 0x55, 0xF0,
];
const CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW: [u8; 38] = [
    0xC7, 0x45, 0xFC, 0x38, 0x00, 0x00, 0x00, 0xC7, 0x45, 0xF8, 0x51, 0x00, 0x00, 0x00, 0xA1, 0x54,
    0xD8, 0x78, 0x00, 0x83, 0x38, 0x01, 0x75, 0x0E, 0xC7, 0x45, 0xFC, 0x50, 0x00, 0x00, 0x00, 0xC7,
    0x45, 0xF8, 0x50, 0x00, 0x00, 0x00,
];
const CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW: [u8; 38] = [
    0xC7, 0x45, 0xFC, 0x38, 0x00, 0x00, 0x00, 0xC7, 0x45, 0xF8, 0x38, 0x00, 0x00, 0x00, 0xA1, 0x54,
    0xD8, 0x78, 0x00, 0x83, 0x38, 0x01, 0x75, 0x0E, 0xC7, 0x45, 0xFC, 0x38, 0x00, 0x00, 0x00, 0xC7,
    0x45, 0xF8, 0x38, 0x00, 0x00, 0x00,
];
const SYMBOL_CHAR_INFO_BASE_OFFSET: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x4B, 0x0B, 0x1E, 0x34, 0xFC, 0xF0, 0x87, 0xB2, 0x65, 0x6B, 0x06, 0x30,
    0xC3, 0xCD,
];
const SYMBOL_CHAR_INFO_CENTER_WIDTH: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x4B, 0x0B, 0x1E, 0x34, 0xFD, 0xF4, 0x9A, 0xA3, 0x4F, 0x7F, 0x37, 0x2A,
    0xC2, 0xCD, 0xF4,
];
const SYMBOL_CHAR_INFO_RIGHT_PANEL_X: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x4B, 0x0B, 0x1E, 0x34, 0xEC, 0xF8, 0x93, 0xBF, 0x5E, 0x5D, 0x01, 0x2D,
    0xC3, 0xD5, 0xC4,
];
const SYMBOL_FTPT_TYPE2_PUSH_MAX_ARG_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x56, 0x1C, 0x08, 0x3E, 0x8C, 0xC1, 0x81, 0xA4, 0x42, 0x40, 0x01, 0x3B,
    0xE7, 0xCB, 0xFB, 0xAF, 0xB3, 0x41, 0x6B, 0x03,
];
const SYMBOL_FTPT_TYPE2_MAIN_MAX_SOURCE_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x56, 0x1C, 0x08, 0x3E, 0x8C, 0xDC, 0x95, 0xBE, 0x44, 0x40, 0x01, 0x3B,
    0xF5, 0xD6, 0xE9, 0x8D, 0xB1, 0x50, 0x58, 0x0A, 0x3A, 0xC2, 0xEC,
];
const SYMBOL_FTPT_TYPE2_TEXT_MAX_LITERAL_PUSH_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x56, 0x1C, 0x08, 0x3E, 0x8C, 0xC5, 0x91, 0xAF, 0x5E, 0x40, 0x01, 0x3B,
    0xEA, 0xD0, 0xE8, 0x9A, 0xA0, 0x54, 0x64, 0x3B, 0x3B, 0xD2, 0xEC, 0xB7, 0x9B, 0xA9, 0x53, 0x7B,
];
const SYMBOL_FTPT_TYPE2_TEXT_MAX_LITERAL_CONCAT_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x56, 0x1C, 0x08, 0x3E, 0x8C, 0xC5, 0x91, 0xAF, 0x5E, 0x40, 0x01, 0x3B,
    0xEA, 0xD0, 0xE8, 0x9A, 0xA0, 0x54, 0x64, 0x28, 0x21, 0xCF, 0xE7, 0x86, 0x8E, 0x8D, 0x51, 0x67,
    0x15, 0x21,
];
const SYMBOL_FTPT_HOLY_STYLE_MAX_SOURCE_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x4A, 0x0A, 0x14, 0x22, 0xED, 0xE5, 0x8D, 0xBB, 0x4F, 0x40, 0x01, 0x3B,
    0xF5, 0xD6, 0xE9, 0x8D, 0xB1, 0x50, 0x58, 0x0A, 0x3A, 0xC2, 0xEC,
];
const SYMBOL_FTPT_VISIBLE_C0_MAX_SOURCE_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x54, 0x0C, 0x0B, 0x32, 0xDC, 0xFD, 0x91, 0x94, 0x1A, 0x40, 0x01, 0x3B,
    0xF5, 0xD6, 0xE9, 0x8D, 0xB1, 0x50, 0x58, 0x0A, 0x3A, 0xC2, 0xEC,
];
const SYMBOL_FTPT_VISIBLE_C0_VALUE_SOURCE_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x54, 0x0C, 0x0B, 0x32, 0xDC, 0xFD, 0x91, 0x94, 0x1A, 0x5B, 0x01, 0x2F,
    0xD3, 0xDC, 0xCF, 0x90, 0xA7, 0x47, 0x6B, 0x0E, 0x1E, 0xC0, 0xF0, 0x84, 0x92,
];
const SYMBOL_FTPT_VISIBLE_B0_MAX_SOURCE_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x54, 0x0C, 0x0B, 0x32, 0xDC, 0xFD, 0x91, 0x95, 0x1A, 0x40, 0x01, 0x3B,
    0xF5, 0xD6, 0xE9, 0x8D, 0xB1, 0x50, 0x58, 0x0A, 0x3A, 0xC2, 0xEC,
];
const SYMBOL_FTPT_VISIBLE_B0_VALUE_SOURCE_PATCH: &[u8] = &[
    0xD0, 0x9D, 0xBC, 0x5B, 0x54, 0x0C, 0x0B, 0x32, 0xDC, 0xFD, 0x91, 0x95, 0x1A, 0x5B, 0x01, 0x2F,
    0xD3, 0xDC, 0xCF, 0x90, 0xA7, 0x47, 0x6B, 0x0E, 0x1E, 0xC0, 0xF0, 0x84, 0x92,
];
const SYMBOL_SELF_SERVER_VISIBILITY_LABEL_BRANCH: &[u8] = &[
    0xC5, 0x8C, 0xA0, 0x49, 0x51, 0x00, 0x0A, 0x2D, 0xDB, 0xE3, 0xA2, 0xBE, 0x59, 0x64, 0x02, 0x2A,
    0xCA, 0xD0, 0xE8, 0x86, 0x9E, 0x54, 0x6A, 0x0E, 0x22, 0xE3, 0xF6, 0x86, 0x94, 0xBE, 0x58,
];
const FTPT_TYPE2_PUSH_ZERO_BYTES: [u8; 2] = [0x6A, 0x00];
const FTPT_TYPE2_PUSH_MAX_ARG_BYTES: [u8; 2] = [0x57, 0x90];
const FTPT_TYPE2_SCAN_PATCH_OFFSET: usize = 5;
const FTPT_TYPE2_MAIN_MAX_SCAN_PATCH_OFFSET: usize = 0;
const FTPT_TYPE2_TEXT_LITERAL_PATCH_LEN: usize = 5;
const FTPT_TYPE2_TEXT_LITERAL_ADDRESS: u32 = 0x00624D14;
const FTPT_TYPE2_TEXT_LITERAL_PUSH_OPCODE: u8 = 0x68;
const FTPT_TYPE2_TEXT_LITERAL_MOV_EDX_OPCODE: u8 = 0xBA;
const FTPT_TYPE2_TEXT_LITERAL_PUSH_SCAN_PATCH_OFFSET: usize = 13;
const FTPT_TYPE2_TEXT_LITERAL_CONCAT_SCAN_PATCH_OFFSET: usize = 3;
const FTPT_TYPE2_EXPECTED_WINDOW: [u8; 28] = [
    0x83, 0xFB, 0x02, 0x75, 0x17, 0x6A, 0x00, 0xA1, 0xB4, 0xEB, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0xCE,
    0x33, 0xD2, 0xE8, 0xD3, 0x16, 0xF3, 0xFF, 0xE9, 0x04, 0x01, 0x00, 0x00,
];
const FTPT_TYPE2_DESIRED_WINDOW: [u8; 28] = [
    0x83, 0xFB, 0x02, 0x75, 0x17, 0x57, 0x90, 0xA1, 0xB4, 0xEB, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0xCE,
    0x33, 0xD2, 0xE8, 0xD3, 0x16, 0xF3, 0xFF, 0xE9, 0x04, 0x01, 0x00, 0x00,
];
const FTPT_HOLY_STYLE_FIXED_MAX_BYTES: [u8; 5] = [0xBA, 0x64, 0x00, 0x00, 0x00];
const FTPT_HOLY_STYLE_PACKET_MAX_BYTES: [u8; 5] = [0x8B, 0x55, 0x08, 0x90, 0x90];
const FTPT_TYPE2_MAIN_MAX_EXPECTED_WINDOW: [u8; 29] = [
    0xBA, 0x64, 0x00, 0x00, 0x00, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0x25, 0x2C, 0xE8, 0xFF,
    0x8B, 0xD7, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0xDC, 0x2D, 0xE8, 0xFF,
];
const FTPT_TYPE2_MAIN_MAX_DESIRED_WINDOW: [u8; 29] = [
    0x8B, 0x55, 0x08, 0x90, 0x90, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0x25, 0x2C, 0xE8, 0xFF,
    0x8B, 0xD7, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0xDC, 0x2D, 0xE8, 0xFF,
];
const FTPT_TYPE2_TEXT_LITERAL_PUSH_EXPECTED_WINDOW: [u8; 23] = [
    0x8D, 0x55, 0xC8, 0x8B, 0xC7, 0xE8, 0xF6, 0x7D, 0xDE, 0xFF, 0xFF, 0x75, 0xC8, 0x68, 0x14, 0x4D,
    0x62, 0x00, 0x68, 0x24, 0x4D, 0x62, 0x00,
];
const FTPT_TYPE2_TEXT_LITERAL_CONCAT_EXPECTED_WINDOW: [u8; 13] = [
    0x8D, 0x45, 0xC4, 0xBA, 0x14, 0x4D, 0x62, 0x00, 0xE8, 0x37, 0x0E, 0xDE, 0xFF,
];
const FTPT_VISIBLE_FIXED_MAX_BYTES: [u8; 5] = [0xBA, 0x64, 0x00, 0x00, 0x00];
const FTPT_VISIBLE_C0_PACKET_MAX_BYTES: [u8; 5] = [0x8B, 0xD6, 0x90, 0x90, 0x90];
const FTPT_VISIBLE_B0_PACKET_MAX_BYTES: [u8; 5] = [0x8B, 0x55, 0xF8, 0x90, 0x90];
const FTPT_VISIBLE_PERCENT_VALUE_BYTES: [u8; 2] = [0x8B, 0xD7];
const FTPT_VISIBLE_C0_PACKET_VALUE_BYTES: [u8; 2] = [0x8B, 0xD3];
const FTPT_VISIBLE_B0_PACKET_VALUE_BYTES: [u8; 2] = [0x8B, 0xD6];
const SELF_SERVER_VISIBILITY_LABEL_BRANCH_EXPECTED_BYTES: [u8; 6] =
    [0x0F, 0x85, 0xCE, 0x00, 0x00, 0x00];
const SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES: [u8; 6] =
    [0xE9, 0xCF, 0x00, 0x00, 0x00, 0x90];
const FTPT_HOLY_STYLE_SCAN_PATCH_OFFSET: usize = 0;
const FTPT_VISIBLE_SCAN_PATCH_OFFSET: usize = 19;
const ITEM_BUFF_SLOT_LIMIT_EXPECTED_BYTES: [u8; 3] = [0x83, 0xFE, 0x05];
const ITEM_BUFF_SLOT_LIMIT_DESIRED_BYTES: [u8; 3] = [0x83, 0xFE, 0x06];
const ITEM_BUFF_SLOT_LIMIT_PATCH_SYMBOLS: [&str; 15] = [
    "ItemBuffSlotLimitParserCmp",
    "ItemBuffSlotLimitInfoCmp1",
    "ItemBuffSlotLimitInfoCmp2",
    "ItemBuffSlotLimitInfoCmp3",
    "ItemBuffSlotLimitInfoCmp4",
    "ItemBuffSlotLimitInfoCmp5",
    "ItemBuffSlotLimitInfoCmp6",
    "ItemBuffSlotLimitInfoCmp7",
    "ItemBuffSlotLimitInfoCmp8",
    "ItemBuffSlotLimitInfoCmp9",
    "ItemBuffSlotLimitInfoCmp10",
    "ItemBuffSlotLimitInfoCmp11",
    "ItemBuffSlotLimitInfoCmp12",
    "ItemBuffSlotLimitInfoCmp13",
    "ItemBuffSlotLimitInfoCmp14",
];
const FTPT_HOLY_STYLE_EXPECTED_WINDOW: [u8; 29] = [
    0xBA, 0x64, 0x00, 0x00, 0x00, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0xC6, 0x30, 0xE8, 0xFF,
    0x8B, 0xD7, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0x7D, 0x32, 0xE8, 0xFF,
];
const FTPT_HOLY_STYLE_DESIRED_WINDOW: [u8; 29] = [
    0x8B, 0x55, 0x08, 0x90, 0x90, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0xC6, 0x30, 0xE8, 0xFF,
    0x8B, 0xD7, 0x8B, 0x83, 0x68, 0x01, 0x00, 0x00, 0xE8, 0x7D, 0x32, 0xE8, 0xFF,
];
const FTPT_VISIBLE_C0_MAX_EXPECTED_WINDOW: [u8; 29] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xC0,
    0x00, 0x00, 0x00, 0xBA, 0x64, 0x00, 0x00, 0x00, 0xE8, 0x6F, 0x4B, 0xDB, 0xFF,
];
const FTPT_VISIBLE_C0_MAX_DESIRED_WINDOW: [u8; 29] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xC0,
    0x00, 0x00, 0x00, 0x8B, 0xD6, 0x90, 0x90, 0x90, 0xE8, 0x6F, 0x4B, 0xDB, 0xFF,
];
const FTPT_VISIBLE_C0_VALUE_EXPECTED_WINDOW: [u8; 26] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xC0,
    0x00, 0x00, 0x00, 0x8B, 0xD7, 0xE8, 0x19, 0x4D, 0xDB, 0xFF,
];
const FTPT_VISIBLE_C0_VALUE_DESIRED_WINDOW: [u8; 26] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xC0,
    0x00, 0x00, 0x00, 0x8B, 0xD3, 0xE8, 0x19, 0x4D, 0xDB, 0xFF,
];
const FTPT_VISIBLE_B0_MAX_EXPECTED_WINDOW: [u8; 29] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xB0,
    0x00, 0x00, 0x00, 0xBA, 0x64, 0x00, 0x00, 0x00, 0xE8, 0x0C, 0x47, 0xDB, 0xFF,
];
const FTPT_VISIBLE_B0_MAX_DESIRED_WINDOW: [u8; 29] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xB0,
    0x00, 0x00, 0x00, 0x8B, 0x55, 0xF8, 0x90, 0x90, 0xE8, 0x0C, 0x47, 0xDB, 0xFF,
];
const FTPT_VISIBLE_B0_VALUE_EXPECTED_WINDOW: [u8; 26] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xB0,
    0x00, 0x00, 0x00, 0x8B, 0xD7, 0xE8, 0xB6, 0x48, 0xDB, 0xFF,
];
const FTPT_VISIBLE_B0_VALUE_DESIRED_WINDOW: [u8; 26] = [
    0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xB0,
    0x00, 0x00, 0x00, 0x8B, 0xD6, 0xE8, 0xB6, 0x48, 0xDB, 0xFF,
];
const UPGRADE_GURI_BAR_EXPECTED_MS: u32 = 5_000;
const UPGRADE_GURI_BAR_DESIRED_MS: u32 = 1_000;
const UPGRADE_GURI_BAR_SCAN_BACK: usize = 0x600;
const UPGRADE_GURI_PACKET_LITERAL: &[u8] = &[
    0x06, 0x00, 0x00, 0x00, b'u', b'p', b'_', b'g', b'r', b' ', 0x00, 0x00,
];
const UPGRADE_GURI_DURATION_PREFIX: &[u8] = &[0x6A, 0xFE, 0x68];

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
#[repr(C)]
pub struct WidgetBorder {
    pub top_left_x: i16,
    pub top_left_y: i16,
    pub bot_right_x: i16,
    pub bot_right_y: i16,
}

impl WidgetBorder {
    pub fn width(self) -> i16 {
        self.bot_right_x - self.top_left_x
    }

    pub fn height(self) -> i16 {
        self.bot_right_y - self.top_left_y
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
#[repr(C)]
struct TextPosition {
    x: i16,
    y: i16,
    px_per_line: i16,
    _line_spacing: i16,
    _text: usize,
    _is_visible: u8,
    _padding: [u8; 3],
}

impl TextPosition {
    fn x(self) -> i16 {
        self.x
    }

    fn y(self) -> i16 {
        self.y
    }

    fn px_per_line(self) -> i16 {
        self.px_per_line
    }

    fn text_address(self) -> usize {
        self._text
    }

    fn set_x(&mut self, value: i16) {
        self.x = value;
    }

    fn set_y(&mut self, value: i16) {
        self.y = value;
    }

    fn set_px_per_line(&mut self, value: i16) {
        self.px_per_line = value;
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
#[repr(C)]
struct ImagePadding {
    width_middle: i16,
    height_middle: i16,
    pos_right: i16,
    pos_bot: i16,
    _width_left: i16,
    _height_top: i16,
    _width_right: i16,
    _height_bot: i16,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct StandardInfoPatchResult {
    pub widget_address: usize,
    pub width_before: i16,
    pub width_after: i16,
    pub shifted_widget_count: usize,
    pub grown_widget_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct CharacterCreationBadgeLiteralPatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct CharacterCreationRequirementPatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct CharacterCreationClassButtonPatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct UpgradeGuriBarDurationPatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
    pub desired_ms: u32,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct FtptGaugePatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct SelfServerVisibilityLabelPatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct ItemBuffSlotLimitPatchResult {
    pub patched_count: usize,
    pub already_patched_count: usize,
    pub skipped_count: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct CompanionSkillBarLayoutResult {
    pub main_widget: usize,
    pub partner_widget: usize,
    pub pet_widget: usize,
    pub main_before: WidgetBorder,
    pub main_after: WidgetBorder,
    pub partner_before: WidgetBorder,
    pub partner_after: WidgetBorder,
    pub pet_before: WidgetBorder,
    pub pet_after: WidgetBorder,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct AncelloanSkillBarHideResult {
    pub root_widget: usize,
    pub hidden_widget_count: usize,
}

#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct CompanionSkillSlotActivity {
    pub pet: [bool; COMPANION_SKILL_SLOT_COUNT],
    pub partner: [bool; COMPANION_SKILL_SLOT_COUNT],
}

impl CompanionSkillSlotActivity {
    pub fn pet_mask(self) -> u8 {
        companion_skill_slot_mask(self.pet)
    }

    pub fn partner_mask(self) -> u8 {
        companion_skill_slot_mask(self.partner)
    }
}

fn companion_skill_slot_mask(slots: [bool; COMPANION_SKILL_SLOT_COUNT]) -> u8 {
    slots.into_iter().enumerate().fold(
        0u8,
        |mask, (index, active)| {
            if active { mask | (1u8 << index) } else { mask }
        },
    )
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct CompanionSkillGridMetrics {
    first_slot_left: i16,
    first_slot_top: i16,
    column_step: i16,
    row_step: i16,
    slot_width: i16,
    slot_height: i16,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct CompanionSkillColumnLayout {
    main_after: WidgetBorder,
    main_child_shift_x: i16,
    main_child_shift_y: i16,
    pet_container_after: WidgetBorder,
    partner_container_after: WidgetBorder,
    skill_slot_tops_bottom_to_top: [i16; COMPANION_SKILL_SLOT_COUNT],
    slot_width: i16,
    slot_height: i16,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum CompanionSkillLabelMode {
    TopLevelWidgets,
    CompositeTextLines,
}

#[derive(Debug, Clone, Copy)]
struct ChildListInfo {
    items: usize,
    length: usize,
    capacity: usize,
}

#[derive(Debug, Clone, Copy)]
struct ExactBytePatch {
    symbol: &'static [u8],
    expected: &'static [u8],
    desired: &'static [u8],
    scan_expected_window: &'static [u8],
    scan_desired_window: &'static [u8],
    scan_patch_offset: usize,
}

#[derive(Debug, Clone, Copy)]
struct ImmediateAddressPatch {
    symbol: &'static [u8],
    opcode: u8,
    expected_address: u32,
    scan_expected_window: &'static [u8],
    scan_patch_offset: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum ExactBytePatchState {
    Patch,
    AlreadyPatched,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
struct UpgradeGuriBarDurationPatchOffsets {
    patch_offsets: Vec<usize>,
    already_patched_count: usize,
}

#[derive(Clone)]
pub struct CharacterCreationBindings {
    client: Arc<VerifiedClient>,
}

impl CharacterCreationBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn patch_level_badge_literals_to_56(
        &self,
    ) -> Option<CharacterCreationBadgeLiteralPatchResult> {
        const TARGETS: [(&[u8], &str); 4] = [
            (SYMBOL_CHAR_CREATE_CTOR_LEVEL80_LITERAL, "Lv.80"),
            (SYMBOL_CHAR_CREATE_CTOR_LEVEL81_LITERAL, "Lv.81"),
            (SYMBOL_CHAR_CREATE_REFRESH_LEVEL80_LITERAL, "Lv.80"),
            (SYMBOL_CHAR_CREATE_REFRESH_LEVEL81_LITERAL, "Lv.81"),
        ];

        let mut patched_count = 0usize;
        let mut already_patched_count = 0usize;
        for (encoded_symbol, expected) in TARGETS {
            match self.patch_utf16_literal(encoded_symbol, expected, "Lv.56")? {
                Utf16LiteralPatchState::Patched => patched_count += 1,
                Utf16LiteralPatchState::AlreadyPatched => already_patched_count += 1,
            }
        }

        Some(CharacterCreationBadgeLiteralPatchResult {
            patched_count,
            already_patched_count,
        })
    }

    pub fn patch_martial_artist_delete_warning_bypass(&self) -> Option<bool> {
        const EXPECTED: [u8; 2] = [0x74, 0x0F];
        const PATCHED: [u8; 2] = [0x90, 0x90];

        let address = self
            .client
            .resolve_symbol_location_encoded(SYMBOL_MARTIAL_ARTIST_DELETE_WARNING_BRANCH)?;
        let current = [
            self.client.try_read_value::<u8>(address)?,
            self.client.try_read_value::<u8>(address + 1)?,
        ];

        if current == PATCHED {
            return Some(false);
        }
        if current != EXPECTED {
            return None;
        }

        unsafe { patch_memory(address, &PATCHED) }.then_some(true)
    }

    pub fn patch_creation_requirements_to_56(
        &self,
    ) -> Option<CharacterCreationRequirementPatchResult> {
        const PATCHES: [ExactBytePatch; 2] = [
            ExactBytePatch {
                symbol: SYMBOL_CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_PATCH,
                expected: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW,
                desired: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW,
                scan_expected_window: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW,
                scan_desired_window: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW,
                scan_patch_offset: 0,
            },
            ExactBytePatch {
                symbol: SYMBOL_CHAR_CREATE_SELECTION_REQUIREMENT_PATCH,
                expected: &CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW,
                desired: &CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW,
                scan_expected_window: &CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW,
                scan_desired_window: &CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW,
                scan_patch_offset: 0,
            },
        ];

        let mut pending = Vec::with_capacity(PATCHES.len());
        let mut already_patched_count = 0usize;
        for patch in PATCHES {
            let (address, state) = self.resolve_exact_patch_address(patch)?;
            match state {
                ExactBytePatchState::Patch => pending.push((address, patch.desired)),
                ExactBytePatchState::AlreadyPatched => already_patched_count += 1,
            }
        }

        let mut patched_count = 0usize;
        for (address, desired) in pending {
            if !unsafe { patch_memory(address, desired) } {
                return None;
            }
            patched_count += 1;
        }

        Some(CharacterCreationRequirementPatchResult {
            patched_count,
            already_patched_count,
        })
    }

    pub fn patch_special_class_button_unlocked(
        &self,
    ) -> Option<CharacterCreationClassButtonPatchResult> {
        const PATCH: ExactBytePatch = ExactBytePatch {
            symbol: SYMBOL_CHAR_CREATE_SPECIAL_CLASS_UNLOCK_PATCH,
            expected: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW,
            desired: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW,
            scan_expected_window: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW,
            scan_desired_window: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW,
            scan_patch_offset: 0,
        };

        let (address, state) = self.resolve_exact_patch_address(PATCH)?;
        match state {
            ExactBytePatchState::Patch => {
                if !unsafe { patch_memory(address, PATCH.desired) } {
                    return None;
                }

                Some(CharacterCreationClassButtonPatchResult {
                    patched_count: 1,
                    already_patched_count: 0,
                })
            }
            ExactBytePatchState::AlreadyPatched => Some(CharacterCreationClassButtonPatchResult {
                patched_count: 0,
                already_patched_count: 1,
            }),
        }
    }

    fn patch_utf16_literal(
        &self,
        symbol: &[u8],
        expected: &str,
        desired: &str,
    ) -> Option<Utf16LiteralPatchState> {
        let address = self.client.resolve_symbol_location_encoded(symbol)?;

        let expected = Self::encode_utf16_literal(expected);
        let desired = Self::encode_utf16_literal(desired);
        if expected.len() != desired.len() {
            return None;
        }

        let mut current = vec![0u16; expected.len()];
        for (index, slot) in current.iter_mut().enumerate() {
            *slot = self
                .client
                .try_read_value::<u16>(address + index * size_of::<u16>())?;
        }

        if current == desired {
            return Some(Utf16LiteralPatchState::AlreadyPatched);
        }
        if current != expected {
            return None;
        }

        let mut bytes = Vec::with_capacity(desired.len() * size_of::<u16>());
        for code_unit in desired {
            bytes.extend_from_slice(&code_unit.to_le_bytes());
        }

        if !unsafe { patch_memory(address, &bytes) } {
            return None;
        }

        Some(Utf16LiteralPatchState::Patched)
    }

    fn encode_utf16_literal(text: &str) -> Vec<u16> {
        text.encode_utf16()
            .chain(std::iter::once(0))
            .collect::<Vec<_>>()
    }

    fn resolve_exact_patch_address(
        &self,
        patch: ExactBytePatch,
    ) -> Option<(usize, ExactBytePatchState)> {
        if !patch.symbol.is_empty() {
            if let Some(address) = self.client.resolve_symbol_location_encoded(patch.symbol) {
                if let Some(current) = self.read_current_patch_bytes(address, patch.expected.len())
                {
                    if let Some(state) =
                        classify_exact_byte_patch(&current, patch.expected, patch.desired)
                    {
                        return Some((address, state));
                    }
                }
            }
        }

        let base_address = self.client.executable.base_address;
        let image = self
            .client
            .image_slice(base_address, self.client.executable.image_size as usize)?;
        let (offset, state) = find_exact_byte_patch_window(image, patch)?;
        Some((base_address + offset, state))
    }

    fn read_current_patch_bytes(&self, address: usize, len: usize) -> Option<Vec<u8>> {
        let mut current = Vec::with_capacity(len);
        for index in 0..len {
            current.push(self.client.try_read_value::<u8>(address + index)?);
        }
        Some(current)
    }
}

#[derive(Clone)]
pub struct UpgradeGuriBarTimingBindings {
    client: Arc<VerifiedClient>,
}

impl UpgradeGuriBarTimingBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn patch_upgrade_guri_bar_duration(&self) -> Option<UpgradeGuriBarDurationPatchResult> {
        self.patch_upgrade_guri_bar_duration_ms(UPGRADE_GURI_BAR_DESIRED_MS)
    }

    pub fn patch_upgrade_guri_bar_duration_ms(
        &self,
        desired_ms: u32,
    ) -> Option<UpgradeGuriBarDurationPatchResult> {
        let base_address = self.client.executable.base_address;
        let image = self
            .client
            .image_slice(base_address, self.client.executable.image_size as usize)?;
        let scan = find_upgrade_guri_bar_duration_patch_offsets(image, desired_ms);
        if scan.patch_offsets.is_empty() && scan.already_patched_count == 0 {
            return None;
        }

        let mut patched_count = 0usize;
        let mut already_patched_count = scan.already_patched_count;
        for offset in scan.patch_offsets {
            let address = base_address + offset;
            let current = self.client.try_read_value::<u32>(address)?;
            if current == desired_ms {
                already_patched_count += 1;
                continue;
            }
            if current != UPGRADE_GURI_BAR_EXPECTED_MS {
                return None;
            }
            if !unsafe { patch_memory(address, &desired_ms.to_le_bytes()) } {
                return None;
            }
            patched_count += 1;
        }

        Some(UpgradeGuriBarDurationPatchResult {
            patched_count,
            already_patched_count,
            desired_ms,
        })
    }
}

#[derive(Clone)]
pub struct ItemBuffSlotLimitBindings {
    client: Arc<VerifiedClient>,
}

impl ItemBuffSlotLimitBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn patch_item_buff_slot_limit_to_six(&self) -> ItemBuffSlotLimitPatchResult {
        let mut patched_count = 0usize;
        let mut already_patched_count = 0usize;
        let mut skipped_count = 0usize;

        for symbol in ITEM_BUFF_SLOT_LIMIT_PATCH_SYMBOLS {
            let Some(address) = self.client.resolve_symbol(symbol) else {
                skipped_count += 1;
                continue;
            };

            let Some(current) = self
                .client
                .image_slice(address, ITEM_BUFF_SLOT_LIMIT_EXPECTED_BYTES.len())
            else {
                skipped_count += 1;
                continue;
            };

            if current == ITEM_BUFF_SLOT_LIMIT_DESIRED_BYTES {
                already_patched_count += 1;
                continue;
            }

            if current != ITEM_BUFF_SLOT_LIMIT_EXPECTED_BYTES {
                skipped_count += 1;
                continue;
            }

            if unsafe { patch_memory(address, &ITEM_BUFF_SLOT_LIMIT_DESIRED_BYTES) } {
                patched_count += 1;
            } else {
                skipped_count += 1;
            }
        }

        ItemBuffSlotLimitPatchResult {
            patched_count,
            already_patched_count,
            skipped_count,
        }
    }
}

#[derive(Clone)]
pub struct CompanionSkillBarBindings {
    client: Arc<VerifiedClient>,
}

impl CompanionSkillBarBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn sync_merged_layout(&self) -> Option<CompanionSkillBarLayoutResult> {
        self.sync_merged_layout_with_slots(CompanionSkillSlotActivity::default())
    }

    pub fn hide_ancelloan_skill_bar(&self) -> Option<AncelloanSkillBarHideResult> {
        let root_widget = self.resolve_live_widget("AncelloanSkillBarWidget")?;
        let mut visited = Vec::new();
        let hidden_widget_count = self.hide_widget_tree(
            root_widget,
            0,
            ANCELLOAN_SKILL_BAR_HIDE_MAX_DEPTH,
            &mut visited,
        )?;

        Some(AncelloanSkillBarHideResult {
            root_widget,
            hidden_widget_count,
        })
    }

    pub fn sync_merged_layout_with_slots(
        &self,
        slot_activity: CompanionSkillSlotActivity,
    ) -> Option<CompanionSkillBarLayoutResult> {
        let main_widget = self.resolve_live_widget("MainSkillBarWidget")?;
        let partner_widget = self.resolve_live_widget("PartnerSkillBarWidget")?;
        let pet_widget = self.resolve_live_widget("PetSkillBarWidget")?;

        let main_before = self.read_border(main_widget)?;
        let partner_before = self.read_border(partner_widget)?;
        let pet_before = self.read_border(pet_widget)?;

        if main_before.width() <= 0 || main_before.height() <= 0 {
            return None;
        }

        let metrics = self.main_skill_grid_metrics(main_widget, partner_widget, pet_widget)?;
        let layout = merged_left_columns_layout(main_before, metrics)?;
        let main_parent = self.read_parent(main_widget)?;
        let main_children_before = self.child_slots(main_widget)?;

        self.write_border_if_changed(main_widget, layout.main_after)?;
        if layout.main_child_shift_x != 0 || layout.main_child_shift_y != 0 {
            for child in main_children_before {
                if child == 0 || child == partner_widget || child == pet_widget {
                    continue;
                }
                if self.is_main_shortcut_edit_label_overlay(child) {
                    continue;
                }
                self.move_widget(child, layout.main_child_shift_x, layout.main_child_shift_y)?;
            }
        }

        self.move_widget_under_parent(pet_widget, main_widget, main_parent)?;
        self.move_widget_under_parent(partner_widget, main_widget, main_parent)?;
        self.set_visible_if_changed(pet_widget, true)?;
        self.set_handling_click_if_changed(pet_widget, slot_activity.pet_mask() != 0)?;
        self.set_visible_if_changed(partner_widget, true)?;
        self.set_handling_click_if_changed(partner_widget, slot_activity.partner_mask() != 0)?;

        self.write_border_if_changed(pet_widget, layout.pet_container_after)?;
        self.write_border_if_changed(partner_widget, layout.partner_container_after)?;
        self.sync_main_shortcut_edit_label_overlays(main_widget, &layout)?;
        self.sync_companion_column_children(
            pet_widget,
            &layout,
            CompanionSkillLabelMode::TopLevelWidgets,
            slot_activity.pet,
        )?;
        self.sync_companion_column_children(
            partner_widget,
            &layout,
            CompanionSkillLabelMode::CompositeTextLines,
            slot_activity.partner,
        )?;

        Some(CompanionSkillBarLayoutResult {
            main_widget,
            partner_widget,
            pet_widget,
            main_before,
            main_after: layout.main_after,
            partner_before,
            partner_after: layout.partner_container_after,
            pet_before,
            pet_after: layout.pet_container_after,
        })
    }

    fn resolve_live_widget(&self, symbol: &str) -> Option<usize> {
        let widget = self.client.resolve_symbol(symbol)?;
        self.is_widget_like(widget).then_some(widget)
    }

    fn hide_widget_tree(
        &self,
        widget: usize,
        depth: usize,
        max_depth: usize,
        visited: &mut Vec<usize>,
    ) -> Option<usize> {
        if widget == 0 || visited.contains(&widget) || !self.is_widget_like(widget) {
            return Some(0);
        }

        visited.push(widget);
        self.set_visible_if_changed(widget, false)?;
        self.set_handling_click_if_changed(widget, false)?;
        self.write_border_if_changed(widget, ANCELLOAN_SKILL_BAR_HIDDEN_BORDER)?;

        if depth >= max_depth {
            return Some(1);
        }

        let mut hidden_count = 1;
        for child in self.child_slots(widget)? {
            if child == 0 || self.read_parent(child) != Some(widget) {
                continue;
            }
            hidden_count += self.hide_widget_tree(child, depth + 1, max_depth, visited)?;
        }

        Some(hidden_count)
    }

    fn is_widget_like(&self, widget: usize) -> bool {
        if widget == 0 {
            return false;
        }

        self.client.try_read_pointer(widget).is_some()
            && self.read_border(widget).is_some()
            && self
                .client
                .try_read_value::<usize>(widget + TLBS_WIDGET_CHILDREN_OFFSET)
                .is_some()
    }

    fn read_border(&self, widget: usize) -> Option<WidgetBorder> {
        self.client
            .try_read_value::<WidgetBorder>(widget + TLBS_WIDGET_BORDER_OFFSET)
    }

    fn read_parent(&self, widget: usize) -> Option<usize> {
        self.client
            .try_read_value::<usize>(widget + TLBS_WIDGET_PARENT_OFFSET)
    }

    fn write_parent(&self, widget: usize, parent: usize) -> Option<()> {
        if !self.is_widget_like(widget) {
            return None;
        }
        unsafe {
            self.client
                .write_value::<usize>(widget + TLBS_WIDGET_PARENT_OFFSET, parent);
        }
        Some(())
    }

    fn write_parent_if_changed(&self, widget: usize, parent: usize) -> Option<()> {
        if self.read_parent(widget)? == parent {
            return Some(());
        }
        self.write_parent(widget, parent)
    }

    fn write_border(&self, widget: usize, border: WidgetBorder) -> Option<()> {
        if !self.is_widget_like(widget) {
            return None;
        }
        unsafe {
            self.client
                .write_value::<WidgetBorder>(widget + TLBS_WIDGET_BORDER_OFFSET, border);
        }
        Some(())
    }

    fn write_border_if_changed(&self, widget: usize, border: WidgetBorder) -> Option<()> {
        if self.read_border(widget)? == border {
            return Some(());
        }
        self.write_border(widget, border)
    }

    fn set_visible(&self, widget: usize, visible: bool) -> Option<()> {
        if !self.is_widget_like(widget) {
            return None;
        }
        unsafe {
            self.client
                .write_value::<u8>(widget + TLBS_WIDGET_VISIBLE_OFFSET, u8::from(visible));
        }
        Some(())
    }

    fn set_visible_if_changed(&self, widget: usize, visible: bool) -> Option<()> {
        if self.is_visible(widget) == visible {
            return Some(());
        }
        self.set_visible(widget, visible)
    }

    fn set_handling_click(&self, widget: usize, handling_click: bool) -> Option<()> {
        if !self.is_widget_like(widget) {
            return None;
        }
        unsafe {
            self.client.write_value::<u8>(
                widget + TLBS_WIDGET_HANDLING_CLICK_OFFSET,
                u8::from(handling_click),
            );
        }
        Some(())
    }

    fn set_handling_click_if_changed(&self, widget: usize, handling_click: bool) -> Option<()> {
        if self
            .client
            .try_read_value::<u8>(widget + TLBS_WIDGET_HANDLING_CLICK_OFFSET)?
            == u8::from(handling_click)
        {
            return Some(());
        }
        self.set_handling_click(widget, handling_click)
    }

    fn is_visible(&self, widget: usize) -> bool {
        self.client
            .try_read_value::<u8>(widget + TLBS_WIDGET_VISIBLE_OFFSET)
            .unwrap_or_default()
            != 0
    }

    fn move_widget(&self, widget: usize, inc_x: i16, inc_y: i16) -> Option<()> {
        let mut border = self.read_border(widget)?;
        border.top_left_x = border.top_left_x.checked_add(inc_x)?;
        border.bot_right_x = border.bot_right_x.checked_add(inc_x)?;
        border.top_left_y = border.top_left_y.checked_add(inc_y)?;
        border.bot_right_y = border.bot_right_y.checked_add(inc_y)?;
        self.write_border(widget, border)
    }

    fn child_slots(&self, widget: usize) -> Option<Vec<usize>> {
        let Some(list) = self.child_list_info(widget)? else {
            return Some(Vec::new());
        };
        if list.length > MAX_CHILDREN {
            return None;
        }

        let mut children = Vec::with_capacity(list.length);
        for index in 0..list.length {
            children.push(
                self.client
                    .try_read_value::<usize>(list.items + index * size_of::<usize>())
                    .unwrap_or_default(),
            );
        }
        Some(children)
    }

    fn child_list_info(&self, widget: usize) -> Option<Option<ChildListInfo>> {
        let list = self
            .client
            .try_read_value::<usize>(widget + TLBS_WIDGET_CHILDREN_OFFSET)?;
        if list == 0 {
            return Some(None);
        }

        let length = self
            .client
            .try_read_value::<u32>(list + TLIST_LENGTH_OFFSET)? as usize;
        let capacity = self
            .client
            .try_read_value::<u32>(list + TLIST_CAPACITY_OFFSET)? as usize;
        if length > MAX_CHILDREN || capacity > MAX_CHILDREN || length > capacity {
            return None;
        }

        let items = self
            .client
            .try_read_value::<usize>(list + TLIST_ITEMS_OFFSET)?;
        if items == 0 && capacity != 0 {
            return None;
        }

        Some(Some(ChildListInfo {
            items,
            length,
            capacity,
        }))
    }

    fn remove_child_from_list_all(&self, parent: usize, child: usize) -> Option<()> {
        for _ in 0..MAX_CHILDREN.min(8) {
            if !self.remove_child_from_list_once(parent, child)? {
                return Some(());
            }
        }
        None
    }

    fn remove_child_from_list_once(&self, parent: usize, child: usize) -> Option<bool> {
        let Some(list) = self.child_list_info(parent)? else {
            return Some(false);
        };

        let mut found = None;
        for index in 0..list.length {
            let current = self
                .client
                .try_read_value::<usize>(list.items + index * size_of::<usize>())
                .unwrap_or_default();
            if current == child {
                found = Some(index);
                break;
            }
        }

        let Some(found) = found else {
            return Some(false);
        };

        unsafe {
            for index in found..list.length.saturating_sub(1) {
                let next = self
                    .client
                    .try_read_value::<usize>(list.items + (index + 1) * size_of::<usize>())
                    .unwrap_or_default();
                self.client
                    .write_value::<usize>(list.items + index * size_of::<usize>(), next);
            }
            if list.length > 0 {
                self.client
                    .write_value::<usize>(list.items + (list.length - 1) * size_of::<usize>(), 0);
                self.client.write_value::<u32>(
                    self.client
                        .try_read_value::<usize>(parent + TLBS_WIDGET_CHILDREN_OFFSET)?
                        + TLIST_LENGTH_OFFSET,
                    (list.length - 1) as u32,
                );
            }
        }

        Some(true)
    }

    fn append_child_to_list(&self, parent: usize, child: usize) -> Option<()> {
        if self
            .child_slots(parent)?
            .iter()
            .any(|existing| *existing == child)
        {
            return Some(());
        }

        let Some(list) = self.child_list_info(parent)? else {
            return None;
        };
        if list.length >= list.capacity || list.items == 0 {
            return None;
        }

        unsafe {
            self.client
                .write_value::<usize>(list.items + list.length * size_of::<usize>(), child);
            self.client.write_value::<u32>(
                self.client
                    .try_read_value::<usize>(parent + TLBS_WIDGET_CHILDREN_OFFSET)?
                    + TLIST_LENGTH_OFFSET,
                (list.length + 1) as u32,
            );
        }
        Some(())
    }

    fn child_count_in_list(&self, parent: usize, child: usize) -> Option<usize> {
        Some(
            self.child_slots(parent)?
                .iter()
                .filter(|existing| **existing == child)
                .count(),
        )
    }

    fn move_widget_under_parent(
        &self,
        child: usize,
        new_parent: usize,
        fallback_old_parent: usize,
    ) -> Option<()> {
        let current_parent = self.read_parent(child).unwrap_or_default();
        if current_parent != 0 && current_parent != new_parent {
            self.remove_child_from_list_all(current_parent, child)?;
        }
        if fallback_old_parent != 0
            && fallback_old_parent != current_parent
            && fallback_old_parent != new_parent
        {
            self.remove_child_from_list_all(fallback_old_parent, child)?;
        }

        let child_count = self.child_count_in_list(new_parent, child)?;
        if current_parent == new_parent && child_count == 1 {
            return Some(());
        }
        if child_count > 0 {
            self.remove_child_from_list_all(new_parent, child)?;
        }

        self.append_child_to_list(new_parent, child)?;
        self.write_parent_if_changed(child, new_parent)
    }

    fn main_skill_grid_metrics(
        &self,
        main_widget: usize,
        partner_widget: usize,
        pet_widget: usize,
    ) -> Option<CompanionSkillGridMetrics> {
        let mut slot_borders = Vec::new();
        for child in self.child_slots(main_widget)? {
            if child == 0 || child == partner_widget || child == pet_widget {
                continue;
            }
            if self.read_parent(child) != Some(main_widget) || !self.is_visible(child) {
                continue;
            }
            let border = self.read_border(child)?;
            if (30..=48).contains(&border.width()) && (30..=48).contains(&border.height()) {
                slot_borders.push(border);
            }
        }
        CompanionSkillGridMetrics::from_slot_borders(&slot_borders)
    }

    fn sync_main_shortcut_edit_label_overlays(
        &self,
        main_widget: usize,
        layout: &CompanionSkillColumnLayout,
    ) -> Option<()> {
        for child in self.child_slots(main_widget)? {
            if child == 0
                || self.read_parent(child) != Some(main_widget)
                || !self.is_main_shortcut_edit_label_overlay(child)
            {
                continue;
            }

            let border = self.read_border(child)?;
            self.write_local_border(
                child,
                0,
                0,
                border.width(),
                border.height().max(layout.main_after.height()),
            )?;
            self.sync_main_shortcut_edit_label_overlay_text_positions(child, layout)?;
            self.set_handling_click_if_changed(child, false)?;
        }
        Some(())
    }

    fn is_main_shortcut_edit_label_overlay(&self, widget: usize) -> bool {
        let Some(line_count) = self.companion_composite_label_line_count(widget) else {
            return false;
        };
        if line_count < MAIN_SHORTCUT_EDIT_LABEL_LINE_COUNT {
            return false;
        }

        let Some(border) = self.read_border(widget) else {
            return false;
        };
        border.width() > 400 && border.height() > 80
    }

    fn sync_companion_column_children(
        &self,
        widget: usize,
        layout: &CompanionSkillColumnLayout,
        label_mode: CompanionSkillLabelMode,
        active_slots: [bool; COMPANION_SKILL_SLOT_COUNT],
    ) -> Option<()> {
        let children = self.child_slots(widget)?;
        let mut skill_slots = self.companion_skill_slot_widgets(widget)?;
        let mut label_slots = Vec::with_capacity(COMPANION_SKILL_SLOT_COUNT);
        let mut composite_label_slots = Vec::with_capacity(1);

        for child in children {
            if child == 0 || self.read_parent(child) != Some(widget) {
                continue;
            }

            let border = self.read_border(child)?;
            if border.width() == layout.slot_width && border.height() == layout.slot_height {
                if skill_slots.len() < COMPANION_SKILL_SLOT_COUNT && !skill_slots.contains(&child) {
                    skill_slots.push(child);
                }
                continue;
            }

            if border.width() == layout.slot_width
                && border.height() > 0
                && border.height() <= layout.slot_height
                && label_slots.len() < COMPANION_SKILL_SLOT_COUNT
            {
                label_slots.push(child);
                continue;
            }

            if self.companion_composite_label_line_count(child) == Some(COMPANION_SKILL_SLOT_COUNT)
            {
                composite_label_slots.push(child);
                continue;
            }

            if border.width() > layout.slot_width
                || border.height() > layout.slot_height
                || border.width() <= 20
                || border.height() <= 20
            {
                let _ = self.set_visible_if_changed(child, false);
                let _ = self.set_handling_click_if_changed(child, false);
            }
        }

        for (index, child) in skill_slots.into_iter().enumerate() {
            let active = active_slots.get(index).copied().unwrap_or(false);
            self.write_local_border(
                child,
                0,
                layout.skill_slot_tops_bottom_to_top[index],
                layout.slot_width,
                layout.slot_height,
            )?;
            if !active {
                self.clear_inactive_companion_skill_slot(child)?;
            }
            self.set_visible_if_changed(child, true)?;
            self.set_handling_click_if_changed(child, active)?;
            match label_mode {
                CompanionSkillLabelMode::TopLevelWidgets => {
                    self.set_nested_skill_slot_label_children_visible(child, layout, false)?;
                }
                CompanionSkillLabelMode::CompositeTextLines => {
                    self.set_nested_skill_slot_label_children_visible(child, layout, false)?;
                }
            }
        }

        for (index, child) in label_slots.into_iter().enumerate() {
            let height = self.read_border(child)?.height();
            self.write_local_border(
                child,
                0,
                layout.skill_slot_tops_bottom_to_top[index],
                layout.slot_width,
                height,
            )?;
            self.set_visible_if_changed(
                child,
                label_mode == CompanionSkillLabelMode::TopLevelWidgets,
            )?;
            self.set_handling_click_if_changed(child, false)?;
        }

        for child in composite_label_slots.into_iter() {
            let height = layout
                .skill_slot_tops_bottom_to_top
                .first()
                .and_then(|top| top.checked_add(layout.slot_height))
                .unwrap_or(layout.slot_height);
            self.write_local_border(child, 0, 0, layout.slot_width, height)?;
            for (index, top) in layout.skill_slot_tops_bottom_to_top.iter().enumerate() {
                self.write_companion_label_line_position(child, index, 7, *top)?;
            }
            self.set_visible_if_changed(
                child,
                label_mode == CompanionSkillLabelMode::CompositeTextLines,
            )?;
            self.set_handling_click_if_changed(child, false)?;
        }

        Some(())
    }

    fn companion_skill_slot_widgets(&self, widget: usize) -> Option<Vec<usize>> {
        let mut slots = Vec::with_capacity(COMPANION_SKILL_SLOT_COUNT);
        for index in 0..COMPANION_SKILL_SLOT_COUNT {
            let slot = self.client.try_read_value::<usize>(
                widget + COMPANION_SKILL_SLOT_WIDGETS_OFFSET + index * size_of::<usize>(),
            )?;
            if slot != 0 && self.is_widget_like(slot) && !slots.contains(&slot) {
                slots.push(slot);
            }
        }
        Some(slots)
    }

    fn clear_inactive_companion_skill_slot(&self, skill_slot: usize) -> Option<()> {
        if !self.is_widget_like(skill_slot) {
            return None;
        }

        for index in 0..TNT_QUICK_SLOT_ITEM_COPY_DWORDS {
            let address = skill_slot + TNT_QUICK_SLOT_ITEM_COPY_OFFSET + index * size_of::<u32>();
            if self.client.try_read_value::<u32>(address)? != 0 {
                unsafe {
                    self.client.write_value::<u32>(address, 0);
                }
            }
        }

        Some(())
    }

    fn companion_composite_label_line_count(&self, labels: usize) -> Option<usize> {
        let line_count = self
            .client
            .try_read_value::<u16>(labels + LABELS_LINE_COUNT_OFFSET)?;
        let positions = self
            .client
            .try_read_value::<usize>(labels + LABELS_TEXT_POSITIONS_OFFSET)?;
        validated_composite_label_line_count(line_count, positions)
    }

    fn write_companion_label_line_position(
        &self,
        labels: usize,
        index: usize,
        x: i16,
        y: i16,
    ) -> Option<()> {
        let line_count = self.companion_composite_label_line_count(labels)?;
        if index >= line_count {
            return Some(());
        }

        let positions = self
            .client
            .try_read_value::<usize>(labels + LABELS_TEXT_POSITIONS_OFFSET)?;
        let mut position = self
            .client
            .try_read_value::<TextPosition>(positions + index * size_of::<TextPosition>())?;
        position.set_x(x);
        position.set_y(y);
        unsafe {
            self.client.write_value::<TextPosition>(
                positions + index * size_of::<TextPosition>(),
                position,
            );
        }
        Some(())
    }

    fn sync_main_shortcut_edit_label_overlay_text_positions(
        &self,
        labels: usize,
        layout: &CompanionSkillColumnLayout,
    ) -> Option<()> {
        let line_count = self.companion_composite_label_line_count(labels)?;
        if line_count < MAIN_SHORTCUT_EDIT_LABEL_LINE_COUNT {
            return Some(());
        }

        let positions = self
            .client
            .try_read_value::<usize>(labels + LABELS_TEXT_POSITIONS_OFFSET)?;
        let count = MAIN_SHORTCUT_EDIT_LABEL_LINE_COUNT.min(line_count);
        let mut min_x = i16::MAX;
        let mut min_y = i16::MAX;
        for index in 0..count {
            let position = self
                .client
                .try_read_value::<TextPosition>(positions + index * size_of::<TextPosition>())?;
            min_x = min_x.min(position.x());
            min_y = min_y.min(position.y());
        }

        let desired_min_x = self.desired_main_shortcut_label_min_x(layout)?;
        let desired_min_y =
            MAIN_SKILL_GRID_FIRST_SLOT_TOP.checked_add(MAIN_SHORTCUT_LABEL_INSET_Y)?;
        let delta_x = desired_min_x.checked_sub(min_x)?;
        let delta_y = desired_min_y.checked_sub(min_y)?;
        if delta_x == 0 && delta_y == 0 {
            return Some(());
        }

        for index in 0..count {
            let address = positions + index * size_of::<TextPosition>();
            let mut position = self.client.try_read_value::<TextPosition>(address)?;
            position.set_x(position.x().checked_add(delta_x)?);
            position.set_y(position.y().checked_add(delta_y)?);
            unsafe {
                self.client.write_value::<TextPosition>(address, position);
            }
        }
        Some(())
    }

    fn desired_main_shortcut_label_min_x(
        &self,
        layout: &CompanionSkillColumnLayout,
    ) -> Option<i16> {
        let column_step = layout
            .partner_container_after
            .top_left_x
            .checked_sub(layout.pet_container_after.top_left_x)?;
        let normal_first_slot_left = layout
            .pet_container_after
            .top_left_x
            .checked_add(column_step.checked_mul(COMPANION_SKILL_COLUMNS)?)?;
        normal_first_slot_left.checked_add(MAIN_SHORTCUT_LABEL_INSET_X)
    }

    fn set_nested_skill_slot_label_children_visible(
        &self,
        skill_slot: usize,
        layout: &CompanionSkillColumnLayout,
        visible: bool,
    ) -> Option<()> {
        for child in self.child_slots(skill_slot)? {
            if child == 0 || self.read_parent(child) != Some(skill_slot) {
                continue;
            }

            let border = self.read_border(child)?;
            if border.width() > 0
                && border.width() <= layout.slot_width
                && border.height() > 0
                && border.height() <= layout.slot_height
            {
                self.set_visible_if_changed(child, visible)?;
                self.set_handling_click_if_changed(child, false)?;
            }
        }
        Some(())
    }

    fn write_local_border(
        &self,
        widget: usize,
        left: i16,
        top: i16,
        width: i16,
        height: i16,
    ) -> Option<()> {
        self.write_border_if_changed(
            widget,
            WidgetBorder {
                top_left_x: left,
                top_left_y: top,
                bot_right_x: left.checked_add(width)?,
                bot_right_y: top.checked_add(height)?,
            },
        )
    }
}

impl CompanionSkillGridMetrics {
    fn from_slot_borders(slot_borders: &[WidgetBorder]) -> Option<Self> {
        if slot_borders.len() < 6 {
            return None;
        }

        let slot_width = most_common_i16(slot_borders.iter().map(|border| border.width()))?;
        let slot_height = most_common_i16(slot_borders.iter().map(|border| border.height()))?;
        let row_tops = sorted_unique_i16(slot_borders.iter().map(|border| border.top_left_y));
        if row_tops.len() < 3 {
            return None;
        }
        let row_step = smallest_positive_step(&row_tops)?;
        let first_slot_top = *row_tops.first()?;

        let anchor_row = row_tops
            .iter()
            .max_by_key(|top| {
                slot_borders
                    .iter()
                    .filter(|border| border.top_left_y == **top)
                    .count()
            })
            .copied()?;
        let anchor_lefts = sorted_unique_i16(
            slot_borders
                .iter()
                .filter(|border| border.top_left_y == anchor_row)
                .map(|border| border.top_left_x),
        );
        if anchor_lefts.len() < 3 {
            return None;
        }
        let column_step = smallest_positive_step(&anchor_lefts)?;
        let first_slot_left = slot_borders.iter().map(|border| border.top_left_x).min()?;

        Some(Self {
            first_slot_left,
            first_slot_top,
            column_step,
            row_step,
            slot_width,
            slot_height,
        })
    }
}

fn merged_left_columns_layout(
    main: WidgetBorder,
    metrics: CompanionSkillGridMetrics,
) -> Option<CompanionSkillColumnLayout> {
    if main.width() <= 0
        || main.height() <= 0
        || metrics.column_step <= 0
        || metrics.row_step <= 0
        || metrics.slot_width <= 0
        || metrics.slot_height <= 0
    {
        return None;
    }

    let reserved_columns_width =
        i32::from(metrics.column_step) * i32::from(COMPANION_SKILL_COLUMNS);
    let desired_first_slot_left =
        i32::from(MAIN_SKILL_GRID_FIRST_SLOT_LEFT) + reserved_columns_width;
    let desired_first_slot_top = i32::from(MAIN_SKILL_GRID_FIRST_SLOT_TOP);
    let main_after_left =
        i32::from(main.top_left_x) + i32::from(metrics.first_slot_left) - desired_first_slot_left;
    let main_after_top =
        i32::from(main.top_left_y) + i32::from(metrics.first_slot_top) - desired_first_slot_top;

    let main_after = WidgetBorder {
        top_left_x: i16_from_i32(main_after_left)?,
        top_left_y: i16_from_i32(main_after_top)?,
        bot_right_x: main.bot_right_x,
        bot_right_y: main.bot_right_y,
    };
    if main_after.width() <= 0 || main_after.height() <= 0 {
        return None;
    }

    let main_child_shift_x = i16_from_i32(i32::from(main.top_left_x) - main_after_left)?;
    let main_child_shift_y = i16_from_i32(i32::from(main.top_left_y) - main_after_top)?;
    let companion_top = MAIN_SKILL_GRID_FIRST_SLOT_TOP;
    let companion_height =
        i16_from_i32(i32::from(metrics.row_step) * 2 + i32::from(metrics.slot_height))?;
    let pet_left = MAIN_SKILL_GRID_FIRST_SLOT_LEFT;
    let partner_left = i16_from_i32(i32::from(pet_left) + i32::from(metrics.column_step))?;

    Some(CompanionSkillColumnLayout {
        main_after,
        main_child_shift_x,
        main_child_shift_y,
        pet_container_after: WidgetBorder {
            top_left_x: pet_left,
            top_left_y: companion_top,
            bot_right_x: pet_left.checked_add(metrics.slot_width)?,
            bot_right_y: companion_top.checked_add(companion_height)?,
        },
        partner_container_after: WidgetBorder {
            top_left_x: partner_left,
            top_left_y: companion_top,
            bot_right_x: partner_left.checked_add(metrics.slot_width)?,
            bot_right_y: companion_top.checked_add(companion_height)?,
        },
        skill_slot_tops_bottom_to_top: [
            i16_from_i32(i32::from(metrics.row_step) * 2)?,
            metrics.row_step,
            0,
        ],
        slot_width: metrics.slot_width,
        slot_height: metrics.slot_height,
    })
}

fn sorted_unique_i16(values: impl Iterator<Item = i16>) -> Vec<i16> {
    let mut values = values.collect::<Vec<_>>();
    values.sort_unstable();
    values.dedup();
    values
}

fn smallest_positive_step(values: &[i16]) -> Option<i16> {
    values
        .windows(2)
        .filter_map(|pair| pair[1].checked_sub(pair[0]))
        .filter(|step| *step > 0)
        .min()
}

fn most_common_i16(values: impl Iterator<Item = i16>) -> Option<i16> {
    let mut counts = BTreeMap::new();
    for value in values {
        *counts.entry(value).or_insert(0usize) += 1;
    }
    counts
        .into_iter()
        .max_by_key(|(_, count)| *count)
        .map(|(value, _)| value)
}

fn i16_from_i32(value: i32) -> Option<i16> {
    i16::try_from(value).ok()
}

#[cfg(test)]
mod companion_skill_bar_tests {
    use super::{CompanionSkillGridMetrics, WidgetBorder, merged_left_columns_layout};

    fn production_source() -> String {
        let source = include_str!("ui.rs");
        source
            .split("#[cfg(test)]")
            .next()
            .unwrap_or(source)
            .replace("\r\n", "\n")
    }

    #[test]
    fn companion_skill_bar_merge_expands_main_bar_left_for_pet_and_partner_columns() {
        let main = WidgetBorder {
            top_left_x: 450,
            top_left_y: 607,
            bot_right_x: 880,
            bot_right_y: 760,
        };
        let metrics = CompanionSkillGridMetrics {
            first_slot_left: 2,
            first_slot_top: 29,
            column_step: 41,
            row_step: 42,
            slot_width: 40,
            slot_height: 40,
        };

        let layout =
            merged_left_columns_layout(main, metrics).expect("live layout should be valid");

        assert_eq!(
            layout.main_after,
            WidgetBorder {
                top_left_x: 368,
                top_left_y: 607,
                bot_right_x: 880,
                bot_right_y: 760,
            }
        );
        assert_eq!(layout.main_child_shift_x, 82);
        assert_eq!(layout.main_child_shift_y, 0);
        assert_eq!(
            layout.pet_container_after,
            WidgetBorder {
                top_left_x: 2,
                top_left_y: 29,
                bot_right_x: 42,
                bot_right_y: 153,
            }
        );
        assert_eq!(
            layout.partner_container_after,
            WidgetBorder {
                top_left_x: 43,
                top_left_y: 29,
                bot_right_x: 83,
                bot_right_y: 153,
            }
        );
        assert_eq!(layout.skill_slot_tops_bottom_to_top, [84, 42, 0]);
    }

    #[test]
    fn companion_skill_bar_merge_is_idempotent_after_main_slots_are_shifted() {
        let main = WidgetBorder {
            top_left_x: 309,
            top_left_y: 587,
            bot_right_x: 821,
            bot_right_y: 740,
        };
        let metrics = CompanionSkillGridMetrics {
            first_slot_left: 84,
            first_slot_top: 29,
            column_step: 41,
            row_step: 42,
            slot_width: 40,
            slot_height: 40,
        };

        let layout =
            merged_left_columns_layout(main, metrics).expect("live layout should be valid");

        assert_eq!(layout.main_after, main);
        assert_eq!(layout.main_child_shift_x, 0);
        assert_eq!(layout.main_child_shift_y, 0);
        assert_eq!(
            layout.pet_container_after,
            WidgetBorder {
                top_left_x: 2,
                top_left_y: 29,
                bot_right_x: 42,
                bot_right_y: 153,
            }
        );
        assert_eq!(
            layout.partner_container_after,
            WidgetBorder {
                top_left_x: 43,
                top_left_y: 29,
                bot_right_x: 83,
                bot_right_y: 153,
            }
        );
    }

    #[test]
    fn companion_skill_bar_merge_restores_main_rows_after_old_fourth_row_layout() {
        let main = WidgetBorder {
            top_left_x: 450,
            top_left_y: 594,
            bot_right_x: 880,
            bot_right_y: 760,
        };
        let metrics = CompanionSkillGridMetrics {
            first_slot_left: 2,
            first_slot_top: 42,
            column_step: 41,
            row_step: 42,
            slot_width: 40,
            slot_height: 40,
        };

        let layout =
            merged_left_columns_layout(main, metrics).expect("live layout should be valid");

        assert_eq!(
            layout.main_after,
            WidgetBorder {
                top_left_x: 368,
                top_left_y: 607,
                bot_right_x: 880,
                bot_right_y: 760,
            }
        );
        assert_eq!(layout.main_child_shift_x, 82);
        assert_eq!(layout.main_child_shift_y, -13);
    }

    #[test]
    fn companion_skill_bar_merge_keeps_reparent_and_label_sync_idempotent() {
        let production_source = production_source();
        assert!(
            production_source.contains("child_count_in_list"),
            "reparenting must inspect the target list before removing/appending companion widgets",
        );
        assert!(
            production_source.contains("if current_parent == new_parent && child_count == 1"),
            "already-merged companion widgets must not be removed and re-appended every sync",
        );
        assert!(
            production_source.contains("set_nested_skill_slot_label_children_visible"),
            "partner labels live under the skill slot widgets and must be made visible after the vertical merge",
        );
        assert!(
            production_source.contains("border.width() > layout.slot_width")
                && production_source.contains("border.height() > layout.slot_height"),
            "the old horizontal partner label overlay must be hidden after moving to vertical columns",
        );
    }

    #[test]
    fn companion_skill_bar_merge_uses_explicit_pet_and_partner_label_modes() {
        let production_source = production_source();

        assert!(
            production_source.contains("enum CompanionSkillLabelMode"),
            "pet labels and partner labels have different widget ownership and must not be inferred from child counts",
        );
        assert!(
            production_source.contains("pet_widget,\n            &layout,\n            CompanionSkillLabelMode::TopLevelWidgets"),
            "pet skill keybind labels live as top-level widgets in the pet skill container",
        );
        assert!(
            production_source
                .contains("partner_widget,\n            &layout,\n            CompanionSkillLabelMode::CompositeTextLines"),
            "partner skill keybind labels live in the stock composite labels widget, not in the slot cooldown children",
        );
        assert!(
            production_source
                .contains("set_nested_skill_slot_label_children_visible(child, layout, false)")
                && production_source.contains("write_companion_label_line_position"),
            "the merged partner column must hide the nested timer labels and reposition the original keybind text lines",
        );
    }

    #[test]
    fn companion_skill_bar_merge_does_not_double_shift_main_shortcut_edit_labels() {
        let production_source = production_source();

        assert!(
            production_source.contains("is_main_shortcut_edit_label_overlay"),
            "the stock shortcut-change label overlay has its own text positions and must be identified explicitly",
        );
        assert!(
            production_source.contains("self.is_main_shortcut_edit_label_overlay(child)"),
            "main child shifting must skip the edit-mode label overlay to avoid moving shortcut labels two columns right",
        );
        assert!(
            production_source.contains("sync_main_shortcut_edit_label_overlays"),
            "already-shifted edit label overlays must be restored to the merged main bar origin",
        );
        assert!(
            production_source.contains("sync_main_shortcut_edit_label_overlay_text_positions"),
            "main shortcut labels must be realigned with the shifted main slots, not left over the companion columns",
        );
        assert!(
            production_source.contains("desired_main_shortcut_label_min_x"),
            "shortcut label repair must be deterministic and idempotent across repeated syncs",
        );
    }

    #[test]
    fn companion_skill_bar_merge_grows_main_shortcut_label_overlay_to_full_bar_height() {
        let production_source = production_source();
        let sync_function = production_source
            .split("fn sync_main_shortcut_edit_label_overlays(")
            .nth(1)
            .and_then(|tail| tail.split("fn is_main_shortcut_edit_label_overlay").next())
            .expect("shortcut label overlay sync should exist");

        assert!(
            sync_function.contains("layout.main_after.height()"),
            "the stock shortcut label overlay is shorter than the merged bar and clips bottom-row labels unless it is grown to the full main skillbar height",
        );
    }

    #[test]
    fn companion_skill_bar_merge_keeps_empty_companion_columns_visible() {
        let production_source = production_source();

        assert!(
            production_source.contains("pub struct CompanionSkillSlotActivity")
                && production_source.contains("sync_merged_layout_with_slots"),
            "the merge must use packet-derived slot activity instead of stale stock pet/partner visibility",
        );
        assert!(
            production_source.contains("self.set_visible_if_changed(pet_widget, true)?;")
                && production_source
                    .contains("self.set_visible_if_changed(partner_widget, true)?;"),
            "the two left companion columns must stay visible as empty slots while stock pet/partner state is inactive",
        );
        assert!(
            production_source.contains("active_slots: [bool; COMPANION_SKILL_SLOT_COUNT]"),
            "companion child sync must know each slot's packet-derived active state before enabling actions",
        );
        assert!(
            production_source.contains("self.set_handling_click_if_changed(child, active)?;"),
            "inactive companion slots must remain visible but not clickable/use stale pet or partner actions",
        );
        assert!(
            !production_source.contains("if !active {\n            for child in children"),
            "inactive companion columns must not hide every child; that makes slots disappear on map changes",
        );
    }

    #[test]
    fn companion_skill_bar_merge_does_not_depend_on_transient_companion_dimensions() {
        let production_source = production_source();
        let sync_function = production_source
            .split("pub fn sync_merged_layout(&self) -> Option<CompanionSkillBarLayoutResult> {")
            .nth(1)
            .and_then(|tail| tail.split("fn resolve_live_widget").next())
            .expect("sync_merged_layout should exist");

        assert!(
            sync_function.contains("main_before.width() <= 0")
                && sync_function.contains("main_before.height() <= 0"),
            "main skillbar dimensions are the stable anchor for the merged layout",
        );
        assert!(
            !sync_function.contains("partner_before.width() <= 0")
                && !sync_function.contains("partner_before.height() <= 0")
                && !sync_function.contains("pet_before.width() <= 0")
                && !sync_function.contains("pet_before.height() <= 0"),
            "partner/pet bars can be zero-sized while the client refreshes SP skills; the merged empty columns must not disappear",
        );
    }

    #[test]
    fn companion_skill_bar_merge_uses_fixed_stock_slot_pointers_and_clears_inactive_icons() {
        let production_source = production_source();

        assert!(
            production_source.contains("COMPANION_SKILL_SLOT_WIDGETS_OFFSET: usize = 0xCC"),
            "Ghidra shows partner and pet skill bars own three stable TNTQuickSlotWidget pointers at bar + 0xCC",
        );
        assert!(
            production_source.contains("TNT_QUICK_SLOT_ITEM_COPY_OFFSET: usize = 0xB0"),
            "inactive companion cells must clear the copied TNTQuickSlotWidget skill record at slot + 0xB0",
        );
        assert!(
            production_source.contains("fn companion_skill_slot_widgets"),
            "slot collection must use the fixed stock slot pointer table instead of only child visibility/size",
        );
        assert!(
            production_source.contains("fn clear_inactive_companion_skill_slot"),
            "forced-visible empty cells must clear stale pet/partner icons from inactive stock quickslot widgets",
        );
    }

    #[test]
    fn companion_skill_bar_merge_never_dereferences_encoded_quickslot_copy_pointer() {
        let production_source = production_source();

        assert!(
            !production_source.contains("fn repair_active_partner_skill_slot"),
            "Ghidra shows stock FUN_00627a48 passes slot + 0xB0 to FUN_0072f2b8, which XOR-decrypts the pointer before dereferencing it; SDK code must not read/write through that encoded value directly",
        );
        assert!(
            !production_source
                .contains("try_read_value::<usize>(skill_slot + TNT_QUICK_SLOT_ITEM_COPY_OFFSET)"),
            "slot + 0xB0 is an encoded quickslot-copy pointer, not a stable plain pointer for SDK dereference",
        );
    }

    #[test]
    fn companion_skill_bar_merge_preserves_live_base_partner_skill_slots() {
        let production_source = production_source();
        let slot_sync = production_source
            .split("for (index, child) in skill_slots.into_iter().enumerate()")
            .nth(1)
            .and_then(|tail| tail.split("for (index, child) in label_slots").next())
            .expect("companion skill slot sync loop should exist");

        assert!(
            !production_source.contains("fn companion_skill_slot_has_content"),
            "slot activity must come from pski/dpski/petski packet state; copied quickslot content is stale after partner removal or SP untransform"
        );
        assert!(
            !slot_sync.contains("companion_skill_slot_has_content"),
            "inactive packet slots must not be kept clickable because the old TNTQuickSlotWidget copy still has an icon"
        );
        assert!(
            slot_sync.contains("let active = active_slots.get(index).copied().unwrap_or(false);"),
            "packet-derived slot state must be the single source of truth so pski replaces old SP slots and dpski clears removed partners"
        );
    }

    #[test]
    fn companion_skill_bar_merge_preserves_no_sp_partner_cast_ids_for_skill_info() {
        let production_source = production_source();

        assert!(
            !production_source.contains("TNT_QUICK_SLOT_PARTNER_SKILL_SLOT_OFFSET"),
            "action + 0x18 is also the base partner cast id used by the Skill Info window; the SDK must not rewrite it"
        );
        assert!(
            !production_source.contains("slot_index as u16"),
            "quicklist/server slot normalization belongs at the u_ps packet boundary, not in the shared client action data"
        );
    }
}

#[derive(Clone)]
pub struct FtptGaugeBindings {
    client: Arc<VerifiedClient>,
}

impl FtptGaugeBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn patch_holy_style_dynamic_max(
        &self,
        type2_max_literal_address: usize,
    ) -> Option<FtptGaugePatchResult> {
        const PATCHES: [ExactBytePatch; 7] = [
            ExactBytePatch {
                symbol: SYMBOL_FTPT_TYPE2_PUSH_MAX_ARG_PATCH,
                expected: &FTPT_TYPE2_PUSH_ZERO_BYTES,
                desired: &FTPT_TYPE2_PUSH_MAX_ARG_BYTES,
                scan_expected_window: &FTPT_TYPE2_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_TYPE2_DESIRED_WINDOW,
                scan_patch_offset: FTPT_TYPE2_SCAN_PATCH_OFFSET,
            },
            ExactBytePatch {
                symbol: SYMBOL_FTPT_TYPE2_MAIN_MAX_SOURCE_PATCH,
                expected: &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
                desired: &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
                scan_expected_window: &FTPT_TYPE2_MAIN_MAX_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_TYPE2_MAIN_MAX_DESIRED_WINDOW,
                scan_patch_offset: FTPT_TYPE2_MAIN_MAX_SCAN_PATCH_OFFSET,
            },
            ExactBytePatch {
                symbol: SYMBOL_FTPT_HOLY_STYLE_MAX_SOURCE_PATCH,
                expected: &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
                desired: &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
                scan_expected_window: &FTPT_HOLY_STYLE_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_HOLY_STYLE_DESIRED_WINDOW,
                scan_patch_offset: FTPT_HOLY_STYLE_SCAN_PATCH_OFFSET,
            },
            ExactBytePatch {
                symbol: SYMBOL_FTPT_VISIBLE_C0_MAX_SOURCE_PATCH,
                expected: &FTPT_VISIBLE_FIXED_MAX_BYTES,
                desired: &FTPT_VISIBLE_C0_PACKET_MAX_BYTES,
                scan_expected_window: &FTPT_VISIBLE_C0_MAX_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_VISIBLE_C0_MAX_DESIRED_WINDOW,
                scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
            },
            ExactBytePatch {
                symbol: SYMBOL_FTPT_VISIBLE_C0_VALUE_SOURCE_PATCH,
                expected: &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                desired: &FTPT_VISIBLE_C0_PACKET_VALUE_BYTES,
                scan_expected_window: &FTPT_VISIBLE_C0_VALUE_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_VISIBLE_C0_VALUE_DESIRED_WINDOW,
                scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
            },
            ExactBytePatch {
                symbol: SYMBOL_FTPT_VISIBLE_B0_MAX_SOURCE_PATCH,
                expected: &FTPT_VISIBLE_FIXED_MAX_BYTES,
                desired: &FTPT_VISIBLE_B0_PACKET_MAX_BYTES,
                scan_expected_window: &FTPT_VISIBLE_B0_MAX_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_VISIBLE_B0_MAX_DESIRED_WINDOW,
                scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
            },
            ExactBytePatch {
                symbol: SYMBOL_FTPT_VISIBLE_B0_VALUE_SOURCE_PATCH,
                expected: &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                desired: &FTPT_VISIBLE_B0_PACKET_VALUE_BYTES,
                scan_expected_window: &FTPT_VISIBLE_B0_VALUE_EXPECTED_WINDOW,
                scan_desired_window: &FTPT_VISIBLE_B0_VALUE_DESIRED_WINDOW,
                scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
            },
        ];
        const ADDRESS_PATCHES: [ImmediateAddressPatch; 2] = [
            ImmediateAddressPatch {
                symbol: SYMBOL_FTPT_TYPE2_TEXT_MAX_LITERAL_PUSH_PATCH,
                opcode: FTPT_TYPE2_TEXT_LITERAL_PUSH_OPCODE,
                expected_address: FTPT_TYPE2_TEXT_LITERAL_ADDRESS,
                scan_expected_window: &FTPT_TYPE2_TEXT_LITERAL_PUSH_EXPECTED_WINDOW,
                scan_patch_offset: FTPT_TYPE2_TEXT_LITERAL_PUSH_SCAN_PATCH_OFFSET,
            },
            ImmediateAddressPatch {
                symbol: SYMBOL_FTPT_TYPE2_TEXT_MAX_LITERAL_CONCAT_PATCH,
                opcode: FTPT_TYPE2_TEXT_LITERAL_MOV_EDX_OPCODE,
                expected_address: FTPT_TYPE2_TEXT_LITERAL_ADDRESS,
                scan_expected_window: &FTPT_TYPE2_TEXT_LITERAL_CONCAT_EXPECTED_WINDOW,
                scan_patch_offset: FTPT_TYPE2_TEXT_LITERAL_CONCAT_SCAN_PATCH_OFFSET,
            },
        ];
        let type2_max_literal_address = u32::try_from(type2_max_literal_address).ok()?;

        let mut pending = Vec::with_capacity(PATCHES.len());
        let mut pending_address_patches = Vec::with_capacity(ADDRESS_PATCHES.len());
        let mut already_patched_count = 0usize;
        for patch in PATCHES {
            let (address, state) = self.resolve_patch_address(patch)?;
            match state {
                ExactBytePatchState::Patch => pending.push((address, patch.desired)),
                ExactBytePatchState::AlreadyPatched => already_patched_count += 1,
            }
        }
        for patch in ADDRESS_PATCHES {
            let (address, state) =
                self.resolve_immediate_address_patch(patch, type2_max_literal_address)?;
            match state {
                ExactBytePatchState::Patch => pending_address_patches.push((
                    address,
                    build_immediate_address_patch_bytes(patch.opcode, type2_max_literal_address),
                )),
                ExactBytePatchState::AlreadyPatched => already_patched_count += 1,
            }
        }

        let mut patched_count = 0usize;
        for (address, desired) in pending {
            if !unsafe { patch_memory(address, desired) } {
                return None;
            }
            patched_count += 1;
        }
        for (address, desired) in pending_address_patches {
            if !unsafe { patch_memory(address, &desired) } {
                return None;
            }
            patched_count += 1;
        }

        Some(FtptGaugePatchResult {
            patched_count,
            already_patched_count,
        })
    }

    fn resolve_patch_address(&self, patch: ExactBytePatch) -> Option<(usize, ExactBytePatchState)> {
        if let Some(address) = self.client.resolve_symbol_location_encoded(patch.symbol) {
            if let Some(current) = self.read_current_patch_bytes(address, patch.expected.len()) {
                if let Some(state) =
                    classify_exact_byte_patch(&current, patch.expected, patch.desired)
                {
                    return Some((address, state));
                }
            }
        }

        let base_address = self.client.executable.base_address;
        let image = self
            .client
            .image_slice(base_address, self.client.executable.image_size as usize)?;
        let (offset, state) = find_exact_byte_patch_window(image, patch)?;
        Some((base_address + offset, state))
    }

    fn resolve_immediate_address_patch(
        &self,
        patch: ImmediateAddressPatch,
        desired_address: u32,
    ) -> Option<(usize, ExactBytePatchState)> {
        if let Some(address) = self.client.resolve_symbol_location_encoded(patch.symbol) {
            if let Some(current) =
                self.read_current_patch_bytes(address, FTPT_TYPE2_TEXT_LITERAL_PATCH_LEN)
            {
                if let Some(state) =
                    classify_immediate_address_patch(&current, patch, desired_address)
                {
                    return Some((address, state));
                }
            }
        }

        let base_address = self.client.executable.base_address;
        let image = self
            .client
            .image_slice(base_address, self.client.executable.image_size as usize)?;
        let (offset, state) = find_immediate_address_patch_window(image, patch, desired_address)?;
        Some((base_address + offset, state))
    }

    fn read_current_patch_bytes(&self, address: usize, len: usize) -> Option<Vec<u8>> {
        let mut current = Vec::with_capacity(len);
        for index in 0..len {
            current.push(self.client.try_read_value::<u8>(address + index)?);
        }
        Some(current)
    }
}

#[derive(Clone)]
pub struct SelfServerVisibilityLabelBindings {
    client: Arc<VerifiedClient>,
}

impl SelfServerVisibilityLabelBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn patch_bottom_label_clear_branch(&self) -> Option<SelfServerVisibilityLabelPatchResult> {
        let address = self
            .client
            .resolve_symbol_location_encoded(SYMBOL_SELF_SERVER_VISIBILITY_LABEL_BRANCH)?;
        let mut current = [0u8; SELF_SERVER_VISIBILITY_LABEL_BRANCH_EXPECTED_BYTES.len()];
        for (index, slot) in current.iter_mut().enumerate() {
            *slot = self.client.try_read_value::<u8>(address + index)?;
        }

        match classify_exact_byte_patch(
            &current,
            &SELF_SERVER_VISIBILITY_LABEL_BRANCH_EXPECTED_BYTES,
            &SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES,
        )? {
            ExactBytePatchState::Patch => {
                if !unsafe {
                    patch_memory(address, &SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES)
                } {
                    return None;
                }
                Some(SelfServerVisibilityLabelPatchResult {
                    patched_count: 1,
                    already_patched_count: 0,
                })
            }
            ExactBytePatchState::AlreadyPatched => Some(SelfServerVisibilityLabelPatchResult {
                patched_count: 0,
                already_patched_count: 1,
            }),
        }
    }
}

fn find_upgrade_guri_bar_duration_patch_offsets(
    image: &[u8],
    desired_ms: u32,
) -> UpgradeGuriBarDurationPatchOffsets {
    let mut result = UpgradeGuriBarDurationPatchOffsets::default();
    let mut cursor = 0usize;
    let pattern_len = UPGRADE_GURI_DURATION_PREFIX.len() + size_of::<u32>() + 1;

    while let Some(relative_literal_offset) =
        find_next_subslice(&image[cursor..], UPGRADE_GURI_PACKET_LITERAL)
    {
        let literal_offset = cursor + relative_literal_offset;
        if literal_offset >= pattern_len {
            let window_start = literal_offset.saturating_sub(UPGRADE_GURI_BAR_SCAN_BACK);
            let window_end = literal_offset - pattern_len;
            for candidate in window_start..=window_end {
                if image.get(candidate..candidate + UPGRADE_GURI_DURATION_PREFIX.len())
                    != Some(UPGRADE_GURI_DURATION_PREFIX)
                {
                    continue;
                }

                let immediate_offset = candidate + UPGRADE_GURI_DURATION_PREFIX.len();
                let tail_offset = immediate_offset + size_of::<u32>();
                if !is_upgrade_guri_bar_duration_tail(image.get(tail_offset).copied()) {
                    continue;
                }

                let current_ms = u32::from_le_bytes([
                    image[immediate_offset],
                    image[immediate_offset + 1],
                    image[immediate_offset + 2],
                    image[immediate_offset + 3],
                ]);
                if current_ms == desired_ms {
                    result.already_patched_count += 1;
                } else if current_ms == UPGRADE_GURI_BAR_EXPECTED_MS {
                    result.patch_offsets.push(immediate_offset);
                }
            }
        }

        cursor = literal_offset + UPGRADE_GURI_PACKET_LITERAL.len();
    }

    result.patch_offsets.sort_unstable();
    result.patch_offsets.dedup();
    result
}

fn is_upgrade_guri_bar_duration_tail(opcode: Option<u8>) -> bool {
    matches!(opcode, Some(0x50..=0x57 | 0x68 | 0x6A))
}

fn classify_exact_byte_patch(
    current: &[u8],
    expected: &[u8],
    desired: &[u8],
) -> Option<ExactBytePatchState> {
    if current.len() != expected.len() || expected.len() != desired.len() {
        return None;
    }
    if current == desired {
        return Some(ExactBytePatchState::AlreadyPatched);
    }
    if current == expected {
        return Some(ExactBytePatchState::Patch);
    }
    None
}

fn build_immediate_address_patch_bytes(
    opcode: u8,
    address: u32,
) -> [u8; FTPT_TYPE2_TEXT_LITERAL_PATCH_LEN] {
    let address = address.to_le_bytes();
    [opcode, address[0], address[1], address[2], address[3]]
}

fn build_immediate_address_patch_window(
    patch: ImmediateAddressPatch,
    desired_address: u32,
) -> Option<Vec<u8>> {
    let patch_end = patch
        .scan_patch_offset
        .checked_add(FTPT_TYPE2_TEXT_LITERAL_PATCH_LEN)?;
    if patch_end > patch.scan_expected_window.len() {
        return None;
    }

    let mut window = patch.scan_expected_window.to_vec();
    let desired = build_immediate_address_patch_bytes(patch.opcode, desired_address);
    window[patch.scan_patch_offset..patch_end].copy_from_slice(&desired);
    Some(window)
}

fn classify_immediate_address_patch(
    current: &[u8],
    patch: ImmediateAddressPatch,
    desired_address: u32,
) -> Option<ExactBytePatchState> {
    if current.len() != FTPT_TYPE2_TEXT_LITERAL_PATCH_LEN
        || current.first().copied()? != patch.opcode
    {
        return None;
    }

    let current_address = u32::from_le_bytes([current[1], current[2], current[3], current[4]]);
    if current_address == desired_address {
        return Some(ExactBytePatchState::AlreadyPatched);
    }
    if current_address == patch.expected_address {
        return Some(ExactBytePatchState::Patch);
    }
    None
}

fn find_exact_byte_patch_window(
    image: &[u8],
    patch: ExactBytePatch,
) -> Option<(usize, ExactBytePatchState)> {
    let mut found = None;
    for (window, state) in [
        (patch.scan_expected_window, ExactBytePatchState::Patch),
        (
            patch.scan_desired_window,
            ExactBytePatchState::AlreadyPatched,
        ),
    ] {
        let mut cursor = 0usize;
        while let Some(relative_offset) = find_next_subslice(&image[cursor..], window) {
            let patch_offset = cursor + relative_offset + patch.scan_patch_offset;
            if found.replace((patch_offset, state)).is_some() {
                return None;
            }
            cursor += relative_offset + 1;
        }
    }

    found
}

fn find_immediate_address_patch_window(
    image: &[u8],
    patch: ImmediateAddressPatch,
    desired_address: u32,
) -> Option<(usize, ExactBytePatchState)> {
    let desired_window = build_immediate_address_patch_window(patch, desired_address)?;
    let mut found = None;
    for (window, state) in [
        (patch.scan_expected_window, ExactBytePatchState::Patch),
        (&desired_window[..], ExactBytePatchState::AlreadyPatched),
    ] {
        let mut cursor = 0usize;
        while let Some(relative_offset) = find_next_subslice(&image[cursor..], window) {
            let patch_offset = cursor + relative_offset + patch.scan_patch_offset;
            if found.replace((patch_offset, state)).is_some() {
                return None;
            }
            cursor += relative_offset + 1;
        }
    }

    found
}

fn find_next_subslice(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    if needle.is_empty() {
        return None;
    }
    if needle.len() == 1 {
        return memchr::memchr(needle[0], haystack);
    }

    let anchor_index = needle.len() - 1;
    let anchor = needle[anchor_index];
    let mut cursor = anchor_index;
    while cursor < haystack.len() {
        let anchor_offset = memchr::memchr(anchor, &haystack[cursor..])?;
        let anchor_position = cursor + anchor_offset;
        let start = anchor_position - anchor_index;
        let end = start + needle.len();
        if end <= haystack.len() && &haystack[start..end] == needle {
            return Some(start);
        }
        cursor = anchor_position + 1;
    }

    None
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Utf16LiteralPatchState {
    Patched,
    AlreadyPatched,
}

const STANDARD_INFO_DEFAULT_WIDTH: i16 = 0x251;
const STANDARD_INFO_ORIG_BASE_OFFSET: i16 = 0x1D;
const STANDARD_INFO_LEFT_SECTION_GROW_X: i16 = 40;
const STANDARD_INFO_MAIN_SHIFT_X: i16 = 80 + STANDARD_INFO_LEFT_SECTION_GROW_X;
const STANDARD_INFO_CENTER_PANEL_SHIFT_X: i16 = STANDARD_INFO_LEFT_SECTION_GROW_X;
const STANDARD_INFO_CENTER_PANEL_GROW_X: i16 = 116;
const STANDARD_INFO_RIGHT_SECTION_SHIFT_X: i16 =
    STANDARD_INFO_CENTER_PANEL_SHIFT_X + STANDARD_INFO_CENTER_PANEL_GROW_X;
const STANDARD_INFO_TEXT_POSITION_SHIFT_X: i16 =
    STANDARD_INFO_CENTER_PANEL_SHIFT_X + (STANDARD_INFO_CENTER_PANEL_GROW_X / 2);
const STANDARD_INFO_CHROME_RIGHT_EDGE_TOLERANCE: i16 = 16;
const STANDARD_INFO_TOP_CHROME_MAX_Y: i16 = 4;
const STANDARD_INFO_TOP_CHROME_MAX_HEIGHT: i16 = 24;
const STANDARD_INFO_BOTTOM_CHROME_MAX_HEIGHT: i16 = 48;
const STANDARD_INFO_BOTTOM_CHROME_BOTTOM_BAND: i16 = 64;
const STANDARD_INFO_BOTTOM_CHROME_MIN_WIDTH: i16 = STANDARD_INFO_DEFAULT_WIDTH / 2;
const STANDARD_INFO_CLOSE_BUTTON_OFFSET: usize = 0xC8;
const STANDARD_INFO_QUESTION_BUTTON_OFFSET: usize = 0xCC;
const STANDARD_INFO_COLORED_LABELS_OFFSET: usize = 0xE8;
const STANDARD_INFO_PLAYER_INFO_LABELS_OFFSET: usize = 0xEC;
const STANDARD_INFO_LEFT_SECTION_HEADER_WIDGETS_OFFSET: usize = 0xD4;
const STANDARD_INFO_LEFT_STATS_PANEL_OFFSET: usize = 0x180;
const STANDARD_INFO_EQUIPMENT_WIDGETS_OFFSET: usize = 0xF0;
const STANDARD_INFO_LEFT_PANEL_OFFSET: usize = 0xA214;
const STANDARD_INFO_CENTER_PANEL_OFFSET: usize = 0xA218;
const STANDARD_INFO_RIGHT_PANEL_OFFSET: usize = 0xA21C;
const STANDARD_INFO_SP_GLOW_EFFECT1_OFFSET: usize = 0xA224;
const STANDARD_INFO_SP_GLOW_EFFECT2_OFFSET: usize = 0xA228;
const STANDARD_INFO_PLAYER_STAT_ICONS_OFFSET: usize = 0x248;
const STANDARD_INFO_PARTNER_INFO_LABELS_OFFSET: usize = 0x334;
const STANDARD_INFO_PARTNER_EQUIPMENT_ICONS_OFFSET: usize = 0x338;
const STANDARD_INFO_PARTNER_TOP_WIDGETS_OFFSET: usize = 0x340;
const STANDARD_INFO_PARTNER_EQUIPMENT_PANELS_OFFSET: usize = 0x358;
const STANDARD_INFO_PARTNER_LOWER_RIGHT_ICONS_OFFSET: usize = 0x390;
const STANDARD_INFO_PARTNER_RIGHT_PANELS_OFFSET: usize = 0x420;
const STANDARD_INFO_PARTNER_SPECIALIST_ICONS_OFFSET: usize = 0x448;
const STANDARD_INFO_PARTNER_RIGHT_VALUE_LABELS_OFFSET: usize = 0x488;
const STANDARD_INFO_PARTNER_DROPDOWN_BUTTONS_OFFSET: usize = 0x49C;
const STANDARD_INFO_PARTNER_DROPDOWN_ARROW_OFFSET: usize = 0x4AC;
const STANDARD_INFO_PARTNER_RIGHT_BUTTONS_OFFSET: usize = 0x4B4;
const STANDARD_INFO_PARTNER_RIGHT_COLUMN_ICONS_OFFSET: usize = 0x544;
const STANDARD_INFO_PARTNER_LOWER_RIGHT_BUTTONS_OFFSET: usize = 0x5A4;
const STANDARD_INFO_PARTNER_UPPER_RIGHT_ICONS_OFFSET: usize = 0x634;
const STANDARD_INFO_PARTNER_SKILL_ICONS_OFFSET: usize = 0x694;
const STANDARD_INFO_PARTNER_STAT_ICONS_OFFSET: usize = 0x6F4;
const STANDARD_INFO_PET_INFO_LABELS_OFFSET: usize = 0x72C;
const STANDARD_INFO_PET_STAT_ICONS_OFFSET: usize = 0x734;

const LABELS_LINE_COUNT_OFFSET: usize = 0x72;
const LABELS_TEXT_POSITIONS_OFFSET: usize = 0x8C;
const MAX_COMPOSITE_LABEL_LINE_COUNT: u16 = 64;

const STANDARD_INFO_PLAYER_RESISTANCE_ICON_START_INDEX: usize = 11;
const STANDARD_INFO_PLAYER_STAT_ICON_COUNT_BEFORE_RESISTANCE: usize = 11;
const STANDARD_INFO_PARTNER_RESISTANCE_ICON_START_INDEX: usize = 8;
const STANDARD_INFO_PARTNER_STAT_ICON_COUNT_BEFORE_RESISTANCE: usize = 8;
const STANDARD_INFO_LEFT_SECTION_HEADER_WIDGET_COUNT: usize = 5;
const STANDARD_INFO_PARTNER_DROPDOWN_BUTTON_COUNT: usize = 4;
const STANDARD_INFO_EQUIPMENT_WIDGET_COUNT: usize = 36;

const STANDARD_INFO_PARTNER_EQUIPMENT_ICON_COUNT: usize = 2;
const STANDARD_INFO_PARTNER_TOP_WIDGET_COUNT: usize = 6;
const STANDARD_INFO_PARTNER_EQUIPMENT_PANEL_COUNT: usize = 2;
const STANDARD_INFO_PARTNER_LOWER_RIGHT_ICON_COUNT: usize = 36;
const STANDARD_INFO_PARTNER_RIGHT_PANEL_COUNT: usize = 10;
const STANDARD_INFO_PARTNER_SPECIALIST_ICON_COUNT: usize = 12;
const STANDARD_INFO_PARTNER_RIGHT_VALUE_LABEL_COUNT: usize = 2;
const STANDARD_INFO_PARTNER_RIGHT_COLUMN_ICON_COUNT: usize = 24;
const STANDARD_INFO_PARTNER_RIGHT_BUTTON_COUNT: usize = 36;
const STANDARD_INFO_PARTNER_LOWER_RIGHT_BUTTON_COUNT: usize = 36;
const STANDARD_INFO_PARTNER_UPPER_RIGHT_ICON_COUNT: usize = 24;
const STANDARD_INFO_PARTNER_SKILL_ICON_COUNT: usize = 24;

const STANDARD_INFO_MIDDLE_TEXT_MIN_X: i16 = 0x100;
const STANDARD_INFO_MIDDLE_TEXT_MAX_X: i16 = 0x190;
const STANDARD_INFO_ORIG_LEFT_PANEL_X: i16 = 0x67;
const STANDARD_INFO_ORIG_LEFT_PANEL_WIDTH: i16 = 0x85;
const STANDARD_INFO_ORIG_INFO_LABELS_WIDTH: i16 = 0x233;
const STANDARD_INFO_ORIG_CENTER_PANEL_WIDTH: i16 = 0x8F;
const STANDARD_INFO_ORIG_CENTER_PANEL_X: i16 = 0xED;
const STANDARD_INFO_ORIG_RIGHT_PANEL_X: i16 = 0x17D;
const STANDARD_INFO_ORIG_MIDDLE_ICON_X: i16 = 0xF3;
const STANDARD_INFO_ORIG_MATE_RESISTANCE_RIGHT_X: i16 = 0x135;
const STANDARD_INFO_ORIG_PARTNER_TITLE_Y: i16 = 0x32;
const STANDARD_INFO_ORIG_PARTNER_SPECIALIST_TITLE_Y: i16 = 0xAF;
const STANDARD_INFO_ORIG_PARTNER_AGILITY_Y: i16 = 0x143;
const STANDARD_INFO_PARTNER_RIGHT_TEXT_PADDING_X: i16 = 4;
const STANDARD_INFO_MIDDLE_ICON_INSET_X: i16 =
    STANDARD_INFO_ORIG_MIDDLE_ICON_X - STANDARD_INFO_ORIG_CENTER_PANEL_X;

const STANDARD_INFO_ORIG_STAT_X: i16 = 0x10D;
const STANDARD_INFO_ORIG_INDENTED_X: i16 = 0x102;
const STANDARD_INFO_ORIG_BOTTOM_LEFT_X: i16 = 0x10A;
const STANDARD_INFO_ORIG_BOTTOM_RIGHT_X: i16 = 0x14C;
const STANDARD_INFO_ORIG_PET_TRAINING_TEXT_X: i16 = 0x187;
const STANDARD_INFO_PET_TRAINING_TEXT_X: i16 = 0x222;
const STANDARD_INFO_PET_TRAINING_TEXT_WIDTH: u16 = 0x96;
const STANDARD_INFO_PET_TRAINING_TEXT_LINE_SPACING: u16 = 0x0F;
const STANDARD_INFO_PET_TRAINING_TEXT_ROW_COUNT: usize = 10;

const STANDARD_INFO_ORIG_LEFT_TEXT_X: i16 = 0x6D;
const STANDARD_INFO_ORIG_LEFT_TEXT_ALT_X: i16 = 0x6E;
const STANDARD_INFO_ORIG_LEFT_VALUE_X: i16 = 0xBE;
const STANDARD_INFO_ORIG_LEFT_HEADER_TEXT_PX: i16 = 0x7D;
const STANDARD_INFO_ORIG_LEFT_WIDE_PX: i16 = 0x79;
const STANDARD_INFO_ORIG_LEFT_WIDE_ALT_PX: i16 = 0x7A;
const STANDARD_INFO_ORIG_LEFT_SHORT_PX: i16 = 0x41;
const STANDARD_INFO_ORIG_LEFT_VALUE_PX: i16 = 0x28;
const STANDARD_INFO_LEFT_SECTION_STRIP_INSET_X: i16 = 2;
const STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X: i16 = 3;
const STANDARD_INFO_LEFT_STATS_PANEL_RIGHT_INSET_X: i16 = 3;
const STANDARD_INFO_LEFT_STATS_PANEL_BOTTOM_INSET_Y: i16 = 1;
const STANDARD_INFO_LEFT_TEXT_INSET_X: i16 = 4;

const STANDARD_INFO_ORIG_STATS_PANEL_X: u32 = 0x6C;
const STANDARD_INFO_ORIG_STATS_PANEL_Y: u32 = 0x112;
const STANDARD_INFO_ORIG_STATS_PANEL_WIDTH: u32 = 0x7C;
const STANDARD_INFO_ORIG_STATS_PANEL_HEIGHT: u32 = 0x44;
const STANDARD_INFO_ORIG_REPUTATION_ICON_X: u32 = 0xAE;
const STANDARD_INFO_ORIG_REPUTATION_ICON_Y: i16 = 0xB4;
const STANDARD_INFO_ORIG_REPUTATION_ICON_WIDTH: i16 = 0x10;
const STANDARD_INFO_ORIG_REPUTATION_ICON_HEIGHT: i16 = 0x10;
const STANDARD_INFO_ORIG_REPUTATION_LINE_Y: i16 = 0xB5;
const STANDARD_INFO_ORIG_BOTTOM_STATS_LINE_MIN_Y: i16 = 0x113;
const STANDARD_INFO_ORIG_REPUTATION_GROUP_WIDTH: i16 = STANDARD_INFO_ORIG_LEFT_WIDE_PX;
const STANDARD_INFO_ORIG_REPUTATION_RIGHT_OFFSET_X: i16 =
    STANDARD_INFO_ORIG_LEFT_VALUE_X - STANDARD_INFO_ORIG_LEFT_TEXT_X;
const STANDARD_INFO_ORIG_REPUTATION_ICON_GAP_TO_VALUE_X: i16 =
    STANDARD_INFO_ORIG_LEFT_VALUE_X - STANDARD_INFO_ORIG_REPUTATION_ICON_X as i16;
const STANDARD_INFO_REPUTATION_TEXT_PADDING_X: i16 = 2;
const STANDARD_INFO_REPUTATION_ICON_SIDE_GAP_X: i16 = 6;

const STANDARD_INFO_CONSTRUCTOR_SCAN_BACK: usize = 0x4000;
const STANDARD_INFO_CONSTRUCTOR_SCAN_SIZE: usize = 0x12000;

#[derive(Default)]
struct StandardInfoCounters {
    shifted_widget_count: usize,
    grown_widget_count: usize,
}

#[derive(Debug, Default)]
struct StandardInfoRuntimeState {
    character_standard_info_widget: Option<usize>,
    beautified_widget: usize,
}

static STANDARD_INFO_RUNTIME_STATE: OnceLock<Arc<Mutex<StandardInfoRuntimeState>>> =
    OnceLock::new();

#[derive(Clone)]
pub struct StandardInfoBindings {
    client: Arc<VerifiedClient>,
    state: Arc<Mutex<StandardInfoRuntimeState>>,
    custom_panel_vtable: Option<usize>,
}

impl StandardInfoBindings {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self {
            custom_panel_vtable: client.resolve_class_vtable_encoded(CLASS_TEW_CUSTOM_PANEL_WIDGET),
            client,
            state: STANDARD_INFO_RUNTIME_STATE
                .get_or_init(|| Arc::new(Mutex::new(StandardInfoRuntimeState::default())))
                .clone(),
        }
    }

    pub fn patch_character_standard_info_constructor_layout(&self) -> bool {
        let Some(base_offset_location) = self
            .client
            .resolve_symbol_location_encoded(SYMBOL_CHAR_INFO_BASE_OFFSET)
        else {
            return false;
        };
        let Some(center_width_location) = self
            .client
            .resolve_symbol_location_encoded(SYMBOL_CHAR_INFO_CENTER_WIDTH)
        else {
            return false;
        };
        let Some(right_panel_x_location) = self
            .client
            .resolve_symbol_location_encoded(SYMBOL_CHAR_INFO_RIGHT_PANEL_X)
        else {
            return false;
        };

        let patched_base_offset = self.patch_immediate_u32_at_offsets(
            base_offset_location,
            STANDARD_INFO_ORIG_BASE_OFFSET as u32,
            (STANDARD_INFO_ORIG_BASE_OFFSET + STANDARD_INFO_MAIN_SHIFT_X) as u32,
            &[0, 3],
        );
        let patched_center_width = self.patch_immediate_u32_at_offsets(
            center_width_location,
            STANDARD_INFO_ORIG_CENTER_PANEL_WIDTH as u32,
            (STANDARD_INFO_ORIG_CENTER_PANEL_WIDTH + STANDARD_INFO_CENTER_PANEL_GROW_X) as u32,
            &[0, 13],
        );
        let patched_right_panel_x = self.patch_immediate_u32_at_offsets(
            right_panel_x_location,
            STANDARD_INFO_ORIG_RIGHT_PANEL_X as u32,
            (STANDARD_INFO_ORIG_RIGHT_PANEL_X + STANDARD_INFO_RIGHT_SECTION_SHIFT_X) as u32,
            &[0, 23],
        );

        let new_stats_panel_x =
            (STANDARD_INFO_ORIG_LEFT_PANEL_X + STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X) as u32;
        let new_stats_panel_width =
            (STANDARD_INFO_ORIG_LEFT_PANEL_WIDTH + STANDARD_INFO_LEFT_SECTION_GROW_X
                - STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X
                - STANDARD_INFO_LEFT_STATS_PANEL_RIGHT_INSET_X) as u32;
        let new_reputation_group_x = (STANDARD_INFO_ORIG_LEFT_PANEL_X
            + ((STANDARD_INFO_ORIG_LEFT_PANEL_WIDTH + STANDARD_INFO_LEFT_SECTION_GROW_X
                - STANDARD_INFO_ORIG_REPUTATION_GROUP_WIDTH)
                / 2)) as u32;
        let new_reputation_value_x =
            new_reputation_group_x + STANDARD_INFO_ORIG_REPUTATION_RIGHT_OFFSET_X as u32;
        let new_reputation_icon_x =
            new_reputation_value_x - STANDARD_INFO_ORIG_REPUTATION_ICON_GAP_TO_VALUE_X as u32;

        let text_patches = self.patch_constructor_text_x(
            base_offset_location,
            STANDARD_INFO_ORIG_STAT_X,
            STANDARD_INFO_ORIG_STAT_X + STANDARD_INFO_TEXT_POSITION_SHIFT_X,
        ) + self.patch_constructor_text_x(
            base_offset_location,
            STANDARD_INFO_ORIG_INDENTED_X,
            STANDARD_INFO_ORIG_INDENTED_X + STANDARD_INFO_TEXT_POSITION_SHIFT_X,
        ) + self.patch_constructor_text_x(
            base_offset_location,
            STANDARD_INFO_ORIG_BOTTOM_LEFT_X,
            STANDARD_INFO_ORIG_BOTTOM_LEFT_X + STANDARD_INFO_TEXT_POSITION_SHIFT_X,
        ) + self.patch_constructor_text_x(
            base_offset_location,
            STANDARD_INFO_ORIG_BOTTOM_RIGHT_X,
            STANDARD_INFO_ORIG_BOTTOM_RIGHT_X + STANDARD_INFO_TEXT_POSITION_SHIFT_X,
        );

        let stats_panel_border_patches = self.patch_constructor_panel_border(
            base_offset_location,
            STANDARD_INFO_ORIG_STATS_PANEL_X,
            STANDARD_INFO_ORIG_STATS_PANEL_Y,
            STANDARD_INFO_ORIG_STATS_PANEL_WIDTH,
            STANDARD_INFO_ORIG_STATS_PANEL_HEIGHT,
            new_stats_panel_x,
            new_stats_panel_width,
        );

        let reputation_icon_border_patches = self.patch_constructor_panel_border(
            base_offset_location,
            STANDARD_INFO_ORIG_REPUTATION_ICON_X,
            STANDARD_INFO_ORIG_REPUTATION_ICON_Y as u32,
            STANDARD_INFO_ORIG_REPUTATION_ICON_WIDTH as u32,
            STANDARD_INFO_ORIG_REPUTATION_ICON_HEIGHT as u32,
            new_reputation_icon_x,
            STANDARD_INFO_ORIG_REPUTATION_ICON_WIDTH as u32,
        );
        let mate_stat_icon_patches =
            self.patch_constructor_mate_stat_icon_positions(base_offset_location);
        let pet_training_text_patches =
            self.patch_constructor_pet_training_text_positions(base_offset_location);

        let _ = text_patches;

        patched_base_offset
            && patched_center_width
            && patched_right_panel_x
            && stats_panel_border_patches > 0
            && reputation_icon_border_patches > 0
            && mate_stat_icon_patches > 0
            && pet_training_text_patches >= STANDARD_INFO_PET_TRAINING_TEXT_ROW_COUNT
    }

    pub fn find_widget(&self) -> Option<usize> {
        self.client
            .resolve_symbol_encoded(SYMBOL_TNT_NEW_CHARACTER_STANDARD_INFO_WIDGET)
            .filter(|widget| self.is_widget_like(*widget))
    }

    fn is_character_standard_info_widget(&self, widget: usize) -> bool {
        widget != 0 && self.find_widget() == Some(widget)
    }

    pub fn patch_character_standard_info_layout(&self) -> Option<StandardInfoPatchResult> {
        let widget = self.get_addresses()?;
        if self.is_widget_fully_beautified(widget) {
            self.refresh_dynamic_companion_text_layout(widget)?;
            return None;
        }

        let width_before = self.read_border(widget)?.width();
        let mut counters = StandardInfoCounters::default();

        self.make_beautiful(widget, &mut counters)?;
        self.refresh_dynamic_companion_text_layout(widget)?;

        Some(StandardInfoPatchResult {
            widget_address: widget,
            width_before,
            width_after: self.read_border(widget)?.width(),
            shifted_widget_count: counters.shifted_widget_count,
            grown_widget_count: counters.grown_widget_count,
        })
    }

    pub fn character_standard_info_layout_is_ready(&self) -> bool {
        self.find_widget()
            .is_some_and(|widget| self.is_widget_fully_beautified(widget))
    }

    pub fn patch_character_standard_info_widget(
        &self,
        widget: usize,
    ) -> Option<StandardInfoPatchResult> {
        if !self.is_character_standard_info_widget(widget) {
            return None;
        }

        {
            let mut state = self.state.lock();
            if state.beautified_widget != 0 && state.beautified_widget != widget {
                state.beautified_widget = 0;
            }
            state.character_standard_info_widget = Some(widget);
        }

        if self.is_widget_fully_beautified(widget) {
            self.refresh_dynamic_companion_text_layout(widget)?;
            return None;
        }

        let width_before = self.read_border(widget)?.width();
        let mut counters = StandardInfoCounters::default();
        self.make_beautiful(widget, &mut counters)?;
        self.refresh_dynamic_companion_text_layout(widget)?;

        Some(StandardInfoPatchResult {
            widget_address: widget,
            width_before,
            width_after: self.read_border(widget)?.width(),
            shifted_widget_count: counters.shifted_widget_count,
            grown_widget_count: counters.grown_widget_count,
        })
    }

    fn get_addresses(&self) -> Option<usize> {
        let mut state = self.state.lock();
        if let Some(widget) = state.character_standard_info_widget {
            if self.is_character_standard_info_widget(widget) {
                return Some(widget);
            }

            state.character_standard_info_widget = None;
            if state.beautified_widget == widget {
                state.beautified_widget = 0;
            }
        }

        let widget = self.find_widget()?;
        if state.beautified_widget != 0 && state.beautified_widget != widget {
            state.beautified_widget = 0;
        }
        state.character_standard_info_widget = Some(widget);
        Some(widget)
    }

    fn make_beautiful(&self, widget: usize, counters: &mut StandardInfoCounters) -> Option<()> {
        {
            let state = self.state.lock();
            if state.beautified_widget == widget {
                return Some(());
            }
        }

        if self.standard_info_layout_complete(widget).unwrap_or(false) {
            let mut state = self.state.lock();
            state.beautified_widget = widget;
            return Some(());
        }

        let width = self.read_border(widget)?.width();
        let center_panel_needs_resize = self
            .read_embedded_widget(widget, STANDARD_INFO_CENTER_PANEL_OFFSET)
            .and_then(|center_panel| self.read_border(center_panel))
            .map(|border| {
                border.width()
                    < STANDARD_INFO_ORIG_CENTER_PANEL_WIDTH + STANDARD_INFO_CENTER_PANEL_GROW_X
            })
            .unwrap_or(false);
        let right_panel_needs_move = self
            .read_embedded_widget(widget, STANDARD_INFO_RIGHT_PANEL_OFFSET)
            .and_then(|right_panel| self.read_border(right_panel))
            .map(|border| {
                border.top_left_x
                    < STANDARD_INFO_ORIG_RIGHT_PANEL_X + STANDARD_INFO_RIGHT_SECTION_SHIFT_X
            })
            .unwrap_or(false);
        let outer_chrome_needs_resize = !self
            .standard_info_outer_chrome_complete(widget)
            .unwrap_or(false);

        if width < STANDARD_INFO_DEFAULT_WIDTH + STANDARD_INFO_MAIN_SHIFT_X
            || center_panel_needs_resize
            || right_panel_needs_move
            || outer_chrome_needs_resize
        {
            self.make_main_widget_beautiful(widget, counters)?;
        }
        self.expand_info_label_canvases(widget, counters)?;
        self.make_character_widget_beautiful(widget, counters)?;
        self.make_companion_widgets_beautiful(widget, counters)?;

        let _ = self.standard_info_layout_complete(widget);
        let mut state = self.state.lock();
        state.beautified_widget = widget;
        Some(())
    }

    fn is_widget_fully_beautified(&self, widget: usize) -> bool {
        {
            let state = self.state.lock();
            if state.beautified_widget != widget {
                return false;
            }
        }

        self.standard_info_layout_complete(widget).unwrap_or(false)
    }

    fn standard_info_layout_complete(&self, widget: usize) -> Option<bool> {
        let widget_border = self.read_border(widget)?;
        if widget_border.width() < STANDARD_INFO_DEFAULT_WIDTH + STANDARD_INFO_MAIN_SHIFT_X {
            return Some(false);
        }

        if !self.standard_info_outer_chrome_complete(widget)? {
            return Some(false);
        }

        let left_panel = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET)?;
        let left_panel_border = self.read_border(left_panel)?;
        if left_panel_border.width()
            < STANDARD_INFO_ORIG_LEFT_PANEL_WIDTH + STANDARD_INFO_LEFT_SECTION_GROW_X
        {
            return Some(false);
        }

        let center_panel = self.read_embedded_widget(widget, STANDARD_INFO_CENTER_PANEL_OFFSET)?;
        let center_panel_border = self.read_border(center_panel)?;
        if center_panel_border.top_left_x
            < STANDARD_INFO_ORIG_CENTER_PANEL_X + STANDARD_INFO_CENTER_PANEL_SHIFT_X
            || center_panel_border.width()
                < STANDARD_INFO_ORIG_CENTER_PANEL_WIDTH + STANDARD_INFO_CENTER_PANEL_GROW_X
        {
            return Some(false);
        }

        let right_panel = self.read_embedded_widget(widget, STANDARD_INFO_RIGHT_PANEL_OFFSET)?;
        let right_panel_border = self.read_border(right_panel)?;
        if right_panel_border.top_left_x
            < STANDARD_INFO_ORIG_RIGHT_PANEL_X + STANDARD_INFO_RIGHT_SECTION_SHIFT_X
        {
            return Some(false);
        }

        let desired_strip_x =
            left_panel_border.top_left_x + STANDARD_INFO_LEFT_SECTION_STRIP_INSET_X;
        let desired_strip_width =
            left_panel_border.width() - (STANDARD_INFO_LEFT_SECTION_STRIP_INSET_X * 2);
        for index in 0..STANDARD_INFO_LEFT_SECTION_HEADER_WIDGET_COUNT {
            let Some(header) = self.read_widget_array_entry(
                widget,
                STANDARD_INFO_LEFT_SECTION_HEADER_WIDGETS_OFFSET,
                index,
            ) else {
                return Some(false);
            };
            let border = self.read_border(header)?;
            if border.top_left_x != desired_strip_x || border.width() != desired_strip_width {
                return Some(false);
            }
        }

        let stats_panel =
            self.read_embedded_widget(widget, STANDARD_INFO_LEFT_STATS_PANEL_OFFSET)?;
        let stats_panel_border = self.read_border(stats_panel)?;
        let desired_stats_x =
            left_panel_border.top_left_x + STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X;
        let desired_stats_width = left_panel_border.width()
            - STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X
            - STANDARD_INFO_LEFT_STATS_PANEL_RIGHT_INSET_X;
        let desired_stats_height = left_panel_border.bot_right_y
            - stats_panel_border.top_left_y
            - STANDARD_INFO_LEFT_STATS_PANEL_BOTTOM_INSET_Y;
        if stats_panel_border.top_left_x != desired_stats_x
            || stats_panel_border.width() != desired_stats_width
            || stats_panel_border.height() != desired_stats_height
        {
            return Some(false);
        }

        Some(true)
    }

    fn make_main_widget_beautiful(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        let widget_border = self.read_border(widget)?;
        let desired_main_width = STANDARD_INFO_DEFAULT_WIDTH + STANDARD_INFO_MAIN_SHIFT_X;
        let main_width_delta = (desired_main_width - widget_border.width()).max(0);
        self.grow_width_if_needed(widget, main_width_delta, counters)?;
        self.grow_standard_info_outer_chrome(widget, counters)?;

        for offset in [
            STANDARD_INFO_CLOSE_BUTTON_OFFSET,
            STANDARD_INFO_QUESTION_BUTTON_OFFSET,
        ] {
            let Some(child) = self.read_embedded_widget(widget, offset) else {
                continue;
            };
            self.move_widget_if_needed(child, main_width_delta, 0, counters)?;
        }

        if let Some(right_panel) =
            self.read_embedded_widget(widget, STANDARD_INFO_RIGHT_PANEL_OFFSET)
        {
            let right_panel_border = self.read_border(right_panel)?;
            let desired_right_panel_x =
                STANDARD_INFO_ORIG_RIGHT_PANEL_X + STANDARD_INFO_RIGHT_SECTION_SHIFT_X;
            let right_panel_delta_x = desired_right_panel_x - right_panel_border.top_left_x;
            self.move_widget_if_needed(right_panel, right_panel_delta_x, 0, counters)?;
        }

        if let Some(center_panel) =
            self.read_embedded_widget(widget, STANDARD_INFO_CENTER_PANEL_OFFSET)
        {
            let center_panel_border = self.read_border(center_panel)?;
            let desired_center_width =
                STANDARD_INFO_ORIG_CENTER_PANEL_WIDTH + STANDARD_INFO_CENTER_PANEL_GROW_X;
            let center_width_delta = (desired_center_width - center_panel_border.width()).max(0);
            self.grow_width_if_needed(center_panel, center_width_delta, counters)?;
        }

        self.expand_info_label_canvases(widget, counters)
    }

    fn standard_info_outer_chrome_complete(&self, widget: usize) -> Option<bool> {
        let desired_main_width = STANDARD_INFO_DEFAULT_WIDTH + STANDARD_INFO_MAIN_SHIFT_X;
        let widget_border = self.read_border(widget)?;
        let bottom_band_top = widget_border.height() - STANDARD_INFO_BOTTOM_CHROME_BOTTOM_BAND;
        let mut top_chrome_seen = false;
        let mut bottom_right_chrome_seen = false;

        for child in self.child_slots(widget)? {
            if !self.is_widget_like(child) {
                continue;
            }
            let border = self.read_border(child)?;
            if self.is_standard_info_top_chrome(border) {
                top_chrome_seen = true;
                if desired_main_width - border.bot_right_x
                    > STANDARD_INFO_CHROME_RIGHT_EDGE_TOLERANCE
                {
                    return Some(false);
                }
            }

            if Self::is_standard_info_bottom_right_chrome(border, bottom_band_top) {
                bottom_right_chrome_seen = true;
                if desired_main_width - border.bot_right_x
                    > STANDARD_INFO_CHROME_RIGHT_EDGE_TOLERANCE
                {
                    return Some(false);
                }
            }
        }

        Some(top_chrome_seen && bottom_right_chrome_seen)
    }

    fn grow_standard_info_outer_chrome(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        let desired_main_width = STANDARD_INFO_DEFAULT_WIDTH + STANDARD_INFO_MAIN_SHIFT_X;
        let widget_border = self.read_border(widget)?;
        let bottom_band_top = widget_border.height() - STANDARD_INFO_BOTTOM_CHROME_BOTTOM_BAND;

        for child in self.child_slots(widget)? {
            if !self.is_widget_like(child) {
                continue;
            }

            let border = self.read_border(child)?;
            let original_right_gap = STANDARD_INFO_DEFAULT_WIDTH - border.bot_right_x;
            if !(0..=STANDARD_INFO_CHROME_RIGHT_EDGE_TOLERANCE).contains(&original_right_gap) {
                continue;
            }

            let grows_with_window = self.is_standard_info_top_chrome(border)
                || Self::is_standard_info_bottom_right_chrome(border, bottom_band_top);
            if !grows_with_window {
                continue;
            }

            let desired_right = desired_main_width - original_right_gap;
            let delta_x = (desired_right - border.bot_right_x).max(0);
            self.grow_width_if_needed(child, delta_x, counters)?;
        }

        Some(())
    }

    fn is_standard_info_top_chrome(&self, border: WidgetBorder) -> bool {
        border.top_left_x <= STANDARD_INFO_TOP_CHROME_MAX_Y
            && border.top_left_y <= STANDARD_INFO_TOP_CHROME_MAX_Y
            && border.height() <= STANDARD_INFO_TOP_CHROME_MAX_HEIGHT
            && border.width()
                >= STANDARD_INFO_DEFAULT_WIDTH - STANDARD_INFO_CHROME_RIGHT_EDGE_TOLERANCE
    }

    fn is_standard_info_bottom_right_chrome(border: WidgetBorder, bottom_band_top: i16) -> bool {
        border.top_left_y >= bottom_band_top
            && border.height() > 0
            && border.height() <= STANDARD_INFO_BOTTOM_CHROME_MAX_HEIGHT
            && border.width() >= STANDARD_INFO_BOTTOM_CHROME_MIN_WIDTH
            && border.bot_right_x
                >= STANDARD_INFO_DEFAULT_WIDTH - STANDARD_INFO_CHROME_RIGHT_EDGE_TOLERANCE
    }

    fn make_character_widget_beautiful(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        self.beautify_left_and_center_panels(widget, counters)?;

        self.move_widget_array(
            widget,
            STANDARD_INFO_EQUIPMENT_WIDGETS_OFFSET,
            STANDARD_INFO_EQUIPMENT_WIDGET_COUNT,
            STANDARD_INFO_RIGHT_SECTION_SHIFT_X,
            0,
            counters,
        )?;

        for offset in [
            STANDARD_INFO_SP_GLOW_EFFECT1_OFFSET,
            STANDARD_INFO_SP_GLOW_EFFECT2_OFFSET,
        ] {
            let Some(child) = self.read_embedded_widget(widget, offset) else {
                continue;
            };
            self.move_widget_if_needed(child, STANDARD_INFO_RIGHT_SECTION_SHIFT_X, 0, counters)?;
        }

        let colored_labels = self.read_embedded_widget(widget, STANDARD_INFO_COLORED_LABELS_OFFSET);
        let player_info_labels =
            self.read_embedded_widget(widget, STANDARD_INFO_PLAYER_INFO_LABELS_OFFSET);

        if let Some(labels) = colored_labels {
            self.recenter_left_text_positions(widget, labels)?;
        }
        if let Some(labels) = player_info_labels {
            self.recenter_left_text_positions(widget, labels)?;
            self.shift_middle_text_positions(labels)?;
        }

        self.center_reputation_value_group(widget, colored_labels, player_info_labels)?;
        self.pin_player_stat_icons_to_center_panel(widget)?;
        self.center_player_resistance_icons(widget)?;
        Some(())
    }

    fn make_companion_widgets_beautiful(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        const PARTNER_EQUIPMENT_PANEL_INDICES: [usize; 2] = [0, 1];
        const PARTNER_RESISTANCE_PANEL_INDICES: [usize; 2] = [2, 3];
        const PARTNER_RIGHT_COLUMN_PANEL_INDICES: [usize; 2] = [8, 9];
        const PARTNER_SKILL_PANEL_INDICES: [usize; 3] = [4, 5, 6];
        const PARTNER_SPECIALIST_PANEL_INDICES: [usize; 1] = [7];

        self.beautify_left_and_center_panels(widget, counters)?;

        let partner_info_labels =
            self.read_embedded_widget(widget, STANDARD_INFO_PARTNER_INFO_LABELS_OFFSET);
        let pet_info_labels =
            self.read_embedded_widget(widget, STANDARD_INFO_PET_INFO_LABELS_OFFSET);

        if let Some(labels) = partner_info_labels {
            self.recenter_mate_left_text_positions(widget, labels)?;
        }
        if let Some(labels) = pet_info_labels {
            self.recenter_mate_left_text_positions(widget, labels)?;
            self.shift_middle_text_positions(labels)?;
        }

        self.pin_mate_stat_icons_to_center_panel(widget, STANDARD_INFO_PARTNER_STAT_ICONS_OFFSET)?;
        self.pin_mate_stat_icons_to_center_panel(widget, STANDARD_INFO_PET_STAT_ICONS_OFFSET)?;
        self.center_mate_resistance_icons(widget, STANDARD_INFO_PARTNER_STAT_ICONS_OFFSET)?;
        self.center_mate_resistance_icons(widget, STANDARD_INFO_PET_STAT_ICONS_OFFSET)?;

        for (base_offset, count) in [
            (
                STANDARD_INFO_PARTNER_EQUIPMENT_ICONS_OFFSET,
                STANDARD_INFO_PARTNER_EQUIPMENT_ICON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_TOP_WIDGETS_OFFSET,
                STANDARD_INFO_PARTNER_TOP_WIDGET_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_EQUIPMENT_PANELS_OFFSET,
                STANDARD_INFO_PARTNER_EQUIPMENT_PANEL_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_LOWER_RIGHT_ICONS_OFFSET,
                STANDARD_INFO_PARTNER_LOWER_RIGHT_ICON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_RIGHT_PANELS_OFFSET,
                STANDARD_INFO_PARTNER_RIGHT_PANEL_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_SPECIALIST_ICONS_OFFSET,
                STANDARD_INFO_PARTNER_SPECIALIST_ICON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_RIGHT_VALUE_LABELS_OFFSET,
                STANDARD_INFO_PARTNER_RIGHT_VALUE_LABEL_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_RIGHT_COLUMN_ICONS_OFFSET,
                STANDARD_INFO_PARTNER_RIGHT_COLUMN_ICON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_RIGHT_BUTTONS_OFFSET,
                STANDARD_INFO_PARTNER_RIGHT_BUTTON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_LOWER_RIGHT_BUTTONS_OFFSET,
                STANDARD_INFO_PARTNER_LOWER_RIGHT_BUTTON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_UPPER_RIGHT_ICONS_OFFSET,
                STANDARD_INFO_PARTNER_UPPER_RIGHT_ICON_COUNT,
            ),
            (
                STANDARD_INFO_PARTNER_SKILL_ICONS_OFFSET,
                STANDARD_INFO_PARTNER_SKILL_ICON_COUNT,
            ),
        ] {
            self.move_widget_array_if_in_old_right_section(widget, base_offset, count, counters)?;
        }

        if let Some(labels) = partner_info_labels {
            self.align_partner_info_text_fallback(widget, labels)?;
        }

        self.align_visible_partner_icons_to_panels(
            widget,
            STANDARD_INFO_PARTNER_UPPER_RIGHT_ICONS_OFFSET,
            STANDARD_INFO_PARTNER_UPPER_RIGHT_ICON_COUNT,
            &PARTNER_EQUIPMENT_PANEL_INDICES,
            false,
        )?;
        self.align_visible_partner_icons_to_panels(
            widget,
            STANDARD_INFO_PARTNER_SKILL_ICONS_OFFSET,
            STANDARD_INFO_PARTNER_SKILL_ICON_COUNT,
            &PARTNER_RESISTANCE_PANEL_INDICES,
            false,
        )?;
        self.align_visible_partner_icons_to_panels(
            widget,
            STANDARD_INFO_PARTNER_RIGHT_COLUMN_ICONS_OFFSET,
            STANDARD_INFO_PARTNER_RIGHT_COLUMN_ICON_COUNT,
            &PARTNER_RIGHT_COLUMN_PANEL_INDICES,
            false,
        )?;
        self.align_visible_partner_icons_to_panels(
            widget,
            STANDARD_INFO_PARTNER_LOWER_RIGHT_ICONS_OFFSET,
            STANDARD_INFO_PARTNER_LOWER_RIGHT_ICON_COUNT,
            &PARTNER_SKILL_PANEL_INDICES,
            false,
        )?;
        self.align_visible_partner_icons_to_panels(
            widget,
            STANDARD_INFO_PARTNER_SPECIALIST_ICONS_OFFSET,
            STANDARD_INFO_PARTNER_SPECIALIST_ICON_COUNT,
            &PARTNER_SPECIALIST_PANEL_INDICES,
            true,
        )?;

        self.center_partner_dropdown_fallback(widget, counters)?;
        Some(())
    }

    fn beautify_left_and_center_panels(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        if let Some(left_panel) = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET)
        {
            let border = self.read_border(left_panel)?;
            if border.width()
                < STANDARD_INFO_ORIG_LEFT_PANEL_WIDTH + STANDARD_INFO_LEFT_SECTION_GROW_X
            {
                self.grow_width_if_needed(left_panel, STANDARD_INFO_LEFT_SECTION_GROW_X, counters)?;
            }
        }

        if let Some(center_panel) =
            self.read_embedded_widget(widget, STANDARD_INFO_CENTER_PANEL_OFFSET)
        {
            let border = self.read_border(center_panel)?;
            if border.top_left_x
                < STANDARD_INFO_ORIG_CENTER_PANEL_X + STANDARD_INFO_CENTER_PANEL_SHIFT_X
            {
                self.move_widget_if_needed(
                    center_panel,
                    STANDARD_INFO_CENTER_PANEL_SHIFT_X,
                    0,
                    counters,
                )?;
            }
        }

        self.resize_left_section_widgets(widget, counters)
    }

    fn expand_info_label_canvases(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        let desired_width = STANDARD_INFO_ORIG_INFO_LABELS_WIDTH + STANDARD_INFO_MAIN_SHIFT_X;
        for offset in [
            STANDARD_INFO_COLORED_LABELS_OFFSET,
            STANDARD_INFO_PLAYER_INFO_LABELS_OFFSET,
            STANDARD_INFO_PARTNER_INFO_LABELS_OFFSET,
            STANDARD_INFO_PET_INFO_LABELS_OFFSET,
        ] {
            let Some(labels) = self.read_embedded_widget(widget, offset) else {
                continue;
            };
            let border = self.read_border(labels)?;
            if border.width() < desired_width {
                self.grow_width_if_needed(labels, desired_width - border.width(), counters)?;
            }
        }
        Some(())
    }

    fn refresh_dynamic_companion_text_layout(&self, widget: usize) -> Option<()> {
        let mut counters = StandardInfoCounters::default();
        self.expand_info_label_canvases(widget, &mut counters)?;
        if let Some(partner_info_labels) =
            self.read_embedded_widget(widget, STANDARD_INFO_PARTNER_INFO_LABELS_OFFSET)
        {
            self.align_partner_info_text_fallback(widget, partner_info_labels)?;
        }
        if let Some(pet_info_labels) =
            self.read_embedded_widget(widget, STANDARD_INFO_PET_INFO_LABELS_OFFSET)
        {
            self.shift_middle_text_positions(pet_info_labels)?;
        }

        self.pin_mate_stat_icons_to_center_panel(widget, STANDARD_INFO_PET_STAT_ICONS_OFFSET)?;
        self.center_mate_resistance_icons(widget, STANDARD_INFO_PET_STAT_ICONS_OFFSET)
    }

    fn resize_left_section_widgets(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        let left_panel = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET)?;
        let left_panel_border = self.read_border(left_panel)?;
        let desired_strip_x =
            left_panel_border.top_left_x + STANDARD_INFO_LEFT_SECTION_STRIP_INSET_X;
        let desired_strip_width =
            left_panel_border.width() - (STANDARD_INFO_LEFT_SECTION_STRIP_INSET_X * 2);

        for index in 0..STANDARD_INFO_LEFT_SECTION_HEADER_WIDGET_COUNT {
            let Some(header) = self.read_widget_array_entry(
                widget,
                STANDARD_INFO_LEFT_SECTION_HEADER_WIDGETS_OFFSET,
                index,
            ) else {
                continue;
            };
            let mut border = self.read_border(header)?;
            let changed =
                border.top_left_x != desired_strip_x || border.width() != desired_strip_width;
            border.top_left_x = desired_strip_x;
            border.bot_right_x = desired_strip_x + desired_strip_width;
            if changed {
                self.write_border(header, border)?;
                counters.grown_widget_count += 1;
            }
        }

        if let Some(stats_panel) =
            self.read_embedded_widget(widget, STANDARD_INFO_LEFT_STATS_PANEL_OFFSET)
        {
            let border = self.read_border(stats_panel)?;
            let desired_x =
                left_panel_border.top_left_x + STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X;
            let desired_width = left_panel_border.width()
                - STANDARD_INFO_LEFT_STATS_PANEL_LEFT_INSET_X
                - STANDARD_INFO_LEFT_STATS_PANEL_RIGHT_INSET_X;
            let desired_height = left_panel_border.bot_right_y
                - border.top_left_y
                - STANDARD_INFO_LEFT_STATS_PANEL_BOTTOM_INSET_Y;
            if self.is_custom_panel(stats_panel) {
                self.move_widget_if_needed(
                    stats_panel,
                    desired_x - border.top_left_x,
                    0,
                    counters,
                )?;
                self.grow_size_if_needed(
                    stats_panel,
                    desired_width - border.width(),
                    desired_height - border.height(),
                    counters,
                )?;
            } else {
                let mut updated = border;
                let changed = updated.top_left_x != desired_x
                    || updated.width() != desired_width
                    || updated.height() != desired_height;
                updated.top_left_x = desired_x;
                updated.bot_right_x = desired_x + desired_width;
                updated.bot_right_y = updated.top_left_y + desired_height;
                if changed {
                    self.write_border(stats_panel, updated)?;
                    counters.grown_widget_count += 1;
                }
            }
        }

        Some(())
    }

    fn center_reputation_value_group(
        &self,
        widget: usize,
        first_labels: Option<usize>,
        second_labels: Option<usize>,
    ) -> Option<bool> {
        let Some(icon_widget) = self.find_reputation_icon_widget(widget, 0) else {
            return Some(false);
        };
        let left_panel = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET)?;
        let left_panel_border = self.read_border(left_panel)?;

        let mut candidates = Vec::with_capacity(4);
        for labels in [first_labels, second_labels] {
            let Some(labels) = labels else { continue };
            let line_count = self.line_count(labels)?;
            for index in 0..line_count {
                let Some(position) = self.read_text_position(labels, index) else {
                    continue;
                };
                if position.y() != STANDARD_INFO_ORIG_REPUTATION_LINE_Y {
                    continue;
                }
                if !self.is_likely_numeric_text(position.text_address()) {
                    continue;
                }
                candidates.push((labels, index, position));
                if candidates.len() >= 4 {
                    break;
                }
            }
        }

        if candidates.len() < 2 {
            return Some(false);
        }

        candidates.sort_by_key(|(_, _, position)| position.x());
        let (left_labels, left_index, mut left_value) = candidates[0];
        let (right_labels, right_index, mut right_value) = *candidates.last()?;
        if left_labels == right_labels && left_index == right_index {
            return Some(false);
        }

        let left_text_width = self.measured_or_minimum_text_width(
            left_value.text_address(),
            STANDARD_INFO_ORIG_LEFT_SHORT_PX,
        ) + (STANDARD_INFO_REPUTATION_TEXT_PADDING_X * 2);
        let right_text_width = self.measured_or_minimum_text_width(
            right_value.text_address(),
            STANDARD_INFO_ORIG_LEFT_VALUE_PX,
        ) + (STANDARD_INFO_REPUTATION_TEXT_PADDING_X * 2);

        let icon_border = self.read_border(icon_widget)?;
        let total_group_width = left_text_width
            + STANDARD_INFO_REPUTATION_ICON_SIDE_GAP_X
            + icon_border.width()
            + STANDARD_INFO_REPUTATION_ICON_SIDE_GAP_X
            + right_text_width;
        let desired_group_x =
            left_panel_border.top_left_x + ((left_panel_border.width() - total_group_width) / 2);
        let desired_icon_x =
            desired_group_x + left_text_width + STANDARD_INFO_REPUTATION_ICON_SIDE_GAP_X;
        let desired_right_value_x =
            desired_icon_x + icon_border.width() + STANDARD_INFO_REPUTATION_ICON_SIDE_GAP_X;

        left_value.set_x(desired_group_x);
        left_value.set_px_per_line(left_text_width);
        right_value.set_x(desired_right_value_x);
        right_value.set_px_per_line(right_text_width);
        self.write_text_position(left_labels, left_index, left_value)?;
        self.write_text_position(right_labels, right_index, right_value)?;

        let delta_x = desired_icon_x - icon_border.top_left_x;
        if delta_x != 0 {
            self.move_widget(icon_widget, delta_x, 0)?;
        }

        Some(true)
    }

    fn recenter_mate_left_text_positions(&self, widget: usize, labels: usize) -> Option<()> {
        let left_panel = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET)?;
        let left_panel_border = self.read_border(left_panel)?;
        let desired_x = left_panel_border.top_left_x + STANDARD_INFO_LEFT_TEXT_INSET_X;
        let desired_width = left_panel_border.width() - (STANDARD_INFO_LEFT_TEXT_INSET_X * 2);

        let line_count = self.line_count(labels)?;
        for index in 0..line_count {
            let Some(mut position) = self.read_text_position(labels, index) else {
                continue;
            };
            if position.x() >= STANDARD_INFO_MIDDLE_TEXT_MIN_X {
                continue;
            }
            position.set_x(desired_x);
            position.set_px_per_line(desired_width);
            self.write_text_position(labels, index, position)?;
        }
        Some(())
    }

    fn recenter_left_text_positions(&self, widget: usize, labels: usize) -> Option<()> {
        let left_panel = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET)?;
        let left_panel_border = self.read_border(left_panel)?;
        let stats_panel = self.read_embedded_widget(widget, STANDARD_INFO_LEFT_STATS_PANEL_OFFSET);
        let stats_panel_border = stats_panel.and_then(|panel| self.read_border(panel));

        let desired_left_text_x = left_panel_border.top_left_x + STANDARD_INFO_LEFT_TEXT_INSET_X;
        let desired_left_text_px =
            left_panel_border.width() - (STANDARD_INFO_LEFT_TEXT_INSET_X * 2);
        let desired_reputation_group_x = left_panel_border.top_left_x
            + ((left_panel_border.width() - STANDARD_INFO_ORIG_REPUTATION_GROUP_WIDTH) / 2);
        let desired_reputation_value_x =
            desired_reputation_group_x + STANDARD_INFO_ORIG_REPUTATION_RIGHT_OFFSET_X;

        let (desired_bottom_text_x, desired_bottom_text_px) =
            if let Some(border) = stats_panel_border {
                (
                    border.top_left_x + STANDARD_INFO_LEFT_TEXT_INSET_X,
                    border.width() - (STANDARD_INFO_LEFT_TEXT_INSET_X * 2),
                )
            } else {
                (desired_left_text_x, desired_left_text_px)
            };

        let line_count = self.line_count(labels)?;
        for index in 0..line_count {
            let Some(mut position) = self.read_text_position(labels, index) else {
                continue;
            };
            let x = position.x();
            let y = position.y();
            let px_per_line = position.px_per_line();

            if (x == STANDARD_INFO_ORIG_LEFT_TEXT_X || x == desired_reputation_group_x)
                && y == STANDARD_INFO_ORIG_REPUTATION_LINE_Y
                && (px_per_line == STANDARD_INFO_ORIG_LEFT_SHORT_PX
                    || px_per_line == STANDARD_INFO_ORIG_LEFT_WIDE_PX)
            {
                position.set_x(desired_reputation_group_x);
                self.write_text_position(labels, index, position)?;
                continue;
            }

            if (x == STANDARD_INFO_ORIG_LEFT_VALUE_X || x == desired_reputation_value_x)
                && y == STANDARD_INFO_ORIG_REPUTATION_LINE_Y
                && px_per_line == STANDARD_INFO_ORIG_LEFT_VALUE_PX
            {
                position.set_x(desired_reputation_value_x);
                self.write_text_position(labels, index, position)?;
                continue;
            }

            if y >= STANDARD_INFO_ORIG_BOTTOM_STATS_LINE_MIN_Y
                && (x == STANDARD_INFO_ORIG_LEFT_TEXT_ALT_X || x == desired_bottom_text_x)
                && (px_per_line == STANDARD_INFO_ORIG_LEFT_WIDE_ALT_PX
                    || px_per_line == desired_bottom_text_px)
            {
                position.set_x(desired_bottom_text_x);
                position.set_px_per_line(desired_bottom_text_px);
                self.write_text_position(labels, index, position)?;
                continue;
            }

            if (x == STANDARD_INFO_ORIG_LEFT_TEXT_X
                || x == STANDARD_INFO_ORIG_LEFT_TEXT_ALT_X
                || x == desired_left_text_x)
                && (px_per_line == STANDARD_INFO_ORIG_LEFT_HEADER_TEXT_PX
                    || px_per_line == STANDARD_INFO_ORIG_LEFT_WIDE_PX
                    || px_per_line == desired_left_text_px)
            {
                position.set_x(desired_left_text_x);
                position.set_px_per_line(desired_left_text_px);
                self.write_text_position(labels, index, position)?;
            }
        }

        Some(())
    }

    fn shift_middle_text_positions(&self, labels: usize) -> Option<()> {
        let line_count = self.line_count(labels)?;
        let mut has_original_middle_x = false;
        for index in 0..line_count {
            let Some(position) = self.read_text_position(labels, index) else {
                continue;
            };
            let x = position.x();
            if matches!(
                x,
                STANDARD_INFO_ORIG_STAT_X
                    | STANDARD_INFO_ORIG_INDENTED_X
                    | STANDARD_INFO_ORIG_BOTTOM_LEFT_X
                    | STANDARD_INFO_ORIG_BOTTOM_RIGHT_X
            ) {
                has_original_middle_x = true;
                break;
            }
        }

        if !has_original_middle_x {
            return Some(());
        }

        for index in 0..line_count {
            let Some(mut position) = self.read_text_position(labels, index) else {
                continue;
            };
            let x = position.x();
            if x < STANDARD_INFO_MIDDLE_TEXT_MIN_X || x > STANDARD_INFO_MIDDLE_TEXT_MAX_X {
                continue;
            }
            position.set_x(x + STANDARD_INFO_TEXT_POSITION_SHIFT_X);
            self.write_text_position(labels, index, position)?;
        }
        Some(())
    }

    fn center_player_resistance_icons(&self, widget: usize) -> Option<()> {
        for index in STANDARD_INFO_PLAYER_RESISTANCE_ICON_START_INDEX
            ..STANDARD_INFO_PLAYER_RESISTANCE_ICON_START_INDEX + 4
        {
            let Some(icon) =
                self.read_widget_array_entry(widget, STANDARD_INFO_PLAYER_STAT_ICONS_OFFSET, index)
            else {
                continue;
            };
            self.move_widget(icon, STANDARD_INFO_TEXT_POSITION_SHIFT_X, 0)?;
        }
        Some(())
    }

    fn center_mate_resistance_icons(&self, widget: usize, base_offset: usize) -> Option<()> {
        for index in STANDARD_INFO_PARTNER_RESISTANCE_ICON_START_INDEX
            ..STANDARD_INFO_PARTNER_RESISTANCE_ICON_START_INDEX + 4
        {
            let Some(icon) = self.read_widget_array_entry(widget, base_offset, index) else {
                continue;
            };
            let border = self.read_border(icon)?;
            if border.top_left_x != STANDARD_INFO_ORIG_MIDDLE_ICON_X
                && border.top_left_x != STANDARD_INFO_ORIG_MATE_RESISTANCE_RIGHT_X
            {
                continue;
            }
            self.move_widget(icon, STANDARD_INFO_TEXT_POSITION_SHIFT_X, 0)?;
        }
        Some(())
    }

    fn pin_player_stat_icons_to_center_panel(&self, widget: usize) -> Option<()> {
        let center_panel = self.read_embedded_widget(widget, STANDARD_INFO_CENTER_PANEL_OFFSET)?;
        let center_border = self.read_border(center_panel)?;
        let desired_x = center_border.top_left_x + STANDARD_INFO_MIDDLE_ICON_INSET_X;
        for index in 0..STANDARD_INFO_PLAYER_STAT_ICON_COUNT_BEFORE_RESISTANCE {
            if matches!(index, 2 | 5) {
                continue;
            }
            let Some(icon) =
                self.read_widget_array_entry(widget, STANDARD_INFO_PLAYER_STAT_ICONS_OFFSET, index)
            else {
                continue;
            };
            let border = self.read_border(icon)?;
            if border.top_left_x == desired_x {
                continue;
            }
            self.move_widget(icon, desired_x - border.top_left_x, 0)?;
        }
        Some(())
    }

    fn pin_mate_stat_icons_to_center_panel(&self, widget: usize, base_offset: usize) -> Option<()> {
        let center_panel = self.read_embedded_widget(widget, STANDARD_INFO_CENTER_PANEL_OFFSET)?;
        let center_border = self.read_border(center_panel)?;
        let desired_x = center_border.top_left_x + STANDARD_INFO_MIDDLE_ICON_INSET_X;
        for index in 0..STANDARD_INFO_PARTNER_STAT_ICON_COUNT_BEFORE_RESISTANCE {
            if index == 2 {
                continue;
            }
            let Some(icon) = self.read_widget_array_entry(widget, base_offset, index) else {
                continue;
            };
            let border = self.read_border(icon)?;
            if border.top_left_x == desired_x {
                continue;
            }
            self.move_widget(icon, desired_x - border.top_left_x, 0)?;
        }
        Some(())
    }

    fn move_widget_array_if_in_old_right_section(
        &self,
        widget: usize,
        base_offset: usize,
        count: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        for index in 0..count {
            let Some(current) = self.read_widget_array_entry(widget, base_offset, index) else {
                continue;
            };
            self.move_widget_if_in_old_right_section(current, counters)?;
        }
        Some(())
    }

    fn move_widget_array(
        &self,
        widget: usize,
        base_offset: usize,
        count: usize,
        inc_x: i16,
        inc_y: i16,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        for index in 0..count {
            let Some(current) = self.read_widget_array_entry(widget, base_offset, index) else {
                continue;
            };
            self.move_widget_if_needed(current, inc_x, inc_y, counters)?;
        }
        Some(())
    }

    fn center_partner_dropdown_fallback(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        let container = self
            .read_embedded_widget(widget, STANDARD_INFO_LEFT_STATS_PANEL_OFFSET)
            .or_else(|| self.read_embedded_widget(widget, STANDARD_INFO_LEFT_PANEL_OFFSET))?;
        let anchor_button =
            self.read_widget_array_entry(widget, STANDARD_INFO_PARTNER_DROPDOWN_BUTTONS_OFFSET, 0)?;
        let arrow_button =
            self.read_embedded_widget(widget, STANDARD_INFO_PARTNER_DROPDOWN_ARROW_OFFSET);

        let anchor_border = self.read_border(anchor_button)?;
        let arrow_border = arrow_button.and_then(|button| self.read_border(button));
        let button_width = anchor_border.width();
        let arrow_width = arrow_border.map(WidgetBorder::width).unwrap_or_default();
        let gap_width = arrow_border
            .map(|border| border.top_left_x - anchor_border.bot_right_x)
            .unwrap_or_default();
        let container_border = self.read_border(container)?;

        let total_width = button_width + gap_width + arrow_width;
        let desired_button_x =
            container_border.top_left_x + ((container_border.width() - total_width) / 2);
        let delta_x = desired_button_x - anchor_border.top_left_x;
        if delta_x != 0 {
            for index in 0..STANDARD_INFO_PARTNER_DROPDOWN_BUTTON_COUNT {
                let Some(button) = self.read_widget_array_entry(
                    widget,
                    STANDARD_INFO_PARTNER_DROPDOWN_BUTTONS_OFFSET,
                    index,
                ) else {
                    continue;
                };
                self.move_widget_if_needed(button, delta_x, 0, counters)?;
            }
        }

        if let (Some(arrow_button), Some(arrow_border)) = (arrow_button, arrow_border) {
            let desired_arrow_x = desired_button_x + button_width + gap_width;
            let arrow_delta_x = desired_arrow_x - arrow_border.top_left_x;
            if arrow_delta_x != 0 {
                self.move_widget_if_needed(arrow_button, arrow_delta_x, 0, counters)?;
            }
        }

        Some(())
    }

    fn align_visible_partner_icons_to_panels(
        &self,
        widget: usize,
        icon_base_offset: usize,
        icon_count: usize,
        panel_indices: &[usize],
        center_inside_panel: bool,
    ) -> Option<()> {
        let mut panel_borders = Vec::with_capacity(panel_indices.len());
        for panel_index in panel_indices {
            let Some(panel) = self.read_widget_array_entry(
                widget,
                STANDARD_INFO_PARTNER_RIGHT_PANELS_OFFSET,
                *panel_index,
            ) else {
                continue;
            };
            panel_borders.push(self.read_border(panel)?);
        }

        if panel_borders.is_empty() {
            return Some(());
        }

        let mut panel_used = vec![false; panel_borders.len()];
        for index in 0..icon_count {
            let Some(icon) = self.read_widget_array_entry(widget, icon_base_offset, index) else {
                continue;
            };
            if !self.is_widget_visible(icon).unwrap_or(true) {
                continue;
            }

            let icon_border = self.read_border(icon)?;
            let mut best_panel_index = None;
            let mut best_distance = i64::MAX;

            for (panel_slot, panel_border) in panel_borders.iter().enumerate() {
                if panel_used[panel_slot] || panel_border.width() <= 0 || panel_border.height() <= 0
                {
                    continue;
                }

                let delta_x = icon_border.top_left_x as i64 - panel_border.top_left_x as i64;
                let delta_y = icon_border.top_left_y as i64 - panel_border.top_left_y as i64;
                let distance = (delta_x * delta_x) + (delta_y * delta_y);
                if distance < best_distance {
                    best_distance = distance;
                    best_panel_index = Some(panel_slot);
                }
            }

            let Some(panel_slot) = best_panel_index else {
                continue;
            };
            panel_used[panel_slot] = true;
            let panel_border = panel_borders[panel_slot];

            let desired_x = if center_inside_panel {
                panel_border.top_left_x + ((panel_border.width() - icon_border.width()) / 2)
            } else {
                panel_border.top_left_x
            };
            let desired_y = if center_inside_panel {
                panel_border.top_left_y + ((panel_border.height() - icon_border.height()) / 2)
            } else {
                panel_border.top_left_y
            };

            let move_x = desired_x - icon_border.top_left_x;
            let move_y = desired_y - icon_border.top_left_y;
            if move_x != 0 || move_y != 0 {
                self.move_widget(icon, move_x, move_y)?;
            }
        }

        Some(())
    }

    fn align_partner_info_text_fallback(&self, widget: usize, labels: usize) -> Option<()> {
        const TOP_SLOT_PANEL_INDICES: [usize; 3] = [0, 1, 8];
        const BOTTOM_SLOT_PANEL_INDICES: [usize; 3] = [4, 5, 6];
        const SPECIALIST_PANEL_INDICES: [usize; 1] = [7];

        let top_slot_bounds = self.get_panel_group_bounds(widget, &TOP_SLOT_PANEL_INDICES);
        let bottom_slot_bounds = self.get_panel_group_bounds(widget, &BOTTOM_SLOT_PANEL_INDICES);
        let specialist_bounds = self.get_panel_group_bounds(widget, &SPECIALIST_PANEL_INDICES);

        let line_count = self.line_count(labels)?;
        for index in 0..line_count {
            let Some(mut text_position) = self.read_text_position(labels, index) else {
                continue;
            };

            if text_position.y() == STANDARD_INFO_ORIG_PARTNER_TITLE_Y {
                if let Some(bounds) = top_slot_bounds {
                    self.left_align_text_position_to_bounds_start(&mut text_position, bounds);
                    self.write_text_position(labels, index, text_position)?;
                }
                continue;
            }

            if text_position.y() == STANDARD_INFO_ORIG_PARTNER_SPECIALIST_TITLE_Y {
                if let Some(bounds) = top_slot_bounds.or(specialist_bounds) {
                    self.left_align_text_position_to_bounds_start(&mut text_position, bounds);
                    self.write_text_position(labels, index, text_position)?;
                }
                continue;
            }

            if text_position.y() == STANDARD_INFO_ORIG_PARTNER_AGILITY_Y {
                if let Some(bounds) = bottom_slot_bounds {
                    self.center_text_position_in_bounds(&mut text_position, bounds);
                    self.write_text_position(labels, index, text_position)?;
                }
                continue;
            }

            let x = text_position.x();
            if matches!(
                x,
                STANDARD_INFO_ORIG_STAT_X
                    | STANDARD_INFO_ORIG_INDENTED_X
                    | STANDARD_INFO_ORIG_BOTTOM_LEFT_X
                    | STANDARD_INFO_ORIG_BOTTOM_RIGHT_X
            ) {
                text_position.set_x(x + STANDARD_INFO_TEXT_POSITION_SHIFT_X);
                self.write_text_position(labels, index, text_position)?;
            }
        }

        Some(())
    }

    fn get_panel_group_bounds(
        &self,
        widget: usize,
        panel_indices: &[usize],
    ) -> Option<WidgetBorder> {
        let mut bounds: Option<WidgetBorder> = None;
        for panel_index in panel_indices {
            let Some(panel) = self.read_widget_array_entry(
                widget,
                STANDARD_INFO_PARTNER_RIGHT_PANELS_OFFSET,
                *panel_index,
            ) else {
                continue;
            };
            let border = self.read_border(panel)?;
            bounds = Some(match bounds {
                None => border,
                Some(existing) => WidgetBorder {
                    top_left_x: existing.top_left_x.min(border.top_left_x),
                    top_left_y: existing.top_left_y.min(border.top_left_y),
                    bot_right_x: existing.bot_right_x.max(border.bot_right_x),
                    bot_right_y: existing.bot_right_y.max(border.bot_right_y),
                },
            });
        }
        bounds
    }

    fn center_text_position_in_bounds(&self, position: &mut TextPosition, bounds: WidgetBorder) {
        let width = bounds.width();
        if width <= 0 {
            return;
        }

        let mut desired_px = self.measured_text_width(position.text_address());
        if desired_px <= 0 {
            desired_px = position.px_per_line();
        }
        desired_px += STANDARD_INFO_PARTNER_RIGHT_TEXT_PADDING_X * 2;

        let desired_x = bounds.top_left_x + ((width - desired_px) / 2);
        position.set_x(desired_x);
        position.set_px_per_line(desired_px);
    }

    fn left_align_text_position_to_bounds_start(
        &self,
        position: &mut TextPosition,
        bounds: WidgetBorder,
    ) {
        let width = bounds.width();
        if width <= 0 {
            return;
        }

        let mut desired_px = self.measured_text_width(position.text_address());
        if desired_px <= 0 {
            desired_px = position.px_per_line();
        }
        position.set_x(bounds.top_left_x);
        position.set_px_per_line(desired_px);
    }

    fn find_reputation_icon_widget(&self, widget: usize, depth: usize) -> Option<usize> {
        if depth > 3 {
            return None;
        }

        let children = self.child_slots(widget)?;
        for child in &children {
            if *child == 0 || !self.is_widget_like(*child) {
                continue;
            }
            let border = self.read_border(*child)?;
            if border.width() == STANDARD_INFO_ORIG_REPUTATION_ICON_WIDTH
                && border.height() == STANDARD_INFO_ORIG_REPUTATION_ICON_HEIGHT
                && (border.top_left_y - STANDARD_INFO_ORIG_REPUTATION_ICON_Y).abs() <= 2
                && border.top_left_x < STANDARD_INFO_MIDDLE_TEXT_MIN_X
            {
                return Some(*child);
            }
        }

        for child in children {
            if child == 0 || !self.is_widget_like(child) {
                continue;
            }
            if let Some(found) = self.find_reputation_icon_widget(child, depth + 1) {
                return Some(found);
            }
        }

        None
    }

    fn child_slots(&self, widget: usize) -> Option<Vec<usize>> {
        let list = self
            .client
            .try_read_value::<usize>(widget + TLBS_WIDGET_CHILDREN_OFFSET)?;
        if list == 0 {
            return Some(Vec::new());
        }

        let length = self
            .client
            .try_read_value::<u32>(list + TLIST_LENGTH_OFFSET)? as usize;
        if length > MAX_CHILDREN {
            return None;
        }

        let items = self
            .client
            .try_read_value::<usize>(list + TLIST_ITEMS_OFFSET)?;
        if items == 0 {
            return Some(Vec::new());
        }

        let mut children = Vec::with_capacity(length);
        for index in 0..length {
            children.push(
                self.client
                    .try_read_value::<usize>(items + index * size_of::<usize>())
                    .unwrap_or_default(),
            );
        }
        Some(children)
    }

    fn read_widget_array_entry(
        &self,
        widget: usize,
        base_offset: usize,
        index: usize,
    ) -> Option<usize> {
        let child = self
            .client
            .try_read_value::<usize>(widget + base_offset + index * size_of::<usize>())?;
        self.is_widget_like(child).then_some(child)
    }

    fn line_count(&self, labels: usize) -> Option<usize> {
        let line_count = self
            .client
            .try_read_value::<u16>(labels + LABELS_LINE_COUNT_OFFSET)?;
        let positions = self
            .client
            .try_read_value::<usize>(labels + LABELS_TEXT_POSITIONS_OFFSET)?;
        validated_composite_label_line_count(line_count, positions)
    }

    fn read_text_position(&self, labels: usize, index: usize) -> Option<TextPosition> {
        let line_count = self.line_count(labels)?;
        if index >= line_count {
            return None;
        }
        let positions = self
            .client
            .try_read_value::<usize>(labels + LABELS_TEXT_POSITIONS_OFFSET)?;
        if positions == 0 {
            return None;
        }
        self.client
            .try_read_value::<TextPosition>(positions + index * size_of::<TextPosition>())
    }

    fn write_text_position(
        &self,
        labels: usize,
        index: usize,
        position: TextPosition,
    ) -> Option<()> {
        let line_count = self.line_count(labels)?;
        if index >= line_count {
            return None;
        }
        let positions = self
            .client
            .try_read_value::<usize>(labels + LABELS_TEXT_POSITIONS_OFFSET)?;
        if positions == 0 {
            return None;
        }
        unsafe {
            self.client.write_value::<TextPosition>(
                positions + index * size_of::<TextPosition>(),
                position,
            );
        }
        Some(())
    }

    fn measured_or_minimum_text_width(&self, text_address: usize, minimum: i16) -> i16 {
        self.measured_text_width(text_address).max(minimum)
    }

    fn measured_text_width(&self, text_address: usize) -> i16 {
        let text = self.read_utf16_string(text_address, 128);
        if text.is_empty() {
            return 0;
        }

        unsafe {
            let dc = GetDC(null_mut());
            if dc.is_null() {
                return i16::try_from(text.len().saturating_mul(6)).unwrap_or(i16::MAX);
            }

            let font = GetStockObject(DEFAULT_GUI_FONT);
            let previous = SelectObject(dc, font);
            let mut size = SIZE { cx: 0, cy: 0 };
            let ok = GetTextExtentPoint32W(dc, text.as_ptr(), text.len() as i32, &mut size);
            if !previous.is_null() {
                let _ = SelectObject(dc, previous);
            }
            let _ = ReleaseDC(null_mut(), dc);

            if ok == 0 {
                return i16::try_from(text.len().saturating_mul(6)).unwrap_or(i16::MAX);
            }
            i16::try_from(size.cx).unwrap_or(i16::MAX)
        }
    }

    fn read_utf16_string(&self, address: usize, max_chars: usize) -> Vec<u16> {
        if address == 0 {
            return Vec::new();
        }

        let mut text = Vec::new();
        for index in 0..max_chars {
            let Some(ch) = self
                .client
                .try_read_value::<u16>(address + index * size_of::<u16>())
            else {
                break;
            };
            if ch == 0 {
                break;
            }
            text.push(ch);
        }
        text
    }

    fn is_likely_numeric_text(&self, address: usize) -> bool {
        let text = self.read_utf16_string(address, 128);
        if text.is_empty() {
            return false;
        }

        let mut has_digit = false;
        for ch in text {
            let Some(ch) = char::from_u32(ch as u32) else {
                continue;
            };
            if ch.is_ascii_digit() {
                has_digit = true;
                continue;
            }
            if ch.is_alphabetic() {
                return false;
            }
        }

        has_digit
    }

    fn is_widget_like(&self, widget: usize) -> bool {
        if widget == 0 {
            return false;
        }

        self.client.try_read_pointer(widget).is_some()
            && self.read_border(widget).is_some()
            && self
                .client
                .try_read_value::<usize>(widget + TLBS_WIDGET_CHILDREN_OFFSET)
                .is_some()
    }

    fn is_widget_visible(&self, widget: usize) -> Option<bool> {
        self.client
            .try_read_value::<u8>(widget + TLBS_WIDGET_VISIBLE_OFFSET)
            .map(|value| value != 0)
    }

    fn read_border(&self, widget: usize) -> Option<WidgetBorder> {
        self.client
            .try_read_value::<WidgetBorder>(widget + TLBS_WIDGET_BORDER_OFFSET)
    }

    fn write_border(&self, widget: usize, border: WidgetBorder) -> Option<()> {
        if !self.is_widget_like(widget) {
            return None;
        }
        unsafe {
            self.client
                .write_value::<WidgetBorder>(widget + TLBS_WIDGET_BORDER_OFFSET, border);
        }
        Some(())
    }

    fn read_embedded_widget(&self, widget: usize, offset: usize) -> Option<usize> {
        let child = self.client.try_read_value::<usize>(widget + offset)?;
        self.is_widget_like(child).then_some(child)
    }

    fn move_widget_if_in_old_right_section(
        &self,
        widget: usize,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        let border = self.read_border(widget)?;
        if border.top_left_x < STANDARD_INFO_ORIG_RIGHT_PANEL_X
            || border.top_left_x
                >= STANDARD_INFO_ORIG_RIGHT_PANEL_X + STANDARD_INFO_RIGHT_SECTION_SHIFT_X
        {
            return Some(());
        }
        self.move_widget_if_needed(widget, STANDARD_INFO_RIGHT_SECTION_SHIFT_X, 0, counters)
    }

    fn move_widget_if_needed(
        &self,
        widget: usize,
        inc_x: i16,
        inc_y: i16,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        if inc_x == 0 && inc_y == 0 {
            return Some(());
        }
        self.move_widget(widget, inc_x, inc_y)?;
        counters.shifted_widget_count += 1;
        Some(())
    }

    fn grow_width_if_needed(
        &self,
        widget: usize,
        delta_x: i16,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        self.grow_size_if_needed(widget, delta_x, 0, counters)
    }

    fn grow_size_if_needed(
        &self,
        widget: usize,
        delta_x: i16,
        delta_y: i16,
        counters: &mut StandardInfoCounters,
    ) -> Option<()> {
        if delta_x == 0 && delta_y == 0 {
            return Some(());
        }
        self.grow_widget(widget, delta_x, delta_y)?;
        counters.grown_widget_count += 1;
        Some(())
    }

    fn move_widget(&self, widget: usize, inc_x: i16, inc_y: i16) -> Option<()> {
        let mut border = self.read_border(widget)?;
        border.top_left_x += inc_x;
        border.bot_right_x += inc_x;
        border.top_left_y += inc_y;
        border.bot_right_y += inc_y;
        self.write_border(widget, border)
    }

    fn grow_widget(&self, widget: usize, delta_x: i16, delta_y: i16) -> Option<()> {
        let mut border = self.read_border(widget)?;
        border.bot_right_x += delta_x;
        border.bot_right_y += delta_y;
        self.write_border(widget, border)?;
        if self.is_custom_panel(widget) {
            let mut padding = self.read_image_padding(widget)?;
            padding.width_middle += delta_x;
            padding.pos_right += delta_x;
            padding.height_middle += delta_y;
            padding.pos_bot += delta_y;
            self.write_image_padding(widget, padding)?;
        }
        Some(())
    }

    fn is_custom_panel(&self, widget: usize) -> bool {
        let Some(expected_vtable) = self.custom_panel_vtable else {
            return false;
        };
        self.client.try_read_pointer(widget) == Some(expected_vtable)
    }

    fn read_image_padding(&self, widget: usize) -> Option<ImagePadding> {
        self.client
            .try_read_value::<ImagePadding>(widget + TEW_CUSTOM_PANEL_IMAGE_PADDING_OFFSET)
    }

    fn write_image_padding(&self, widget: usize, padding: ImagePadding) -> Option<()> {
        if !self.client.try_read_pointer(widget).is_some() {
            return None;
        }
        unsafe {
            self.client.write_value::<ImagePadding>(
                widget + TEW_CUSTOM_PANEL_IMAGE_PADDING_OFFSET,
                padding,
            );
        }
        Some(())
    }

    fn patch_immediate_u32(&self, address: usize, expected: u32, desired: u32) -> bool {
        let Some(current) = self.client.try_read_value::<u32>(address) else {
            return false;
        };
        if current == desired {
            return true;
        }
        if current != expected {
            return false;
        }
        let bytes = desired.to_le_bytes();
        unsafe { self.patch_memory(address, &bytes) }
    }

    fn patch_immediate_u32_at_offsets(
        &self,
        address: usize,
        expected: u32,
        desired: u32,
        offsets: &[usize],
    ) -> bool {
        for offset in offsets {
            let Some(candidate) = address.checked_add(*offset) else {
                continue;
            };
            let Some(current) = self.client.try_read_value::<u32>(candidate) else {
                continue;
            };
            if current == expected || current == desired {
                return self.patch_immediate_u32(candidate, expected, desired);
            }
        }

        false
    }

    fn constructor_scan_window(&self, anchor: usize) -> Option<(usize, &[u8])> {
        let scan_start = anchor.checked_sub(STANDARD_INFO_CONSTRUCTOR_SCAN_BACK)?;
        let scan = self
            .client
            .image_slice(scan_start, STANDARD_INFO_CONSTRUCTOR_SCAN_SIZE)?;
        Some((scan_start, scan))
    }

    fn patch_constructor_text_x(&self, anchor: usize, old_x: i16, new_x: i16) -> usize {
        if old_x == new_x {
            return 0;
        }
        let Some((scan_start, scan)) = self.constructor_scan_window(anchor) else {
            return 0;
        };
        let old_x = old_x as u16;
        let new_x = new_x as u16;
        let mut count = 0usize;

        for index in 0..scan.len().saturating_sub(39) {
            let window = &scan[index..];
            if window[0] != 0x66 || window[1] != 0xC7 || window[2] != 0x00 {
                continue;
            }
            if window[11] != 0x66 || window[12] != 0xC7 || window[13] != 0x40 || window[14] != 0x02
            {
                continue;
            }
            if window[23] != 0x66 || window[24] != 0xC7 || window[25] != 0x40 || window[26] != 0x04
            {
                continue;
            }
            if window[35] != 0x66 || window[36] != 0xC7 || window[37] != 0x40 || window[38] != 0x06
            {
                continue;
            }

            let immediate = u16::from_le_bytes([window[3], window[4]]);
            if immediate == new_x {
                count += 1;
                continue;
            }
            if immediate != old_x {
                continue;
            }

            let patch_address = scan_start + index + 3;
            if unsafe { self.patch_memory(patch_address, &new_x.to_le_bytes()) } {
                count += 1;
            }
        }

        count
    }

    fn patch_constructor_panel_border(
        &self,
        anchor: usize,
        old_x: u32,
        old_y: u32,
        old_width: u32,
        old_height: u32,
        new_x: u32,
        new_width: u32,
    ) -> usize {
        let Some((scan_start, scan)) = self.constructor_scan_window(anchor) else {
            return 0;
        };
        let mut count = 0usize;

        for index in 0..scan.len().saturating_sub(64) {
            let window = &scan[index..];

            let (push_size, current_height) = match window[0] {
                0x6A => (2usize, window[1] as u32),
                0x68 => (
                    5usize,
                    u32::from_le_bytes([window[1], window[2], window[3], window[4]]),
                ),
                _ => continue,
            };

            if window[push_size] != 0x8D
                || window[push_size + 1] != 0x85
                || window[push_size + 6] != 0x50
                || window[push_size + 7] != 0xB9
                || window[push_size + 12] != 0xBA
                || window[push_size + 17] != 0xB8
                || window[push_size + 22] != 0xE8
            {
                continue;
            }

            let current_width = u32::from_le_bytes([
                window[push_size + 8],
                window[push_size + 9],
                window[push_size + 10],
                window[push_size + 11],
            ]);
            let current_y = u32::from_le_bytes([
                window[push_size + 13],
                window[push_size + 14],
                window[push_size + 15],
                window[push_size + 16],
            ]);
            let current_x = u32::from_le_bytes([
                window[push_size + 18],
                window[push_size + 19],
                window[push_size + 20],
                window[push_size + 21],
            ]);

            if current_y != old_y || current_height != old_height {
                continue;
            }
            if current_x == new_x && current_width == new_width {
                count += 1;
                continue;
            }
            if current_x != old_x || current_width != old_width {
                continue;
            }

            let width_address = scan_start + index + push_size + 8;
            let x_address = scan_start + index + push_size + 18;
            let width_ok = unsafe { self.patch_memory(width_address, &new_width.to_le_bytes()) };
            let x_ok = unsafe { self.patch_memory(x_address, &new_x.to_le_bytes()) };
            if width_ok && x_ok {
                count += 1;
            }
        }

        count
    }

    fn patch_constructor_mate_stat_icon_positions(&self, anchor: usize) -> usize {
        const ICON_SIDE: u32 = 0x15;
        const CENTER_STAT_Y: &[u32] = &[0x42, 0x58, 0x84, 0x9A, 0xB0, 0xC6, 0xDC];
        const LEFT_RESISTANCE_Y: &[u32] = &[0xF2, 0x108];
        const RIGHT_RESISTANCE_Y: &[u32] = &[0xF3, 0x109];

        let desired_center_stat_x = (STANDARD_INFO_ORIG_CENTER_PANEL_X
            + STANDARD_INFO_CENTER_PANEL_SHIFT_X
            + STANDARD_INFO_MIDDLE_ICON_INSET_X) as u32;
        let desired_left_resistance_x =
            (STANDARD_INFO_ORIG_MIDDLE_ICON_X + STANDARD_INFO_TEXT_POSITION_SHIFT_X) as u32;
        let desired_right_resistance_x = (STANDARD_INFO_ORIG_MATE_RESISTANCE_RIGHT_X
            + STANDARD_INFO_TEXT_POSITION_SHIFT_X) as u32;

        let mut count = 0;
        for y in CENTER_STAT_Y {
            count += self.patch_constructor_panel_border(
                anchor,
                STANDARD_INFO_ORIG_MIDDLE_ICON_X as u32,
                *y,
                ICON_SIDE,
                ICON_SIDE,
                desired_center_stat_x,
                ICON_SIDE,
            );
        }
        for y in LEFT_RESISTANCE_Y {
            count += self.patch_constructor_panel_border(
                anchor,
                STANDARD_INFO_ORIG_MIDDLE_ICON_X as u32,
                *y,
                ICON_SIDE,
                ICON_SIDE,
                desired_left_resistance_x,
                ICON_SIDE,
            );
        }
        for y in RIGHT_RESISTANCE_Y {
            count += self.patch_constructor_panel_border(
                anchor,
                STANDARD_INFO_ORIG_MATE_RESISTANCE_RIGHT_X as u32,
                *y,
                ICON_SIDE,
                ICON_SIDE,
                desired_right_resistance_x,
                ICON_SIDE,
            );
        }
        count
    }

    fn patch_constructor_pet_training_text_positions(&self, anchor: usize) -> usize {
        const STANDARD_INFO_PET_TRAINING_TEXT_ROWS: &[(u32, u16)] = &[
            (0x130, 0x37),
            (0x140, 0x5F),
            (0x150, 0x73),
            (0x160, 0x87),
            (0x170, 0xA0),
            (0x180, 0xB4),
            (0x190, 0xC8),
            (0x1A0, 0xDC),
            (0x1B0, 0xF0),
            (0x1C0, 0x109),
        ];

        let Some((scan_start, scan)) = self.constructor_scan_window(anchor) else {
            return 0;
        };

        let mut count = 0;
        for (row_offset, row_y) in STANDARD_INFO_PET_TRAINING_TEXT_ROWS {
            if self.patch_constructor_pet_training_text_row_ebp(
                scan_start,
                scan,
                *row_offset,
                *row_y,
            ) || self.patch_constructor_pet_training_text_row_esi(
                scan_start,
                scan,
                *row_offset,
                *row_y,
            ) {
                count += 1;
            }
        }
        count
    }

    fn patch_constructor_pet_training_text_row_ebp(
        &self,
        scan_start: usize,
        scan: &[u8],
        row_offset: u32,
        row_y: u16,
    ) -> bool {
        const PATTERN_LEN: usize = 49;
        let row_offset = row_offset.to_le_bytes();
        let row_y = row_y.to_le_bytes();
        let width = STANDARD_INFO_PET_TRAINING_TEXT_WIDTH.to_le_bytes();
        let line_spacing = STANDARD_INFO_PET_TRAINING_TEXT_LINE_SPACING.to_le_bytes();

        for index in 0..scan.len().saturating_sub(PATTERN_LEN) {
            let window = &scan[index..index + PATTERN_LEN];
            if window[0..6] != [0x8B, 0x86, 0x8C, 0x00, 0x00, 0x00] {
                continue;
            }
            if window[6] != 0x05 || window[7..11] != row_offset {
                continue;
            }
            if window[11] != 0x89 || window[12] != 0x45 {
                continue;
            }
            let slot = window[13];
            if window[14..20] != [0x8B, 0x45, slot, 0x66, 0xC7, 0x00] {
                continue;
            }
            if window[22..29] != [0x8B, 0x45, slot, 0x66, 0xC7, 0x40, 0x02] {
                continue;
            }
            if window[29..31] != row_y {
                continue;
            }
            if window[31..38] != [0x8B, 0x45, slot, 0x66, 0xC7, 0x40, 0x04] {
                continue;
            }
            if window[38..40] != width {
                continue;
            }
            if window[40..47] != [0x8B, 0x45, slot, 0x66, 0xC7, 0x40, 0x06] {
                continue;
            }
            if window[47..49] != line_spacing {
                continue;
            }

            return self.patch_constructor_pet_training_text_x(scan_start + index + 20);
        }
        false
    }

    fn patch_constructor_pet_training_text_row_esi(
        &self,
        scan_start: usize,
        scan: &[u8],
        row_offset: u32,
        row_y: u16,
    ) -> bool {
        const PATTERN_LEN: usize = 36;
        let row_offset = row_offset.to_le_bytes();
        let row_y = row_y.to_le_bytes();
        let width = STANDARD_INFO_PET_TRAINING_TEXT_WIDTH.to_le_bytes();
        let line_spacing = STANDARD_INFO_PET_TRAINING_TEXT_LINE_SPACING.to_le_bytes();

        for index in 0..scan.len().saturating_sub(PATTERN_LEN) {
            let window = &scan[index..index + PATTERN_LEN];
            if window[0..6] != [0x8B, 0x86, 0x8C, 0x00, 0x00, 0x00] {
                continue;
            }
            if window[6] != 0x05 || window[7..11] != row_offset {
                continue;
            }
            if window[11..16] != [0x8B, 0xF0, 0x66, 0xC7, 0x06] {
                continue;
            }
            if window[18..22] != [0x66, 0xC7, 0x46, 0x02] {
                continue;
            }
            if window[22..24] != row_y {
                continue;
            }
            if window[24..28] != [0x66, 0xC7, 0x46, 0x04] {
                continue;
            }
            if window[28..30] != width {
                continue;
            }
            if window[30..34] != [0x66, 0xC7, 0x46, 0x06] {
                continue;
            }
            if window[34..36] != line_spacing {
                continue;
            }

            return self.patch_constructor_pet_training_text_x(scan_start + index + 16);
        }
        false
    }

    fn patch_constructor_pet_training_text_x(&self, patch_address: usize) -> bool {
        let Some(current) = self.client.try_read_value::<u16>(patch_address) else {
            return false;
        };
        let expected = STANDARD_INFO_ORIG_PET_TRAINING_TEXT_X as u16;
        let desired = STANDARD_INFO_PET_TRAINING_TEXT_X as u16;
        if current == desired {
            return true;
        }
        if current != expected {
            return false;
        }
        unsafe { self.patch_memory(patch_address, &desired.to_le_bytes()) }
    }

    unsafe fn patch_memory(&self, address: usize, bytes: &[u8]) -> bool {
        unsafe { patch_memory(address, bytes) }
    }
}

fn validated_composite_label_line_count(line_count: u16, positions: usize) -> Option<usize> {
    (line_count <= MAX_COMPOSITE_LABEL_LINE_COUNT && positions != 0).then_some(line_count as usize)
}

unsafe fn patch_memory(address: usize, bytes: &[u8]) -> bool {
    let mut old_protect = 0;
    if unsafe {
        VirtualProtect(
            address as *const _,
            bytes.len(),
            PAGE_EXECUTE_READWRITE,
            &mut old_protect,
        )
    } == 0
    {
        return false;
    }

    unsafe {
        std::ptr::copy_nonoverlapping(bytes.as_ptr(), address as *mut u8, bytes.len());
    }

    let mut restore_protect = 0;
    let _ = unsafe {
        VirtualProtect(
            address as *const _,
            bytes.len(),
            old_protect,
            &mut restore_protect,
        )
    };
    true
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn composite_label_line_count_rejects_unbounded_ui_work() {
        assert_eq!(validated_composite_label_line_count(30, 0x1000), Some(30));
        assert_eq!(validated_composite_label_line_count(64, 0x1000), Some(64));
        assert_eq!(validated_composite_label_line_count(65, 0x1000), None);
        assert_eq!(validated_composite_label_line_count(u16::MAX, 0x1000), None);
        assert_eq!(validated_composite_label_line_count(30, 0), None);
    }

    #[test]
    fn standard_info_hook_rejects_unresolved_widget_pointers() {
        let source = include_str!("ui.rs").replace("\r\n", "\n");
        let production_source = source.split("\n#[cfg(test)]\nmod tests").next().unwrap();

        assert!(
            production_source.contains("is_character_standard_info_widget(widget)"),
            "hook-provided widgets must be verified against the resolved TNTNewCharacterStandardInfoWidget before layout mutation"
        );
    }

    #[test]
    fn standard_info_dynamic_refresh_keeps_tamed_pet_trainer_sp_layout_shifted() {
        let source = include_str!("ui.rs").replace("\r\n", "\n");
        let production_source = source.split("\n#[cfg(test)]\nmod tests").next().unwrap();
        let refresh_function = production_source
            .split("fn refresh_dynamic_companion_text_layout")
            .nth(1)
            .and_then(|tail| tail.split("fn resize_left_section_widgets").next())
            .expect("standard-info dynamic companion refresh should exist");

        assert!(
            refresh_function.contains("STANDARD_INFO_PET_INFO_LABELS_OFFSET")
                && refresh_function.contains("shift_middle_text_positions(pet_info_labels)")
                && refresh_function.contains(
                    "pin_mate_stat_icons_to_center_panel(widget, STANDARD_INFO_PET_STAT_ICONS_OFFSET)"
                )
                && refresh_function.contains(
                    "center_mate_resistance_icons(widget, STANDARD_INFO_PET_STAT_ICONS_OFFSET)"
                ),
            "tamed-pet trainer SP labels and icons live in the pet block and must be refreshed after the initial resize"
        );
    }

    #[test]
    fn standard_info_pet_training_text_is_owned_by_right_star_panel_constructor_patch() {
        let source = include_str!("ui.rs").replace("\r\n", "\n");
        let production_source = source.split("\n#[cfg(test)]\nmod tests").next().unwrap();
        let refresh_function = production_source
            .split("fn refresh_dynamic_companion_text_layout")
            .nth(1)
            .and_then(|tail| tail.split("fn resize_left_section_widgets").next())
            .expect("standard-info dynamic companion refresh should exist");
        let constructor_function = production_source
            .split("pub fn patch_character_standard_info_constructor_layout")
            .nth(1)
            .and_then(|tail| tail.split("pub fn find_widget").next())
            .expect("standard-info constructor patch should exist");
        let patch_function = production_source
            .split("fn patch_constructor_pet_training_text_positions")
            .nth(1)
            .and_then(|tail| tail.split("unsafe fn patch_memory").next())
            .expect("pet training row-table constructor patch should exist");

        assert!(
            !refresh_function.contains("align_pet_training_text_to_right_panel")
                && production_source
                    .contains("const STANDARD_INFO_ORIG_PET_TRAINING_TEXT_X: i16 = 0x187;")
                && production_source
                    .contains("const STANDARD_INFO_PET_TRAINING_TEXT_X: i16 = 0x222;")
                && production_source.contains("STANDARD_INFO_PET_TRAINING_TEXT_ROWS")
                && constructor_function
                    .contains("patch_constructor_pet_training_text_positions(base_offset_location)")
                && !constructor_function.contains(
                    "STANDARD_INFO_ORIG_PET_TRAINING_TEXT_X,\n            STANDARD_INFO_PET_TRAINING_TEXT_X",
                )
                && patch_function.contains("0x130")
                && patch_function.contains("0x1C0")
                && patch_function.contains("STANDARD_INFO_PET_TRAINING_TEXT_WIDTH")
                && patch_function.contains("STANDARD_INFO_PET_TRAINING_TEXT_LINE_SPACING"),
            "pet training/star rows are initialized in the late pet row table at positions +0x130..+0x1c0; the SDK must patch that table, not the unrelated broad 0x187 text helper"
        );
    }

    #[test]
    fn standard_info_constructor_scan_reaches_tamed_pet_trainer_sp_block() {
        let source = include_str!("ui.rs").replace("\r\n", "\n");
        let production_source = source.split("\n#[cfg(test)]\nmod tests").next().unwrap();

        assert!(
            production_source
                .contains("const STANDARD_INFO_CONSTRUCTOR_SCAN_SIZE: usize = 0x12000;")
                && production_source.contains("patch_constructor_mate_stat_icon_positions"),
            "the constructor patch scan must reach the pet trainer SP block and later pet training row table"
        );
    }

    #[test]
    fn standard_info_beautified_windows_still_run_dynamic_companion_refresh() {
        let source = include_str!("ui.rs").replace("\r\n", "\n");
        let production_source = source.split("\n#[cfg(test)]\nmod tests").next().unwrap();
        let refresh_count = production_source
            .matches(
                "if self.is_widget_fully_beautified(widget) {\n            self.refresh_dynamic_companion_text_layout(widget)?;",
            )
            .count();

        assert_eq!(
            refresh_count, 2,
            "both standard-info patch entrypoints must keep refreshing companion text/icons even after the window is marked beautified"
        );
    }

    #[test]
    fn character_creation_requirement_patch_keeps_ctor_martial_creation_level_at_56() {
        assert_eq!(
            &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW[13..17],
            &[0x38, 0x00, 0x00, 0x00]
        );
        let patch = ExactBytePatch {
            symbol: &[],
            expected: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW,
            desired: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW,
            scan_expected_window: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW,
            scan_desired_window: &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW,
            scan_patch_offset: 0,
        };
        let mut image = vec![0x90; 16];
        let expected_offset = image.len();
        image.extend_from_slice(&CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW);

        assert_eq!(
            classify_exact_byte_patch(
                &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW,
                &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_EXPECTED_WINDOW,
                &CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW,
            ),
            Some(ExactBytePatchState::Patch)
        );
        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::Patch))
        );

        let mut image = vec![0x90; 16];
        image.extend_from_slice(&CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_DESIRED_WINDOW);
        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::AlreadyPatched))
        );
    }

    #[test]
    fn character_creation_requirement_patch_keeps_selection_creation_levels_at_56() {
        for range in [3..7, 10..14, 27..31, 34..38] {
            assert_eq!(
                &CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW[range],
                &[0x38, 0x00, 0x00, 0x00]
            );
        }

        let patch = ExactBytePatch {
            symbol: &[],
            expected: &CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW,
            desired: &CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW,
            scan_expected_window: &CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW,
            scan_desired_window: &CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW,
            scan_patch_offset: 0,
        };
        let mut image = vec![0x90; 16];
        let expected_offset = image.len();
        image.extend_from_slice(&CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW);

        assert_eq!(
            classify_exact_byte_patch(
                &CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW,
                &CHAR_CREATE_SELECTION_REQUIREMENT_EXPECTED_WINDOW,
                &CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW,
            ),
            Some(ExactBytePatchState::Patch)
        );
        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::Patch))
        );

        let mut image = vec![0x90; 16];
        image.extend_from_slice(&CHAR_CREATE_SELECTION_REQUIREMENT_DESIRED_WINDOW);
        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::AlreadyPatched))
        );
    }

    #[test]
    fn character_creation_requirement_patches_use_manifest_symbols() {
        let source = include_str!("ui.rs");
        let production_source = source.split("\n#[cfg(test)]").next().unwrap_or(source);
        let function = production_source
            .split("pub fn patch_creation_requirements_to_56")
            .nth(1)
            .and_then(|tail| tail.split("fn patch_utf16_literal").next())
            .expect("patch_creation_requirements_to_56 should exist");

        assert!(function.contains("SYMBOL_CHAR_CREATE_CTOR_MARTIAL_REQUIREMENT_PATCH"));
        assert!(function.contains("SYMBOL_CHAR_CREATE_SELECTION_REQUIREMENT_PATCH"));
        assert!(
            !function.contains("symbol: &[]"),
            "character creation requirement patches should resolve by manifest symbol before falling back to full-image scans"
        );
    }

    #[test]
    fn character_creation_special_class_button_patch_forces_stock_unlocked_branch() {
        assert_eq!(
            CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW,
            [0x80, 0xBE, 0x6C, 0x01, 0x00, 0x00, 0x00, 0x74, 0x67]
        );
        assert_eq!(
            CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW,
            [0x80, 0xBE, 0x6C, 0x01, 0x00, 0x00, 0x00, 0x90, 0x90]
        );
        assert!(
            !CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW
                .windows(4)
                .any(|window| window == [0x08, 0x01, 0x00, 0x5F])
                && !CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW
                    .windows(4)
                    .any(|window| window == [0x0A, 0x01, 0x00, 0x5F]),
            "the special class unlock must only force the stock unlocked branch, not rewrite class button art templates",
        );

        let patch = ExactBytePatch {
            symbol: &[],
            expected: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW,
            desired: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW,
            scan_expected_window: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW,
            scan_desired_window: &CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW,
            scan_patch_offset: 0,
        };
        let mut image = vec![0x90; 16];
        let expected_offset = image.len();
        image.extend_from_slice(&CHAR_CREATE_SPECIAL_CLASS_UNLOCK_EXPECTED_WINDOW);

        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::Patch))
        );

        let mut image = vec![0x90; 16];
        image.extend_from_slice(&CHAR_CREATE_SPECIAL_CLASS_UNLOCK_DESIRED_WINDOW);
        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::AlreadyPatched))
        );
    }

    #[test]
    fn character_creation_special_class_button_patch_uses_manifest_symbol() {
        let source = include_str!("ui.rs");
        let production_source = source.split("\n#[cfg(test)]").next().unwrap_or(source);
        let function = production_source
            .split("pub fn patch_special_class_button_unlocked")
            .nth(1)
            .and_then(|tail| tail.split("fn patch_utf16_literal").next())
            .expect("patch_special_class_button_unlocked should exist");

        assert!(function.contains("SYMBOL_CHAR_CREATE_SPECIAL_CLASS_UNLOCK_PATCH"));
        assert!(
            !function.contains("symbol: &[]"),
            "special class button unlock patch should resolve by manifest symbol before falling back to full-image scans"
        );
    }

    #[test]
    fn upgrade_guri_bar_scan_finds_expected_duration_before_up_gr_literal() {
        let mut image = vec![0x90; 32];
        let expected_offset = image.len() + 3;
        image.extend_from_slice(&[
            0x6A, 0xFE, 0x68, 0x88, 0x13, 0x00, 0x00, 0x68, 0x52, 0x09, 0x00, 0x00,
        ]);
        image.extend_from_slice(&[0x90; 64]);
        image.extend_from_slice(&[
            0x06, 0x00, 0x00, 0x00, b'u', b'p', b'_', b'g', b'r', b' ', 0x00, 0x00,
        ]);

        let scan = find_upgrade_guri_bar_duration_patch_offsets(&image, 1_000);

        assert_eq!(scan.patch_offsets, vec![expected_offset]);
        assert_eq!(scan.already_patched_count, 0);
    }

    #[test]
    fn upgrade_guri_bar_scan_finds_all_duration_branches_before_up_gr_literal() {
        let mut image = vec![0x90; 32];

        image.extend_from_slice(&[
            0x6A, 0xFD, 0x68, 0x88, 0x13, 0x00, 0x00, 0x68, 0xDC, 0x0A, 0x00, 0x00,
        ]);
        let first_expected_offset = image.len() + 3;
        image.extend_from_slice(&[0x6A, 0xFE, 0x68, 0x88, 0x13, 0x00, 0x00, 0x56]);
        image.extend_from_slice(&[0x90; 24]);
        let second_expected_offset = image.len() + 3;
        image.extend_from_slice(&[
            0x6A, 0xFE, 0x68, 0x88, 0x13, 0x00, 0x00, 0x68, 0x4F, 0x09, 0x00, 0x00,
        ]);
        image.extend_from_slice(&[0x90; 24]);
        let third_expected_offset = image.len() + 3;
        image.extend_from_slice(&[
            0x6A, 0xFE, 0x68, 0x88, 0x13, 0x00, 0x00, 0x68, 0x52, 0x09, 0x00, 0x00,
        ]);
        image.extend_from_slice(&[0x90; 64]);
        image.extend_from_slice(&[
            0x06, 0x00, 0x00, 0x00, b'u', b'p', b'_', b'g', b'r', b' ', 0x00, 0x00,
        ]);

        let scan = find_upgrade_guri_bar_duration_patch_offsets(&image, 1_000);

        assert_eq!(
            scan.patch_offsets,
            vec![
                first_expected_offset,
                second_expected_offset,
                third_expected_offset
            ]
        );
        assert_eq!(scan.already_patched_count, 0);
    }

    #[test]
    fn upgrade_guri_bar_scan_does_not_match_unrelated_duration_without_up_gr_literal() {
        let image = [
            0x6A, 0xFE, 0x68, 0x88, 0x13, 0x00, 0x00, 0x68, 0x52, 0x09, 0x00, 0x00,
        ];

        let scan = find_upgrade_guri_bar_duration_patch_offsets(&image, 1_000);

        assert!(scan.patch_offsets.is_empty());
        assert_eq!(scan.already_patched_count, 0);
    }

    #[test]
    #[ignore = "performance guard for full-client image patch scans"]
    fn byte_window_scan_rejects_large_miss_quickly() {
        let image = vec![0xA1; 8 * 1024 * 1024];
        let needle = [0xA1, 0x88, 0xEA, 0x78, 0x00, 0x8B, 0x00, 0x8B];

        let started = std::time::Instant::now();
        let found = find_next_subslice(&image, &needle);
        let elapsed = started.elapsed();

        assert_eq!(found, None);
        assert!(
            elapsed.as_millis() < 20,
            "full-image negative patch scan took {} ms",
            elapsed.as_millis()
        );
    }

    #[test]
    fn standard_info_bottom_tab_button_is_not_bottom_chrome() {
        let bottom_band_top = 0x190;
        let right_aligned_tab = WidgetBorder {
            top_left_x: STANDARD_INFO_DEFAULT_WIDTH - 95,
            top_left_y: bottom_band_top + 8,
            bot_right_x: STANDARD_INFO_DEFAULT_WIDTH,
            bot_right_y: bottom_band_top + 40,
        };

        assert!(!StandardInfoBindings::is_standard_info_bottom_right_chrome(
            right_aligned_tab,
            bottom_band_top,
        ));
    }

    #[test]
    fn standard_info_wide_bottom_frame_is_bottom_chrome() {
        let bottom_band_top = 0x190;
        let wide_bottom_frame = WidgetBorder {
            top_left_x: 0,
            top_left_y: bottom_band_top + 8,
            bot_right_x: STANDARD_INFO_DEFAULT_WIDTH,
            bot_right_y: bottom_band_top + 40,
        };

        assert!(StandardInfoBindings::is_standard_info_bottom_right_chrome(
            wide_bottom_frame,
            bottom_band_top,
        ));
    }

    #[test]
    fn ftpt_type2_patch_replaces_ignored_max_arg_with_packet_max_arg() {
        let state = classify_exact_byte_patch(
            &FTPT_TYPE2_PUSH_ZERO_BYTES,
            &FTPT_TYPE2_PUSH_ZERO_BYTES,
            &FTPT_TYPE2_PUSH_MAX_ARG_BYTES,
        );

        assert_eq!(state, Some(ExactBytePatchState::Patch));
        assert_eq!(FTPT_TYPE2_PUSH_MAX_ARG_BYTES, [0x57, 0x90]);
    }

    #[test]
    fn ftpt_holy_style_patch_uses_stack_arg_without_changing_instruction_width() {
        let state = classify_exact_byte_patch(
            &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
            &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
            &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
        );

        assert_eq!(state, Some(ExactBytePatchState::Patch));
        assert_eq!(
            FTPT_HOLY_STYLE_FIXED_MAX_BYTES.len(),
            FTPT_HOLY_STYLE_PACKET_MAX_BYTES.len()
        );
        assert_eq!(
            FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
            [0x8B, 0x55, 0x08, 0x90, 0x90]
        );
    }

    #[test]
    fn ftpt_type2_main_max_patch_uses_stack_arg_without_changing_instruction_width() {
        let patch = ExactBytePatch {
            symbol: SYMBOL_FTPT_TYPE2_MAIN_MAX_SOURCE_PATCH,
            expected: &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
            desired: &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
            scan_expected_window: &FTPT_TYPE2_MAIN_MAX_EXPECTED_WINDOW,
            scan_desired_window: &FTPT_TYPE2_MAIN_MAX_DESIRED_WINDOW,
            scan_patch_offset: FTPT_TYPE2_MAIN_MAX_SCAN_PATCH_OFFSET,
        };
        let mut image = vec![0x90; 16];
        let expected_offset = image.len() + FTPT_TYPE2_MAIN_MAX_SCAN_PATCH_OFFSET;
        image.extend_from_slice(&FTPT_TYPE2_MAIN_MAX_EXPECTED_WINDOW);

        assert_eq!(
            find_exact_byte_patch_window(&image, patch),
            Some((expected_offset, ExactBytePatchState::Patch))
        );
        assert_eq!(
            FTPT_TYPE2_MAIN_MAX_EXPECTED_WINDOW.len(),
            FTPT_TYPE2_MAIN_MAX_DESIRED_WINDOW.len()
        );
    }

    #[test]
    fn ftpt_type2_text_literal_patches_redirect_only_case2_literal_uses() {
        let desired_address = 0x1234_5678;

        for (patch, expected_opcode, patch_offset) in [
            (
                ImmediateAddressPatch {
                    symbol: SYMBOL_FTPT_TYPE2_TEXT_MAX_LITERAL_PUSH_PATCH,
                    opcode: FTPT_TYPE2_TEXT_LITERAL_PUSH_OPCODE,
                    expected_address: FTPT_TYPE2_TEXT_LITERAL_ADDRESS,
                    scan_expected_window: &FTPT_TYPE2_TEXT_LITERAL_PUSH_EXPECTED_WINDOW,
                    scan_patch_offset: FTPT_TYPE2_TEXT_LITERAL_PUSH_SCAN_PATCH_OFFSET,
                },
                FTPT_TYPE2_TEXT_LITERAL_PUSH_OPCODE,
                FTPT_TYPE2_TEXT_LITERAL_PUSH_SCAN_PATCH_OFFSET,
            ),
            (
                ImmediateAddressPatch {
                    symbol: SYMBOL_FTPT_TYPE2_TEXT_MAX_LITERAL_CONCAT_PATCH,
                    opcode: FTPT_TYPE2_TEXT_LITERAL_MOV_EDX_OPCODE,
                    expected_address: FTPT_TYPE2_TEXT_LITERAL_ADDRESS,
                    scan_expected_window: &FTPT_TYPE2_TEXT_LITERAL_CONCAT_EXPECTED_WINDOW,
                    scan_patch_offset: FTPT_TYPE2_TEXT_LITERAL_CONCAT_SCAN_PATCH_OFFSET,
                },
                FTPT_TYPE2_TEXT_LITERAL_MOV_EDX_OPCODE,
                FTPT_TYPE2_TEXT_LITERAL_CONCAT_SCAN_PATCH_OFFSET,
            ),
        ] {
            let expected = build_immediate_address_patch_bytes(
                expected_opcode,
                FTPT_TYPE2_TEXT_LITERAL_ADDRESS,
            );
            let desired = build_immediate_address_patch_bytes(expected_opcode, desired_address);
            let mut image = vec![0x90; 16];
            let expected_offset = image.len() + patch_offset;
            image.extend_from_slice(patch.scan_expected_window);

            assert_eq!(
                classify_immediate_address_patch(&expected, patch, desired_address),
                Some(ExactBytePatchState::Patch)
            );
            assert_eq!(
                classify_immediate_address_patch(&desired, patch, desired_address),
                Some(ExactBytePatchState::AlreadyPatched)
            );
            assert_eq!(
                find_immediate_address_patch_window(&image, patch, desired_address),
                Some((expected_offset, ExactBytePatchState::Patch))
            );
        }
    }

    #[test]
    fn ftpt_visible_patches_use_packet_current_and_max_without_changing_instruction_width() {
        assert_eq!(
            classify_exact_byte_patch(
                &FTPT_VISIBLE_FIXED_MAX_BYTES,
                &FTPT_VISIBLE_FIXED_MAX_BYTES,
                &FTPT_VISIBLE_C0_PACKET_MAX_BYTES,
            ),
            Some(ExactBytePatchState::Patch)
        );
        assert_eq!(
            classify_exact_byte_patch(
                &FTPT_VISIBLE_FIXED_MAX_BYTES,
                &FTPT_VISIBLE_FIXED_MAX_BYTES,
                &FTPT_VISIBLE_B0_PACKET_MAX_BYTES,
            ),
            Some(ExactBytePatchState::Patch)
        );
        assert_eq!(
            FTPT_VISIBLE_FIXED_MAX_BYTES.len(),
            FTPT_VISIBLE_C0_PACKET_MAX_BYTES.len()
        );
        assert_eq!(
            FTPT_VISIBLE_FIXED_MAX_BYTES.len(),
            FTPT_VISIBLE_B0_PACKET_MAX_BYTES.len()
        );
        assert_eq!(
            classify_exact_byte_patch(
                &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                &FTPT_VISIBLE_C0_PACKET_VALUE_BYTES,
            ),
            Some(ExactBytePatchState::Patch)
        );
        assert_eq!(
            classify_exact_byte_patch(
                &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                &FTPT_VISIBLE_B0_PACKET_VALUE_BYTES,
            ),
            Some(ExactBytePatchState::Patch)
        );
    }

    #[test]
    fn ftpt_visible_patch_scan_uses_unique_handler_windows() {
        for (patch, window, desired_window) in [
            (
                ExactBytePatch {
                    symbol: SYMBOL_FTPT_VISIBLE_C0_MAX_SOURCE_PATCH,
                    expected: &FTPT_VISIBLE_FIXED_MAX_BYTES,
                    desired: &FTPT_VISIBLE_C0_PACKET_MAX_BYTES,
                    scan_expected_window: &FTPT_VISIBLE_C0_MAX_EXPECTED_WINDOW,
                    scan_desired_window: &FTPT_VISIBLE_C0_MAX_DESIRED_WINDOW,
                    scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
                },
                &FTPT_VISIBLE_C0_MAX_EXPECTED_WINDOW[..],
                &FTPT_VISIBLE_C0_MAX_DESIRED_WINDOW[..],
            ),
            (
                ExactBytePatch {
                    symbol: SYMBOL_FTPT_VISIBLE_C0_VALUE_SOURCE_PATCH,
                    expected: &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                    desired: &FTPT_VISIBLE_C0_PACKET_VALUE_BYTES,
                    scan_expected_window: &FTPT_VISIBLE_C0_VALUE_EXPECTED_WINDOW,
                    scan_desired_window: &FTPT_VISIBLE_C0_VALUE_DESIRED_WINDOW,
                    scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
                },
                &FTPT_VISIBLE_C0_VALUE_EXPECTED_WINDOW[..],
                &FTPT_VISIBLE_C0_VALUE_DESIRED_WINDOW[..],
            ),
            (
                ExactBytePatch {
                    symbol: SYMBOL_FTPT_VISIBLE_B0_MAX_SOURCE_PATCH,
                    expected: &FTPT_VISIBLE_FIXED_MAX_BYTES,
                    desired: &FTPT_VISIBLE_B0_PACKET_MAX_BYTES,
                    scan_expected_window: &FTPT_VISIBLE_B0_MAX_EXPECTED_WINDOW,
                    scan_desired_window: &FTPT_VISIBLE_B0_MAX_DESIRED_WINDOW,
                    scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
                },
                &FTPT_VISIBLE_B0_MAX_EXPECTED_WINDOW[..],
                &FTPT_VISIBLE_B0_MAX_DESIRED_WINDOW[..],
            ),
            (
                ExactBytePatch {
                    symbol: SYMBOL_FTPT_VISIBLE_B0_VALUE_SOURCE_PATCH,
                    expected: &FTPT_VISIBLE_PERCENT_VALUE_BYTES,
                    desired: &FTPT_VISIBLE_B0_PACKET_VALUE_BYTES,
                    scan_expected_window: &FTPT_VISIBLE_B0_VALUE_EXPECTED_WINDOW,
                    scan_desired_window: &FTPT_VISIBLE_B0_VALUE_DESIRED_WINDOW,
                    scan_patch_offset: FTPT_VISIBLE_SCAN_PATCH_OFFSET,
                },
                &FTPT_VISIBLE_B0_VALUE_EXPECTED_WINDOW[..],
                &FTPT_VISIBLE_B0_VALUE_DESIRED_WINDOW[..],
            ),
        ] {
            let mut image = vec![0x90; 16];
            let expected_offset = image.len() + FTPT_VISIBLE_SCAN_PATCH_OFFSET;
            image.extend_from_slice(window);

            assert_eq!(
                find_exact_byte_patch_window(&image, patch),
                Some((expected_offset, ExactBytePatchState::Patch))
            );

            let mut image = vec![0x90; 16];
            image.extend_from_slice(desired_window);

            assert_eq!(
                find_exact_byte_patch_window(&image, patch),
                Some((expected_offset, ExactBytePatchState::AlreadyPatched))
            );
        }
    }

    #[test]
    fn self_server_visibility_label_branch_patch_skips_bottom_label_block() {
        assert_eq!(
            classify_exact_byte_patch(
                &SELF_SERVER_VISIBILITY_LABEL_BRANCH_EXPECTED_BYTES,
                &SELF_SERVER_VISIBILITY_LABEL_BRANCH_EXPECTED_BYTES,
                &SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES,
            ),
            Some(ExactBytePatchState::Patch)
        );
        assert_eq!(
            classify_exact_byte_patch(
                &SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES,
                &SELF_SERVER_VISIBILITY_LABEL_BRANCH_EXPECTED_BYTES,
                &SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES,
            ),
            Some(ExactBytePatchState::AlreadyPatched)
        );
        assert_eq!(
            SELF_SERVER_VISIBILITY_LABEL_BRANCH_DESIRED_BYTES,
            [0xE9, 0xCF, 0x00, 0x00, 0x00, 0x90],
            "the stock long JNZ at 0x006ED333 must become an unconditional jump to the existing clear-label block"
        );
    }

    #[test]
    fn exact_byte_patch_accepts_already_patched_bytes() {
        let state = classify_exact_byte_patch(
            &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
            &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
            &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
        );

        assert_eq!(state, Some(ExactBytePatchState::AlreadyPatched));
    }

    #[test]
    fn ftpt_patch_scan_finds_expected_instruction_windows() {
        let patch = ExactBytePatch {
            symbol: SYMBOL_FTPT_TYPE2_PUSH_MAX_ARG_PATCH,
            expected: &FTPT_TYPE2_PUSH_ZERO_BYTES,
            desired: &FTPT_TYPE2_PUSH_MAX_ARG_BYTES,
            scan_expected_window: &FTPT_TYPE2_EXPECTED_WINDOW,
            scan_desired_window: &FTPT_TYPE2_DESIRED_WINDOW,
            scan_patch_offset: FTPT_TYPE2_SCAN_PATCH_OFFSET,
        };
        let mut image = vec![0x90; 16];
        let expected_offset = image.len() + FTPT_TYPE2_SCAN_PATCH_OFFSET;
        image.extend_from_slice(&FTPT_TYPE2_EXPECTED_WINDOW);

        let found = find_exact_byte_patch_window(&image, patch);

        assert_eq!(found, Some((expected_offset, ExactBytePatchState::Patch)));
    }

    #[test]
    fn ftpt_patch_scan_accepts_already_patched_instruction_windows() {
        let patch = ExactBytePatch {
            symbol: SYMBOL_FTPT_HOLY_STYLE_MAX_SOURCE_PATCH,
            expected: &FTPT_HOLY_STYLE_FIXED_MAX_BYTES,
            desired: &FTPT_HOLY_STYLE_PACKET_MAX_BYTES,
            scan_expected_window: &FTPT_HOLY_STYLE_EXPECTED_WINDOW,
            scan_desired_window: &FTPT_HOLY_STYLE_DESIRED_WINDOW,
            scan_patch_offset: FTPT_HOLY_STYLE_SCAN_PATCH_OFFSET,
        };
        let mut image = vec![0x90; 16];
        let expected_offset = image.len() + FTPT_HOLY_STYLE_SCAN_PATCH_OFFSET;
        image.extend_from_slice(&FTPT_HOLY_STYLE_DESIRED_WINDOW);

        let found = find_exact_byte_patch_window(&image, patch);

        assert_eq!(
            found,
            Some((expected_offset, ExactBytePatchState::AlreadyPatched))
        );
    }
}
