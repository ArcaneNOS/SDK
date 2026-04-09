# Quest Update Workflow

This file is for the next Codex session.

It describes how quests are updated in this setup, which repos are involved, how `.NOS` and `.dat` files are handled, how to repack the live client, and what to verify afterward.

## Repos Involved

- `C:\Users\hugom\Documents\server`
- `C:\Users\hugom\Documents\client-files`
- `C:\Users\hugom\Documents\server-files`
- `C:\Users\hugom\Documents\SDK`

## Source Of Truth

The source of truth is not the live client archives in `C:\Nostale\NostaleData`.

The source of truth is:

- `client-files` for quest/game data and client texts
- `server-files` for YAML config used by the server
- `server` for quest logic in C#
- `SDK\scripts\nseff_inspector.py` for archive inspection and repacking

Important:

- A game repair can overwrite `C:\Nostale\NostaleData\*.NOS`.
- If that happens, repack from the repos again.

## Main Files To Edit

### Client Quest Data

Usually edit these in `C:\Users\hugom\Documents\client-files\dat`:

- `quest.dat`
- `qstprize.dat`
- `qstnpc.dat`

What they do:

- `quest.dat`: main quest definitions, quest type, target map, objective data, prize IDs, and quest chaining via `LINK`
- `qstprize.dat`: prize definitions referenced by `PRIZE` lines in `quest.dat`
- `qstnpc.dat`: NPC to quest/script mapping

### Client Quest Texts

Edit language text files in `C:\Users\hugom\Documents\client-files\lang`.

Examples:

- `_code_uk_quest.txt`
- `_code_fr_quest.txt`
- `_code_de_quest.txt`
- `_code_es_quest.txt`
- `_code_it_quest.txt`
- `_code_pl_quest.txt`
- `_code_ru_quest.txt`
- `_code_tr_quest.txt`
- `_code_cz_quest.txt`

Each quest line usually references text keys like `zts626e`.

If you change a quest description in `quest.dat`, also update the matching language lines if needed.

### Server Quest Config

Edit these in `C:\Users\hugom\Documents\server-files` when the quest needs server-side config support:

- `quest_field_wave_configuration.yaml`
- `general_quests_configuration.yaml`
- `periodic_quests_configuration.yaml`
- `npc_run_type_quests_configuration.yaml`
- `quest_teleport_dialog_configuration.yaml`

For field-triggered kill quests, `quest_field_wave_configuration.yaml` is important.

Example structure:

```yaml
- quest_id: 3040
  map_id: 24
  field_x: 59
  field_y: 95
  trigger_radius: 2
  spawn_radius: 5
```

### Server Quest Logic

If the quest needs custom behavior beyond raw data, edit C# in `C:\Users\hugom\Documents\server`.

Important areas:

- `srcs/_plugins/Plugin.QuestImpl/QuestPluginCore.cs`
- `srcs/_plugins/Plugin.QuestImpl/RecurrentJob/QuestFieldWaveSystem.cs`
- `srcs/_plugins/Plugin.QuestImpl/RecurrentJob/QuestFieldWaveAccessService.cs`
- `srcs/_plugins/Plugin.CoreImpl/Maps/Systems/MonsterSystem.cs`
- `srcs/_plugins/WingsEmu.Plugins.BasicImplementation/Event/Battle/ProcessHitEventHandler.cs`
- `srcs/_plugins/WingsEmu.Plugins.BasicImplementation/Event/Battle/ProcessBuffEventHandler.cs`

## How The Server Loads Quest Data

The server does not read quests from `.NOS`.

It reads unpacked resource files from `server/dist/.../resources/...`.

Relevant loaders:

- `server/srcs/_plugins/Plugin.ResourceLoader/Loaders/QuestResourceFileLoader.cs`
- `server/srcs/_plugins/Plugin.ResourceLoader/Loaders/NpcQuestResourceFileLoader.cs`

Meaning:

- changing `client-files/dat/*.dat` affects server resources after running the sync script
- repacking `.NOS` is for the game client, not for the server resource loader

## Current Repack Scripts

Validated on `2026-04-09`.

Scripts:

- `C:\Users\hugom\Documents\server\scripts\update-server-files.ps1`
- `C:\Users\hugom\Documents\server\scripts\Repack-NostaleData.ps1`

These scripts were updated to use path resolution from `$PSScriptRoot`, so they no longer depend on the old `Erwann` paths.

Notes:

- `update-server-files.ps1` copies `client-files` and `server-files` into `server/dist`
- `Repack-NostaleData.ps1` repacks live archives in `C:\Nostale\NostaleData`
- the `server-translations` copy is optional now because that folder is missing in this checkout

## Standard Workflow

### 1. Edit The Quest Data

Update the relevant files in:

- `client-files/dat`
- `client-files/lang`
- `server-files`
- `server/srcs` if custom logic is needed

### 2. Sync Repo Data Into Server Dist

Run:

```powershell
powershell -ExecutionPolicy Bypass -File C:\Users\hugom\Documents\server\scripts\update-server-files.ps1
```

This copies:

- `client-files/dat` -> `server/dist/game-server/resources/dat`
- `client-files/lang` -> `server/dist/game-server/resources/lang`
- `client-files/maps` -> `server/dist/game-server/resources/maps`
- `server-files` -> `server/dist/.../config`

### 3. Repack The Live Client

Run:

```powershell
powershell -ExecutionPolicy Bypass -File C:\Users\hugom\Documents\server\scripts\Repack-NostaleData.ps1
```

