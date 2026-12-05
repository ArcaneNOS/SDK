use crate::manifest::ClientManifest;
use std::mem::size_of;

#[derive(Debug, thiserror::Error)]
pub enum LayoutValidationError {
    #[error("manifest is missing layout metadata for {layout}")]
    MissingLayout { layout: &'static str },
    #[error("layout {layout} expected size {expected:#x} but manifest declared {actual:#x}")]
    SizeMismatch {
        layout: &'static str,
        expected: usize,
        actual: usize,
    },
    #[error(
        "layout {layout} field {field} expected offset {expected:#x} but manifest declared {actual:#x}"
    )]
    OffsetMismatch {
        layout: &'static str,
        field: &'static str,
        expected: usize,
        actual: usize,
    },
}

pub trait ClientLayout {
    const NAME: &'static str;

    fn expected_size() -> usize;

    fn expected_offsets() -> &'static [(&'static str, usize)] {
        &[]
    }
}

macro_rules! opaque_layout {
    ($name:ident, $size:expr) => {
        #[repr(C)]
        pub struct $name {
            pub raw: [u8; $size],
        }

        impl ClientLayout for $name {
            const NAME: &'static str = stringify!($name);

            fn expected_size() -> usize {
                size_of::<Self>()
            }
        }
    };
}

#[repr(C)]
pub struct TObject {
    pub vtable: u32,
}

impl ClientLayout for TObject {
    const NAME: &'static str = "TObject";

    fn expected_size() -> usize {
        size_of::<Self>()
    }
}

opaque_layout!(TGameRootWidget, 0x24);
opaque_layout!(TLBSWidgetHandler, 0x478);
opaque_layout!(TSceneManager, 0xA0);
opaque_layout!(TNTCItemDataList, 0x20);

#[repr(C)]
pub struct TPlayerObjManager {
    pub raw: [u8; 0xB8],
}

impl ClientLayout for TPlayerObjManager {
    const NAME: &'static str = "TPlayerObjManager";

    fn expected_size() -> usize {
        size_of::<Self>()
    }

    fn expected_offsets() -> &'static [(&'static str, usize)] {
        &[("characterId", 0x24)]
    }
}

#[repr(C, packed(1))]
pub struct TNTMotionSkillData {
    pub id: i32,
    pub effect_id: i32,
    pub unknown08: [u8; 0x0C],
    pub name: *mut i8,
    pub motion_family: i16,
    pub skill_type: i16,
    pub unknown1c: [u8; 0x28],
    pub detail_text: *mut i8,
    pub unknown48: [u8; 0x20],
    pub special_kind: i32,
    pub unknown6c: [u8; 0x7C],
    pub requirement_text: *mut i8,
    pub unknownec: [u8; 0x1A0],
    pub cooldown_ms: i32,
}

impl ClientLayout for TNTMotionSkillData {
    const NAME: &'static str = "TNTMotionSkillData";

    fn expected_size() -> usize {
        size_of::<Self>()
    }

    fn expected_offsets() -> &'static [(&'static str, usize)] {
        &[
            ("id", 0x00),
            ("effectId", 0x04),
            ("name", 0x14),
            ("motionFamily", 0x18),
            ("type", 0x1A),
            ("detailText", 0x44),
            ("specialKind", 0x68),
            ("requirementText", 0xE8),
            ("cooldownMs", 0x28C),
        ]
    }
}

#[repr(C, packed(1))]
pub struct TNTMotionRuntimeState {
    pub unknown00: [u8; 0x08],
    pub skill_data: *mut TNTMotionSkillData,
    pub icon_id_packed: i32,
    pub state_type: u8,
    pub state_flags: u8,
    pub unknown12: [u8; 0x0E],
    pub cooldown_total_ms: u32,
    pub cooldown_start_tick: u32,
}

impl ClientLayout for TNTMotionRuntimeState {
    const NAME: &'static str = "TNTMotionRuntimeState";

