mod battle_pass;
mod community_quests;
mod core;
mod pillar_of_hope_prompt;
mod raid_box_drop;
mod raid_list;

pub use battle_pass::{
    BattlePassAuxiliaryMode, BattlePassAuxiliarySnapshot, BattlePassFeature,
    BattlePassMissionPanelSnapshot, BattlePassMissionParameter, BattlePassMissionRow,
    BattlePassMissionRowState, BattlePassOpenStatePayload, BattlePassRewardRow,
    BattlePassRewardState, BattlePassRewardTrackSnapshot, BattlePassState, BattlePassStateSnapshot,
    BattlePassTemplateCatalog, apply_battle_pass_packet,
};
pub use community_quests::{
    CommunityQuestFeature, CommunityQuestRewardType, CommunityQuestRow, CommunityQuestSnapshot,
    CommunityQuestState, CommunityQuestType,
};
pub use core::{
    CharacterCustomizationCatalog, CharacterFeature, ConnectionFeature, DiscordFeature,
    DiscordPresenceSnapshot, DiscordPresenceState, GameFileFeature, MapColorSnapshot,
    MapColorState, MapFeature, NscliCatalog, PlayerCharacterSnapshot, PlayerCharacterState,
    RoleDisplayCatalog, ServChanSnapshot, ServChanState, SpyType, UiFeature, UiSnapshot, UiState,
    WingDisplayCatalog,
};
pub use pillar_of_hope_prompt::{
    PillarOfHopePromptFeature, PillarOfHopePromptState, PromptIcon,
};
pub use raid_box_drop::{
    RaidBoxDropFeature, RaidBoxDropRow, RaidBoxDropSnapshot, RaidBoxDropState,
};
pub use raid_list::{
    RaidListClient, RaidListEntry, RaidListFeature, RaidListHeader, RaidListPage, RaidListPageKey,
    RaidListState, RaidListStateSnapshot, RaidPublishEntry, RaidPublishPage,
    apply_raid_list_packet,
};

use arcane_sdk_runtime::{
    GameContext, SdkConfig,
    feature::{Feature, LifecycleEvent, SdkEvent},
    runtime::SdkAppBuilder,
};

pub fn install_core_features(builder: &mut SdkAppBuilder, config: &SdkConfig) {
    builder.register_feature(ManifestIntrospectionFeature);

    if config.features.packet.enabled {
        builder.register_feature(PacketFeature);
    }
    if config.features.character.enabled {
        builder.register_feature(CharacterFeature::default());
    }
    if config.features.connection.enabled {
        builder.register_feature(ConnectionFeature::default());
    }
    if config.features.map.enabled {
        builder.register_feature(MapFeature::default());
    }
    if config.features.game_file.enabled {
        builder.register_feature(GameFileFeature::default());
    }
    if config.features.ui.enabled {
        builder.register_feature(UiFeature::new(config.features.ui.clone()));
    }
    if config.features.discord.enabled {
        builder.register_feature(DiscordFeature::new(config.features.discord.clone()));
    }
    if config.features.battle_pass.enabled {
        builder.register_feature(BattlePassFeature::new(config.features.battle_pass.clone()));
    }
    if config.features.community_quests.enabled {
        builder.register_feature(CommunityQuestFeature::default());
    }
    if config.features.pillar_of_hope_prompt.enabled {
        builder.register_feature(PillarOfHopePromptFeature::default());
    }
    if config.features.raid_list.enabled {
        builder.register_feature(RaidListFeature::default());
    }
    if config.features.raid_box_drop.enabled {
        builder.register_feature(RaidBoxDropFeature::default());
    }
}

struct ManifestIntrospectionFeature;

impl Feature for ManifestIntrospectionFeature {
    fn name(&self) -> &'static str {
        "ManifestIntrospectionFeature"
    }

    fn handle_event(&mut self, ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)) {
            let manifest = ctx.client().manifest();
            log::info!(
                "Manifest verified: {} symbols, {} layouts, {} singletons",
                manifest.symbols.len(),
                manifest.layouts.len(),
                manifest.singletons.len()
            );
        }
        Ok(())
    }
}

struct PacketFeature;

impl Feature for PacketFeature {
    fn name(&self) -> &'static str {
        "PacketFeature"
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if let SdkEvent::Packet(packet) = event {
            log::debug!(
                "PacketBus dispatched {} {:?}",
                packet.header,
                packet.direction
            );
        }
        Ok(())
    }
}