This updates:

- `C:\Nostale\NostaleData\NSgtdData.NOS`
- `C:\Nostale\NostaleData\NSlangData_*.NOS`

The script creates `.bak` backups next to the archives, for example:

- `C:\Nostale\NostaleData\NSgtdData.NOS.bak`
- `C:\Nostale\NostaleData\NSlangData_UK.NOS.bak`

### 4. Restart The Game Client

Very important:

- if the client was already open, it may still show old quest text/data from memory
- fully close and reopen the game after repacking

If the launcher still shows old content:

- make sure the game is using `C:\Nostale\NostaleData`
- make sure a repair did not overwrite the archives after repack

## How `.NOS` Repacking Works Here

The repack logic uses:

- `C:\Users\hugom\Documents\SDK\scripts\nseff_inspector.py`

Important commands:

- `replace-gtd`
  - replaces entries inside `NSgtdData.NOS`
  - used for `.dat` files like `quest.dat`, `qstprize.dat`, `qstnpc.dat`
- `replace-named`
  - replaces named entries inside `NSlangData_*.NOS`
  - used for files like `_code_uk_quest.txt`

The repack script merges sources from:

- `client-files`
- `server/dist/game-server/resources`

If the same file exists in both places, the later merged source wins.

## Useful Inspection Commands

### List Entries In NSgtdData

```powershell
python C:\Users\hugom\Documents\SDK\scripts\nseff_inspector.py list-gtd C:\Nostale\NostaleData\NSgtdData.NOS --limit 40
```

### Show One Packed Entry

```powershell
python C:\Users\hugom\Documents\SDK\scripts\nseff_inspector.py show-gtd C:\Nostale\NostaleData\NSgtdData.NOS quest.dat --preview 128
```

### Export Packed `quest.dat`

```powershell
python C:\Users\hugom\Documents\SDK\scripts\nseff_inspector.py export-gtd C:\Nostale\NostaleData\NSgtdData.NOS quest.dat -o $env:TEMP\quest_live.dat
```

### List Entries In A Language Archive

```powershell
python C:\Users\hugom\Documents\SDK\scripts\nseff_inspector.py list-named C:\Nostale\NostaleData\NSlangData_UK.NOS --limit 30
```

### Export Packed Quest Text

```powershell
python C:\Users\hugom\Documents\SDK\scripts\nseff_inspector.py export-named C:\Nostale\NostaleData\NSlangData_UK.NOS _code_uk_quest.txt -o $env:TEMP\uk_quest_live.txt
```

## Verification Checklist

After repacking, verify both source files and live packs.

### Verify In Repos

Check:

- `client-files/dat/quest.dat`
- `client-files/lang/_code_uk_quest.txt`
- any other language files you intended to update
- `server-files/quest_field_wave_configuration.yaml`

### Verify In Live Packs

Use `nseff_inspector.py export-gtd` and `export-named`, then inspect the exported files.

### Verify In Game

Check:

- quest title
- quest description
- required monster list
- target map / map marker
- whether the quest progresses on kill
- whether field-wave mobs spawn at the expected coordinates

If the data looks correct in the pack but wrong in game:

- restart the client
- confirm the launcher uses `C:\Nostale\NostaleData`
- check whether the quest was already accepted before the update

## Example: Act 2.1 Refactor

Validated as working after repack on `2026-04-09`.

Key quests changed:

- `3004`
- `3013`
- `3022`
- `3040`

Example:

- `3040` now uses kill-type quest data in `quest.dat`
- UK text key `zts626e` is now `Eliminate the monsters in Mountain Cave 2!`
- live `NSlangData_UK.NOS` was verified to contain the updated text after repack

## Important Caveats

### Repair Overwrites Client Archives

If the game is repaired, expect:

- `NSgtdData.NOS` to revert
- `NSlangData_*.NOS` to revert

Fix:

1. rerun `update-server-files.ps1`
2. rerun `Repack-NostaleData.ps1`
3. restart client

### Accepted Quest State

Even when packed data is updated, an already active quest can sometimes still look stale until:

- full relog
- client restart
- or in some cases abandoning and retaking the quest if the client cached old info

### Not Every Change Needs `qstnpc.dat` Or `qstprize.dat`

Recent Act 2.1 work only changed:

- `quest.dat`
- `_code_uk_quest.txt`
- `quest_field_wave_configuration.yaml`
- server-side quest wave logic

It did not require changes to:

- `qstnpc.dat`
- `qstprize.dat`

So do not edit those unless the quest start NPC or reward definitions actually changed.

## Recommended Next-Session Checklist For Codex

When asked to update quests again:

1. inspect the relevant quest block in `client-files/dat/quest.dat`
2. inspect matching text keys in `client-files/lang/_code_*_quest.txt`
3. inspect `server-files` for supporting config
4. inspect `server/srcs` if the quest has custom behavior
5. make the edits
6. run `update-server-files.ps1`
7. run `Repack-NostaleData.ps1`
8. verify exported live data with `nseff_inspector.py`
9. remind the user to fully restart the game if it was already open

## Files Added Or Changed By Today's Maintenance

Scripts adjusted on `2026-04-09`:

- `C:\Users\hugom\Documents\server\scripts\update-server-files.ps1`
- `C:\Users\hugom\Documents\server\scripts\Repack-NostaleData.ps1`

Purpose:

- remove old hardcoded personal paths
- make script execution stable from any working directory
- allow repack after game repair without manual path rewriting
