cmake_minimum_required(VERSION 3.28)

project(ArcaneSdk VERSION 1.0.0 LANGUAGES CXX C)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Arcane SDK requires MSVC on Windows")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

option(ARCANE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(ARCANE_BUILD_FOCUSED_TESTS "Build focused SDK contract tests" OFF)
option(ARCANE_BUILD_CRASH_DIAGNOSTICS_TEST "Build the focused crash diagnostics runtime test" OFF)

add_library(arcane_common INTERFACE)
target_include_directories(arcane_common INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(arcane_common INTERFACE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

function(arcane_harden_target target)
    target_compile_options(${target} PRIVATE
        /W4
        /permissive-
        /GS
        /sdl
        /guard:cf
        /Zc:__cplusplus
        /Zc:inline
        /utf-8
        $<$<BOOL:${ARCANE_WARNINGS_AS_ERRORS}>:/WX>
        $<$<CONFIG:Release>:/GL>
    )
    target_link_options(${target} PRIVATE
        /guard:cf
        $<$<CONFIG:Release>:/LTCG>
        $<$<CONFIG:Release>:/OPT:REF>
        $<$<CONFIG:Release>:/OPT:ICF>
    )
endfunction()

if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_library(arcane_sdk_loader SHARED
        src/loader/loader.cpp
        src/loader/loader.def
    )
    target_link_libraries(arcane_sdk_loader PRIVATE arcane_common)
    target_compile_options(arcane_sdk_loader PRIVATE /GR- /EHs-c-)
    set_target_properties(arcane_sdk_loader PROPERTIES OUTPUT_NAME "EWSF" SUFFIX ".EWS")
    arcane_harden_target(arcane_sdk_loader)

    add_library(arcane_sdk_agent SHARED
        src/common/crash_diagnostics.cpp
        src/agent/agent_exports.cpp
        src/agent/agent_runtime.cpp
        src/agent/ancelloan_skill_bar.cpp
        src/agent/battle_pass_override.cpp
        src/agent/client_lifetime_pipe.cpp
        src/agent/client_packet_sender.cpp
        src/agent/client_verifier.cpp
        src/agent/companion_skill_bar.cpp
        src/agent/connection_close_hook.cpp
        src/agent/dragon_fairy_hooks.cpp
        src/agent/family_reward_hook.cpp
        src/agent/feature_gate.cpp
        src/agent/host_process.cpp
        src/agent/inventory_search.cpp
        src/agent/hooking/inline_detour.cpp
        src/agent/hooking/exact_byte_patch.cpp
        src/agent/hooking/relative_call.cpp
        src/agent/hooking/thread_freezer.cpp
        src/agent/crafting_window_persistence.cpp
        src/agent/raid_map_transition_screen.cpp
        src/agent/keybind_suppression.cpp
        src/agent/raid_loading_skip.cpp
        src/agent/login_attestation.cpp
        src/agent/login_authorization_hook.cpp
        src/agent/login_packet_rewriter.cpp
        src/agent/map_drop_browser.cpp
        src/agent/minimap_layout_hook.cpp
        src/agent/motion_emotes.cpp
        src/agent/native_memory.cpp
        src/agent/native_state_sampler.cpp
        src/agent/native_ui_renderer.cpp
        src/agent/packet_bridge_hook.cpp
        src/agent/pipe_client.cpp
        src/agent/postbox_bulk_delete.cpp
        src/agent/postbox_parcel_protocol.cpp
        src/agent/quickslot_mount_hooks.cpp
        src/agent/rank_icon_hooks.cpp
        src/agent/rank_icon_renderer.cpp
        src/agent/role_display_catalog.cpp
        src/agent/role_name_hook.cpp
        src/agent/sp_perfection_hooks.cpp
        src/agent/specialist_build_selector.cpp
        src/agent/startup_diagnostics.cpp
        src/agent/state_snapshot.cpp
        src/agent/standard_info.cpp
        src/agent/static_feature_patches.cpp
        src/agent/stock_widget_view.cpp
        src/agent/target_interaction_hooks.cpp
        src/agent/title_favorite.cpp
        src/agent/tnt_native_backend.cpp
        src/agent/tnt_native_api.cpp
        src/agent/tnt_item_slot.cpp
        src/agent/transport/socket_io.cpp
        src/agent/transport/transport_connection.cpp
        src/agent/transport/transport_crypto.cpp
        src/agent/transport/transport_handshake.cpp
        src/agent/transport/transport_hooks.cpp
        src/agent/transport/transport_runtime.cpp
        src/agent/transport/transport_select.cpp
        src/agent/ui_thread_dispatcher.cpp
        src/agent/upgrade_booster.cpp
        src/agent/upgrade_packet_rewriter.cpp
        src/agent/wing_override_catalog.cpp
        src/agent/wing_override_hook.cpp
        src/agent/agent.def
    )
    target_include_directories(arcane_sdk_agent PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/agent")
    target_link_libraries(arcane_sdk_agent PRIVATE arcane_common bcrypt dbghelp oleaut32 ws2_32)
    target_compile_options(arcane_sdk_agent PRIVATE /GR- /EHs-c- /wd4324)
    set_target_properties(arcane_sdk_agent PROPERTIES OUTPUT_NAME "arcane_sdk_dll")
    arcane_harden_target(arcane_sdk_agent)
else()
    add_executable(arcane_sdk_host
        src/common/crash_diagnostics.cpp
        src/host/main.cpp
        src/host/command_line.cpp
        src/host/feature_registry.cpp
        src/host/host_configuration.cpp
        src/host/host_runtime.cpp
        src/host/integrations/discord_presence.cpp
        src/host/native_state_store.cpp
        src/host/pipe_server.cpp
        src/host/snapshot_command_stream.cpp
        src/host/ui_command_stream.cpp
        src/host/features/feature_views.cpp
        src/host/features/battle_pass_catalog.cpp
        src/host/features/battle_pass_model.cpp
        src/host/features/packet_router.cpp
        src/host/features/raid_list_model.cpp
        src/host/features/server_packet_features.cpp
    )
    target_include_directories(arcane_sdk_host PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/host"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/host/features"
    )
    target_link_libraries(arcane_sdk_host PRIVATE arcane_common advapi32 dbghelp)
    target_compile_options(arcane_sdk_host PRIVATE /EHsc)
    set_target_properties(arcane_sdk_host PROPERTIES OUTPUT_NAME "arcane-sdk-host")
    arcane_harden_target(arcane_sdk_host)
endif()
if(ARCANE_BUILD_CRASH_DIAGNOSTICS_TEST)
    add_executable(arcane_sdk_crash_diagnostics_test
        tests/crash_diagnostics_tests.cpp
        src/common/crash_diagnostics.cpp
    )
    target_link_libraries(arcane_sdk_crash_diagnostics_test PRIVATE arcane_common dbghelp)
    target_compile_options(arcane_sdk_crash_diagnostics_test PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_crash_diagnostics_test)
endif()

if(ARCANE_BUILD_FOCUSED_TESTS)
    add_executable(arcane_sdk_contract_tests
        tests/login_packet_rewriter_tests.cpp
        src/agent/login_attestation.cpp
        src/agent/login_packet_rewriter.cpp
    )
    target_include_directories(arcane_sdk_contract_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/agent")
    target_link_libraries(arcane_sdk_contract_tests PRIVATE arcane_common bcrypt)
    target_compile_options(arcane_sdk_contract_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_contract_tests)

    add_executable(arcane_sdk_lifetime_pipe_tests
        tests/client_lifetime_pipe_tests.cpp
        src/agent/client_lifetime_pipe.cpp
    )
    target_include_directories(arcane_sdk_lifetime_pipe_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_lifetime_pipe_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_lifetime_pipe_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_lifetime_pipe_tests)

    add_executable(arcane_sdk_packet_feature_tests
        tests/server_packet_features_tests.cpp
        src/host/features/server_packet_features.cpp
        src/host/features/battle_pass_model.cpp
        src/host/features/raid_list_model.cpp
    )
    target_include_directories(arcane_sdk_packet_feature_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/host/features"
    )
    target_link_libraries(arcane_sdk_packet_feature_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_packet_feature_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_packet_feature_tests)

    add_executable(arcane_sdk_ui_wire_tests
        tests/ui_wire_and_actions_tests.cpp
        src/host/feature_registry.cpp
        src/host/host_configuration.cpp
        src/host/native_state_store.cpp
        src/host/features/feature_views.cpp
        src/host/features/battle_pass_catalog.cpp
        src/host/features/battle_pass_model.cpp
        src/host/features/packet_router.cpp
        src/host/features/raid_list_model.cpp
        src/host/features/server_packet_features.cpp
    )
    target_include_directories(arcane_sdk_ui_wire_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/host"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/host/features"
    )
    target_link_libraries(arcane_sdk_ui_wire_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_ui_wire_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_ui_wire_tests)

    add_executable(arcane_sdk_battle_pass_catalog_tests
        tests/battle_pass_catalog_tests.cpp
        src/host/features/battle_pass_catalog.cpp
    )
    target_include_directories(arcane_sdk_battle_pass_catalog_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/host/features"
    )
    target_link_libraries(arcane_sdk_battle_pass_catalog_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_battle_pass_catalog_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_battle_pass_catalog_tests)

    add_executable(arcane_sdk_snapshot_tests
        tests/state_snapshot_tests.cpp
        src/agent/state_snapshot.cpp
    )
    target_include_directories(arcane_sdk_snapshot_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_snapshot_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_snapshot_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_snapshot_tests)

    add_executable(arcane_sdk_feature_gate_tests
        tests/feature_gate_tests.cpp
        src/agent/feature_gate.cpp
    )
    target_include_directories(arcane_sdk_feature_gate_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_feature_gate_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_feature_gate_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_feature_gate_tests)

    add_executable(arcane_sdk_role_catalog_tests
        tests/role_display_catalog_tests.cpp
        src/agent/role_display_catalog.cpp
    )
    target_include_directories(arcane_sdk_role_catalog_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_role_catalog_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_role_catalog_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_role_catalog_tests)

    add_executable(arcane_sdk_exact_patch_tests
        tests/exact_byte_patch_tests.cpp
        src/common/crash_diagnostics.cpp
        src/agent/hooking/exact_byte_patch.cpp
        src/agent/hooking/thread_freezer.cpp
        src/agent/startup_diagnostics.cpp
    )
    target_include_directories(arcane_sdk_exact_patch_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_exact_patch_tests PRIVATE arcane_common dbghelp)
    target_compile_options(arcane_sdk_exact_patch_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_exact_patch_tests)

    add_executable(arcane_sdk_transport_crypto_tests
        tests/transport_crypto_tests.cpp
        src/agent/transport/transport_crypto.cpp
    )
    target_include_directories(arcane_sdk_transport_crypto_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_transport_crypto_tests PRIVATE arcane_common bcrypt)
    target_compile_options(arcane_sdk_transport_crypto_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_transport_crypto_tests)

    add_executable(arcane_sdk_transport_connection_tests
        tests/transport_connection_tests.cpp
        src/agent/transport/transport_connection.cpp
        src/agent/transport/transport_crypto.cpp
    )
    target_include_directories(arcane_sdk_transport_connection_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_transport_connection_tests PRIVATE
        arcane_common bcrypt ws2_32
    )
    target_compile_options(arcane_sdk_transport_connection_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_transport_connection_tests)

    add_executable(arcane_sdk_pipe_duplex_tests
        tests/pipe_duplex_tests.cpp
    )
    target_link_libraries(arcane_sdk_pipe_duplex_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_pipe_duplex_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_pipe_duplex_tests)

    add_executable(arcane_sdk_wing_override_tests
        tests/wing_override_catalog_tests.cpp
        src/agent/wing_override_catalog.cpp
    )
    target_include_directories(arcane_sdk_wing_override_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_wing_override_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_wing_override_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_wing_override_tests)

    add_executable(arcane_sdk_upgrade_packet_tests
        tests/upgrade_packet_rewriter_tests.cpp
        src/agent/upgrade_packet_rewriter.cpp
    )
    target_include_directories(arcane_sdk_upgrade_packet_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_compile_options(arcane_sdk_upgrade_packet_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_upgrade_packet_tests)

    add_executable(arcane_sdk_postbox_protocol_tests
        tests/postbox_parcel_protocol_tests.cpp
        src/agent/postbox_parcel_protocol.cpp
    )
    target_include_directories(arcane_sdk_postbox_protocol_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/agent"
    )
    target_link_libraries(arcane_sdk_postbox_protocol_tests PRIVATE arcane_common)
    target_compile_options(arcane_sdk_postbox_protocol_tests PRIVATE /EHsc)
    arcane_harden_target(arcane_sdk_postbox_protocol_tests)
endif()
