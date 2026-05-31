pub mod client;
pub mod hook;
pub mod layout;
pub mod manifest;
pub mod ui;

pub use client::{ClientBindings, ClientVerificationError, CurrentExecutable, VerifiedClient};
pub use hook::{
    ClientPacketGateway, InstalledTrampoline, NativeBridgeError, PartnerAutoCastAccessor,
    activate_native_emote, push_motion_list_item,
};
pub use layout::{
    BattlePassMissionRow, LayoutValidationError, LayoutValidator, TGameRootWidget,
    TLBSWidgetHandler, TNTCItemDataList, TNTMotionListItem, TNTMotionRuntimeState,
    TNTMotionSkillData, TObject, TPlayerObjManager, TSceneManager,
};
pub use manifest::{
    ClientManifest, ExecutableFingerprint, LayoutEntry, ManifestMetadata, ManifestSymbol,
    SingletonEntry,
};
pub use ui::{
    CharacterCreationBadgeLiteralPatchResult, CharacterCreationBindings,
    CharacterCreationRequirementPatchResult, CompanionSkillBarBindings,
    CompanionSkillBarLayoutResult, CompanionSkillSlotActivity, FtptGaugeBindings,
    FtptGaugePatchResult, ItemBuffSlotLimitBindings, ItemBuffSlotLimitPatchResult,
    SelfServerVisibilityLabelBindings, SelfServerVisibilityLabelPatchResult, StandardInfoBindings,
    StandardInfoPatchResult, UpgradeGuriBarDurationPatchResult, UpgradeGuriBarTimingBindings,
    WidgetBorder,
};

#[cfg(windows)]
pub mod ffi {
    #[repr(C)]
    pub struct ArcaneTrampolineHandle {
        _private: [u8; 0],
    }
}