    fn expected_size() -> usize {
        size_of::<Self>()
    }

    fn expected_offsets() -> &'static [(&'static str, usize)] {
        &[
            ("skillData", 0x08),
            ("iconIdPacked", 0x0C),
            ("stateType", 0x10),
            ("stateFlags", 0x11),
            ("cooldownTotalMs", 0x20),
            ("cooldownStartTick", 0x24),
        ]
    }
}

#[repr(C, packed(1))]
pub struct TNTMotionListItem {
    pub runtime_state: *mut TNTMotionRuntimeState,
    pub flags04: u32,
    pub unknown08: u32,
    pub unknown0c: u32,
    pub unknown10: u32,
    pub unknown14: u32,
    pub unknown18: u32,
    pub unknown1c: u32,
}

impl ClientLayout for TNTMotionListItem {
    const NAME: &'static str = "TNTMotionListItem";

    fn expected_size() -> usize {
        size_of::<Self>()
    }

    fn expected_offsets() -> &'static [(&'static str, usize)] {
        &[("runtimeState", 0x00)]
    }
}

#[repr(C, packed(1))]
pub struct BattlePassMissionRow {
    pub mission_select_id: i16,
    pub mission_type: i16,
    pub mission_group: i16,
    pub unknown06: i16,
    pub unknown08: i16,
    pub row_state: i16,
    pub current_value: i32,
    pub target_value: i32,
    pub parameter_value: i32,
    pub aux_icon_value: i32,
    pub aux_icon_variant: i32,
    pub aux_item_vnum: i32,
    pub aux_item_count: i32,
    pub aux_item_extra: i32,
    pub raw_status_value: i32,
    pub parameter_text: u32,
}

impl ClientLayout for BattlePassMissionRow {
    const NAME: &'static str = "BattlePassMissionRow";

    fn expected_size() -> usize {
        size_of::<Self>()
    }

    fn expected_offsets() -> &'static [(&'static str, usize)] {
        &[
            ("missionSelectId", 0x00),
            ("missionType", 0x02),
            ("missionGroup", 0x04),
            ("rowState", 0x0A),
            ("currentValue", 0x0C),
            ("targetValue", 0x10),
            ("parameterValue", 0x14),
            ("auxIconValue", 0x18),
            ("auxIconVariant", 0x1C),
            ("auxItemVnum", 0x20),
            ("auxItemCount", 0x24),
            ("auxItemExtra", 0x28),
            ("rawStatusValue", 0x2C),
            ("parameterText", 0x30),
        ]
    }
}

pub struct LayoutValidator<'a> {
    manifest: &'a ClientManifest,
}

impl<'a> LayoutValidator<'a> {
    pub fn new(manifest: &'a ClientManifest) -> Self {
        Self { manifest }
    }

    pub fn validate_ported_core_layouts(&self) -> Result<(), LayoutValidationError> {
        self.validate::<TObject>()?;
        self.validate::<TGameRootWidget>()?;
        self.validate::<TLBSWidgetHandler>()?;
        self.validate::<TSceneManager>()?;
        self.validate::<TPlayerObjManager>()?;
        self.validate::<TNTCItemDataList>()?;
        self.validate::<TNTMotionSkillData>()?;
        self.validate::<TNTMotionRuntimeState>()?;
        self.validate::<TNTMotionListItem>()?;
        self.validate::<BattlePassMissionRow>()?;
        Ok(())
    }

