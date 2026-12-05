use super::catalog::MotionEmoteConfigEntry;
use super::hotkeys::{build_motion_detail_text, build_motion_display_name};
use anyhow::Context;
use arcane_sdk_bindings::{
    TNTMotionListItem, TNTMotionRuntimeState, TNTMotionSkillData, VerifiedClient,
    push_motion_list_item,
};
use std::mem::size_of;
use std::sync::Arc;

const MOTION_WIDGET_LIST_OFFSET: usize = 0x168;
const MOTION_LIST_ITEMS_OFFSET: usize = 0x04;
const MOTION_LIST_LENGTH_OFFSET: usize = 0x08;

const MOTION_ITEM_ENTRY_ID_OFFSET: usize = 0x08;
const MOTION_STATE_ENTRY_ID_OFFSET: usize = 0x1E;
const SYMBOL_TNT_NEW_CHARACTER_SKILL_INFO_WIDGET: &[u8] = &[
    0xC2, 0xA7, 0x98, 0x61, 0x67, 0x12, 0x3B, 0x33, 0xDF, 0xE3, 0x95, 0xB4, 0x5E, 0x68, 0x12, 0x10,
    0xCD, 0xD0, 0xF0, 0x93, 0x9B, 0x5B, 0x6E, 0x04, 0x19, 0xC8, 0xE0, 0x80, 0x9F, 0xA9,
];

#[derive(Default)]
pub struct MotionEmoteUiController {
    client: Option<Arc<VerifiedClient>>,
    entries_config: Vec<MotionEmoteConfigEntry>,
    entries: Vec<InjectedMotionEntry>,
    bound_motion_list: Option<usize>,
}

impl MotionEmoteUiController {
    pub fn new(client: Arc<VerifiedClient>, entries_config: Vec<MotionEmoteConfigEntry>) -> Self {
        Self {
            client: Some(client),
            entries_config,
            ..Self::default()
        }
    }

    pub fn tick(&mut self) -> anyhow::Result<()> {
        if self.entries_config.is_empty() {
            return Ok(());
        }

        let Some(client) = self.client.clone() else {
            return Ok(());
        };
        let Some(widget) =
            client.resolve_symbol_encoded(SYMBOL_TNT_NEW_CHARACTER_SKILL_INFO_WIDGET)
        else {
            self.bound_motion_list = None;
            return Ok(());
        };
        if widget == 0 {
            self.bound_motion_list = None;
            return Ok(());
        }

        let motion_list = client
            .try_read_value::<usize>(widget + MOTION_WIDGET_LIST_OFFSET)
            .unwrap_or_default();
        if motion_list == 0 {
            self.bound_motion_list = None;
            return Ok(());
        }

        if self.contains_custom_entries(client.as_ref(), motion_list)? {
            self.bound_motion_list = Some(motion_list);
            return Ok(());
        }

        let template_item = self
            .find_template_item(client.as_ref(), motion_list)?
            .context("failed finding a native motion template entry")?;
        if self.entries.len() != self.entries_config.len() {
            self.entries = self
                .entries_config
                .iter()
                .map(|entry| InjectedMotionEntry::clone_from_template(template_item, entry))
                .collect::<anyhow::Result<Vec<_>>>()?;
        }
        for (entry, config) in self.entries.iter_mut().zip(self.entries_config.iter()) {
            entry.refresh_text(config);
        }

        self.append_entries(client.as_ref(), motion_list)?;
        if self.bound_motion_list != Some(motion_list) {
            log::info!(
                "Injected {} custom motion entry definition(s) into list 0x{motion_list:08X}",
                self.entries.len()
            );
        }
        self.bound_motion_list = Some(motion_list);
        Ok(())
    }

    fn contains_custom_entries(
        &self,
        client: &VerifiedClient,
        motion_list: usize,
    ) -> anyhow::Result<bool> {
        let existing_len = client
            .try_read_value::<u32>(motion_list + MOTION_LIST_LENGTH_OFFSET)
            .unwrap_or_default() as usize;
        let items = client
            .try_read_value::<usize>(motion_list + MOTION_LIST_ITEMS_OFFSET)
            .unwrap_or_default();
        if existing_len == 0 || items == 0 {
            return Ok(false);
        }

        let mut found = 0usize;
        for index in 0..existing_len {
            let Some(item_ptr) = client.try_read_value::<usize>(items + index * size_of::<usize>())
            else {
                continue;
            };
            let Some(entry_id) = motion_entry_id(item_ptr as *const TNTMotionListItem) else {
                continue;
            };
            if self
                .entries_config
                .iter()
                .any(|entry| entry.definition.entry_id == entry_id)
            {
                found += 1;
            }
        }

        Ok(found >= self.entries_config.len())
    }

