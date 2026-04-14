#pragma optimize("", off)
#include "Example.h"
#include "Utils/IntegrityCheck.h"
#include "Utils/AntiTamper.h"
#include "Utils/SecurityFailure.h"

HMODULE hModule;

ClientModdingConfig config =
{
    .CharacterConfig =
    {
        .StuffConfig =
        {
            .WeaponConfig =
            {
                .AdditionalGlow = glowsMap
                {
                    { RarityType(9), upgradeToGlow
                        {
                            { 100, WeaponGlow
                                {
                                    .SecondaryGlowColor = Bgra(255, 0, 0, 255),
                                    .SecondaryGlowSize = 1.5,
                                    .SecondaryGlowStyle = WeaponGlowingStyle::FAST_CIRCULAR,
                                    .PrimaryGlowColor = Bgra(0, 0, 255, 255),
                                    .PrimaryGlowSize = 2.,
                                    .PrimaryGlowStyle = WeaponGlowingStyle::ALWAYS,
                                },
                            },
                        },
                    },
                },
            },
            .SpConfig =
            {
                .AuraConfig = levelToId
                {
                    { 20, 7907 },
                },
                .WingConfig =
                {
                    .AdditionalWings = wingsMap
                    {
                        { 101, levelToId
                            {
                                { 1, 7000 },
                                { 2, 7000 },
                                { 3, 7001 },
                                { 4, 7001 },
                                { 5, 7002 },
                                { 6, 7002 },
                                { 7, 7003 },
                                { 8, 7003 },
                                { 9, 7004 },
                                { 10, 7004 },
                                { 11, 7005 },
                                { 12, 7006 },
                                { 13, 7007 },
                                { 14, 7008 },
                                { 15, 7009 },
                                { 16, 7009 },
                                { 17, 7009 },
                                { 18, 7009 },
                                { 19, 7009 },
                                { 20, 7009 },
                            },
                        },
                        { 25, levelToId
                            {
                                { 1, 1346 },
                                { 2, 1347 },
                                { 3, 1348 },
                                { 4, 1202 },
                                { 5, 1202 },
                                { 6, 1202 },
                                { 7, 1202 },
                                { 8, 1202 },
                                { 9, 1202 },
                                { 10, 1202 },
                                { 11, 1202 },
                                { 12, 1202 },
                                { 13, 1202 },
                                { 14, 1202 },
                                { 15, 1202 },
                                { 16, 1202 },
                                { 17, 1202 },
                                { 18, 1202 },
                                { 19, 1202 },
                                { 20, 1202 },
                            },
                        },
                    },
                },
            },
            .StuffRarityConfig =
            {
                .AdditionalRarityTextStyle = rarityToTextStyle
                {
                    { RarityType(9), TextStyle(2, TextShadowOrientation::ShadowAll, Bgra(255, 127, 255, 255), Bgra(255, 0, 0, 255), TextAlignment::CenteredCentered) },
                },
                .AdditionalRarityTextVnum = rarityToTextVnum
                {
                    { RarityType(9), 59 },
                },
            },
            .ArmorConfig =
            {
                .AdditionalEffects = effectsMap
                {
                    { RarityType(9), upgradeToEffectId
                        {
                            { 10, 4500 },
                        },
                    },
                },
            },
        },
        .InteractionConfig = {},
    },
    .ConnectionConfig =
    {

    },
    .DiscordConfig =
    {
        .Active = true,
        .ApplicationId = 0,
    },
    .MapConfig =
    {

    },
    .GameFileConfig =
    {
        .NScliConfig = {

        },
    },
    .BattlePassConfig =
    {
        .MissionTextOverrides = battlePassMissionTextOverrideMap
        {
            { 100, { L"Test quest: open the Battle Pass {target} times." } },
        },
    },
    .PacketConfig =
    {
        // Encryption is handled internally by PacketCrypto (ChaCha20)
    },
    .UIConfig =
    {
        .SpyHpMpConfig =
        {
            .SpyGroup =
            {
                .Activate = true,
                .SpyType = SpyType::APPROXIMATION,
            },
        },
    },
    .EventLoopDelay = 10,
};
Example* example = nullptr;

void Start(HMODULE hModule)
{
    if (!example->IsReady())
    {
        Logger::Error("Failed initializing Example");
        return;
    }

    Logger::Success(" -> Example-ClientModding successfully initialized");
    example->Run();

    system("pause");
}

void InitLogger()
{
    Logger::Load();
    Logger::IndentModuleName("   ");
}

extern "C" __declspec(dllexport) void __declspec(naked) ShowNostaleSplash()
{
    __asm
    {
        pushad;
        pushfd;
    }
    InitLogger();
    example = new Example(config);
    example->OnShowNostaleSplash();
    __asm
    {
        popfd;
        popad;
    }
}

std::thread* th = nullptr;

DWORD WINAPI MainThread(HMODULE hModule)
{
    InitLogger();

    if (!IntegrityCheck::Initialize(hModule))
        SecurityFailure::Trigger("IntegrityCheck::Initialize failed");
    if (!AntiTamper::Initialize())
        SecurityFailure::Trigger("AntiTamper::Initialize failed");

    while (!example->IsReady())
    {
        IntegrityCheck::Verify();
        AntiTamper::VerifyGameText();
        Sleep(config.EventLoopDelay);
    }
    // This additional sleep is to avoid calling Start so quickly that
    // not everything is initialized. Not clean needs to hook something.
    Sleep(500);

    AntiTamper::StartWatchdog();

    Start(hModule);

    AntiTamper::StopWatchdog();
    Logger::Unload();
    FreeLibraryAndExitThread(hModule, 0);
    return 1;
}

extern "C" __declspec(dllexport) void __declspec(naked) FreeNostaleSplash() noexcept
{
    __asm
    {
        pushad;
        pushfd;
    }
    example->OnFreeNostaleSplash();
    th = new std::thread([]
    {
        MainThread(hModule);
    });
    th->detach();
    __asm
    {
        popfd;
        popad;

        mov eax, 0;
        ret;
    }
}


BOOL APIENTRY DllMain(HMODULE HModule, DWORD  ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        hModule = HModule;
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}