    pub fn validate<T: ClientLayout>(&self) -> Result<(), LayoutValidationError> {
        let layout = self
            .manifest
            .layout(T::NAME)
            .ok_or(LayoutValidationError::MissingLayout { layout: T::NAME })?;

        let Some(actual_size) = layout.size else {
            return Err(LayoutValidationError::MissingLayout { layout: T::NAME });
        };
        let expected_size = T::expected_size();
        if actual_size as usize != expected_size {
            return Err(LayoutValidationError::SizeMismatch {
                layout: T::NAME,
                expected: expected_size,
                actual: actual_size as usize,
            });
        }

        for (field, expected) in T::expected_offsets() {
            if let Some(actual) = layout.offsets.get(*field) {
                if *actual as usize != *expected {
                    return Err(LayoutValidationError::OffsetMismatch {
                        layout: T::NAME,
                        field,
                        expected: *expected,
                        actual: *actual as usize,
                    });
                }
            }
        }

        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::mem::offset_of;

    #[test]
    fn battle_pass_layout_matches_expected_offsets() {
        assert_eq!(size_of::<BattlePassMissionRow>(), 0x34);
        assert_eq!(offset_of!(BattlePassMissionRow, mission_select_id), 0x00);
        assert_eq!(offset_of!(BattlePassMissionRow, mission_type), 0x02);
        assert_eq!(offset_of!(BattlePassMissionRow, mission_group), 0x04);
        assert_eq!(offset_of!(BattlePassMissionRow, row_state), 0x0A);
        assert_eq!(offset_of!(BattlePassMissionRow, current_value), 0x0C);
        assert_eq!(offset_of!(BattlePassMissionRow, target_value), 0x10);
        assert_eq!(offset_of!(BattlePassMissionRow, parameter_value), 0x14);
        assert_eq!(offset_of!(BattlePassMissionRow, aux_icon_value), 0x18);
        assert_eq!(offset_of!(BattlePassMissionRow, aux_icon_variant), 0x1C);
        assert_eq!(offset_of!(BattlePassMissionRow, aux_item_vnum), 0x20);
        assert_eq!(offset_of!(BattlePassMissionRow, aux_item_count), 0x24);
        assert_eq!(offset_of!(BattlePassMissionRow, aux_item_extra), 0x28);
        assert_eq!(offset_of!(BattlePassMissionRow, raw_status_value), 0x2C);
        assert_eq!(offset_of!(BattlePassMissionRow, parameter_text), 0x30);
    }

    #[test]
    fn motion_layouts_match_expected_offsets() {
        assert_eq!(size_of::<TNTMotionSkillData>(), 0x290);
        assert_eq!(offset_of!(TNTMotionSkillData, id), 0x00);
        assert_eq!(offset_of!(TNTMotionSkillData, effect_id), 0x04);
        assert_eq!(offset_of!(TNTMotionSkillData, name), 0x14);
        assert_eq!(offset_of!(TNTMotionSkillData, motion_family), 0x18);
        assert_eq!(offset_of!(TNTMotionSkillData, skill_type), 0x1A);
        assert_eq!(offset_of!(TNTMotionSkillData, detail_text), 0x44);
        assert_eq!(offset_of!(TNTMotionSkillData, special_kind), 0x68);
        assert_eq!(offset_of!(TNTMotionSkillData, requirement_text), 0xE8);
        assert_eq!(offset_of!(TNTMotionSkillData, cooldown_ms), 0x28C);

        assert_eq!(size_of::<TNTMotionRuntimeState>(), 0x28);
        assert_eq!(offset_of!(TNTMotionRuntimeState, skill_data), 0x08);
        assert_eq!(offset_of!(TNTMotionRuntimeState, icon_id_packed), 0x0C);
        assert_eq!(offset_of!(TNTMotionRuntimeState, state_type), 0x10);
        assert_eq!(offset_of!(TNTMotionRuntimeState, state_flags), 0x11);
        assert_eq!(offset_of!(TNTMotionRuntimeState, cooldown_total_ms), 0x20);
        assert_eq!(offset_of!(TNTMotionRuntimeState, cooldown_start_tick), 0x24);

        assert_eq!(size_of::<TNTMotionListItem>(), 0x20);
        assert_eq!(offset_of!(TNTMotionListItem, runtime_state), 0x00);
    }
}