    fn find_template_item(
        &self,
        client: &VerifiedClient,
        motion_list: usize,
    ) -> anyhow::Result<Option<*const TNTMotionListItem>> {
        let existing_len = client
            .try_read_value::<u32>(motion_list + MOTION_LIST_LENGTH_OFFSET)
            .unwrap_or_default() as usize;
        let items = client
            .try_read_value::<usize>(motion_list + MOTION_LIST_ITEMS_OFFSET)
            .unwrap_or_default();
        if existing_len == 0 || items == 0 {
            return Ok(None);
        }

        let mut fallback = None;
        for index in 0..existing_len {
            let Some(item_ptr) = client.try_read_value::<usize>(items + index * size_of::<usize>())
            else {
                continue;
            };
            let item = item_ptr as *const TNTMotionListItem;
            let Some(skill) = motion_skill_data(item) else {
                continue;
            };
            let skill_type = unsafe { std::ptr::addr_of!((*skill).skill_type).read_unaligned() };
            let motion_family =
                unsafe { std::ptr::addr_of!((*skill).motion_family).read_unaligned() };
            let effect_id = unsafe { std::ptr::addr_of!((*skill).effect_id).read_unaligned() };
            let skill_id = unsafe { std::ptr::addr_of!((*skill).id).read_unaligned() };
            if skill_type != 3 || motion_family != 10 || effect_id <= 0 {
                continue;
            }

            if fallback.is_none() {
                fallback = Some(item);
            }

            if (973..=1000).contains(&skill_id) && effect_id >= 5000 {
                return Ok(Some(item));
            }
        }

        Ok(fallback)
    }

    fn append_entries(
        &mut self,
        client: &VerifiedClient,
        motion_list: usize,
    ) -> anyhow::Result<()> {
        let existing_len = client
            .try_read_value::<u32>(motion_list + MOTION_LIST_LENGTH_OFFSET)
            .unwrap_or_default() as usize;
        let items = client
            .try_read_value::<usize>(motion_list + MOTION_LIST_ITEMS_OFFSET)
            .unwrap_or_default();
        let mut existing_entry_ids = Vec::with_capacity(existing_len);

        if items != 0 {
            for index in 0..existing_len {
                let Some(item_ptr) =
                    client.try_read_value::<usize>(items + index * size_of::<usize>())
                else {
                    continue;
                };
                let Some(entry_id) = motion_entry_id(item_ptr as *const TNTMotionListItem) else {
                    continue;
                };
                existing_entry_ids.push(entry_id);
            }
        }

        let mut appended = 0usize;
        for entry in &self.entries {
            if existing_entry_ids.contains(&entry.entry_id()) {
                continue;
            }
            push_motion_list_item(motion_list, entry.item_address())
                .context("failed pushing a custom motion entry into the native list")?;
            appended += 1;
        }

        anyhow::ensure!(
            appended > 0 || self.contains_custom_entries(client, motion_list)?,
            "native motion list append did not persist custom entries"
        );
        Ok(())
    }
}

struct InjectedMotionEntry {
    config: MotionEmoteConfigEntry,
    name_storage: Vec<u8>,
    detail_storage: Vec<u8>,
    item: Box<TNTMotionListItem>,
    state: Box<TNTMotionRuntimeState>,
    skill: Box<TNTMotionSkillData>,
}

unsafe impl Send for InjectedMotionEntry {}
unsafe impl Send for MotionEmoteUiController {}

impl InjectedMotionEntry {
    fn clone_from_template(
        template_item: *const TNTMotionListItem,
        config: &MotionEmoteConfigEntry,
    ) -> anyhow::Result<Self> {
        anyhow::ensure!(!template_item.is_null(), "motion template item is null");
        let template_state = unsafe { (*template_item).runtime_state };
        anyhow::ensure!(
            !template_state.is_null(),
            "motion template runtime state is null"
        );
        let template_skill = unsafe { (*template_state).skill_data };
        anyhow::ensure!(
            !template_skill.is_null(),
            "motion template skill data is null"
        );

        let mut item = Box::new(unsafe { std::ptr::read(template_item) });
        let mut state = Box::new(unsafe { std::ptr::read(template_state) });
        let mut skill = Box::new(unsafe { std::ptr::read(template_skill) });

        let definition = &config.definition;
        let name =
            build_delphi_ansi_string(&build_motion_display_name(&definition.name, config.hotkey));
        let detail =
            build_delphi_ansi_string(&build_motion_detail_text(&definition.name, config.hotkey));
        let name_ptr = delphi_ansi_ptr(&name);
        let detail_ptr = delphi_ansi_ptr(&detail);

        item.runtime_state = &mut *state;
        state.skill_data = &mut *skill;
        state.cooldown_total_ms = 0;
        state.cooldown_start_tick = 0;
        set_motion_item_entry_id(&mut item, definition.entry_id);
        set_motion_state_entry_id(&mut state, definition.entry_id);
        set_motion_state_slot_icon(&mut state, definition.slot_icon_id);

        skill.id = definition.entry_id;
        skill.effect_id = definition.slot_icon_id as i32;
        skill.name = name_ptr;
        skill.motion_family = 10;
        skill.skill_type = 3;
        skill.detail_text = detail_ptr;
        skill.requirement_text = detail_ptr;
        skill.cooldown_ms = 0;
        skill.special_kind = 0;

        let mut entry = Self {
            config: config.clone(),
            name_storage: name,
            detail_storage: detail,
            item,
            state,
            skill,
        };
        entry.refresh_text(config);
        Ok(entry)
    }

    fn item_address(&self) -> usize {
        (&*self.item as *const TNTMotionListItem) as usize
    }

    fn entry_id(&self) -> i32 {
        self.skill.id
    }

    fn refresh_text(&mut self, config: &MotionEmoteConfigEntry) {
        self.config = config.clone();
        let display_name = build_motion_display_name(&config.definition.name, config.hotkey);
        let detail_text = build_motion_detail_text(&config.definition.name, config.hotkey);
        self.name_storage = build_delphi_ansi_string(&display_name);
        self.detail_storage = build_delphi_ansi_string(&detail_text);
        let name_ptr = delphi_ansi_ptr(&self.name_storage);
        let detail_ptr = delphi_ansi_ptr(&self.detail_storage);

        self.skill.name = name_ptr;
        self.skill.detail_text = detail_ptr;
        self.skill.requirement_text = detail_ptr;
        self.skill.id = config.definition.entry_id;
        self.skill.effect_id = config.definition.slot_icon_id as i32;
        self.skill.motion_family = 10;
        self.skill.skill_type = 3;
        self.skill.cooldown_ms = 0;
        self.skill.special_kind = 0;

        self.item.runtime_state = &mut *self.state;
        self.state.skill_data = &mut *self.skill;
        self.state.cooldown_total_ms = 0;
        self.state.cooldown_start_tick = 0;
        set_motion_item_entry_id(&mut self.item, config.definition.entry_id);
        set_motion_state_entry_id(&mut self.state, config.definition.entry_id);
        set_motion_state_slot_icon(&mut self.state, config.definition.slot_icon_id);
    }
}

fn build_delphi_ansi_string(text: &str) -> Vec<u8> {
    let bytes = text.as_bytes();
    let mut buffer = Vec::with_capacity(8 + bytes.len() + 1);
    buffer.extend_from_slice(&1u32.to_le_bytes());
    buffer.extend_from_slice(&(bytes.len() as u32).to_le_bytes());
    buffer.extend_from_slice(bytes);
    buffer.push(0);
    buffer
}

fn delphi_ansi_ptr(buffer: &[u8]) -> *mut i8 {
    unsafe { buffer.as_ptr().add(8) as *mut i8 }
}

fn motion_skill_data(item: *const TNTMotionListItem) -> Option<*mut TNTMotionSkillData> {
    if item.is_null() {
        return None;
    }
    let runtime_state = unsafe { (*item).runtime_state };
    if runtime_state.is_null() {
        return None;
    }
    let skill_data = unsafe { (*runtime_state).skill_data };
    if skill_data.is_null() {
        return None;
    }
    Some(skill_data)
}

fn motion_entry_id(item: *const TNTMotionListItem) -> Option<i32> {
    Some(unsafe { (*motion_skill_data(item)?).id })
}

fn set_motion_item_entry_id(item: &mut TNTMotionListItem, entry_id: i32) {
    unsafe {
        *((&mut *item as *mut TNTMotionListItem as *mut u8).add(MOTION_ITEM_ENTRY_ID_OFFSET)
            as *mut i16) = entry_id as i16;
    }
}

fn set_motion_state_entry_id(state: &mut TNTMotionRuntimeState, entry_id: i32) {
    unsafe {
        *((&mut *state as *mut TNTMotionRuntimeState as *mut u8).add(MOTION_STATE_ENTRY_ID_OFFSET)
            as *mut i16) = entry_id as i16;
    }
}

fn set_motion_state_slot_icon(state: &mut TNTMotionRuntimeState, slot_icon_id: i16) {
    state.icon_id_packed =
        ((0xFFFFu32) << 16 | u16::from_ne_bytes(slot_icon_id.to_ne_bytes()) as u32) as i32;
}
