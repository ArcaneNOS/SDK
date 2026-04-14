# Base Onyx Wing Source Map

## Summary
- Base family: `ONYX_WING`
- Effect ids: `7146..7155`
- Shared body geometry key: `0x4FB000C6` in `NStgeData.NOS`
- Corrected body path: `NSeff -> BODY_RENDER_KEY child -> fixup_90 texture ids in NStpeData00..07.NOS`
- Helper render keys used by late levels: `0x4F010024`, `0x4F010039`, `0x4F01012C`
- Sentinel `0xFFFFFFFF` children appear in every effect, but they are not extra archive assets to clone.

## Family Files
- `NSeffData.NOS`: owns the 10 stock Onyx effect records `7146..7155`.
- `NStgeData.NOS`: owns the shared body geometry key `0x4FB000C6` and the helper render keys `0x4F010024`, `0x4F010039`, `0x4F01012C`.
- `NStpeData00.NOS` .. `NStpeData07.NOS`: own the body texture ids referenced by `fixup_90` on the body children.
- `NSmpData00.NOS` / `NSppData00.NOS`: not part of the corrected Onyx body path and can be ignored for the real wing clone.

## Helper Render Keys
- `0x4F010024`: geometry record in `NStgeData.NOS`, pixel payload in `NStpeData04.NOS`.
- `0x4F010039`: geometry record in `NStgeData.NOS`, pixel payload in `NStpeData01.NOS`.
- `0x4F01012C`: geometry record in `NStgeData.NOS`, pixel payload in `NStpeData04.NOS`.

## Effect Map
| Levels | Effect | Children | Body children | Helper keys | Body texture files |
| --- | --- | ---: | ---: | --- | --- |
| +1/+2 | `7146` | 7 | 5 | `none` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +3/+4 | `7147` | 12 | 7 | `none` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +5/+6 | `7148` | 14 | 7 | `none` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +7/+8 | `7149` | 18 | 7 | `none` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +9/+10 | `7150` | 19 | 7 | `0x4F010024` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +11 | `7151` | 17 | 7 | `0x4F010024` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +12 | `7152` | 18 | 7 | `0x4F010024` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +13 | `7153` | 34 | 7 | `0x4F010024`, `0x4F010039`, `0x4F01012C` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +14 | `7154` | 36 | 7 | `0x4F010024`, `0x4F010039`, `0x4F01012C` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |
| +15..+20 | `7155` | 32 | 7 | `0x4F010024`, `0x4F010039`, `0x4F01012C` | `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS` |

## Per-Effect Body Texture Ranges
### Effect `7146` (+1/+2)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00631..0x4FB00633`, `0x4FB00635..0x4FB00639`, `0x4FB00640..0x4FB00642`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `none`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7146.json`

### Effect `7147` (+3/+4)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00619`, `0x4FB00620..0x4FB00621`, `0x4FB00623..0x4FB00629`, `0x4FB00630`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `none`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7147.json`

### Effect `7148` (+5/+6)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00607..0x4FB00609`, `0x4FB00611..0x4FB00618`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `none`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7148.json`

### Effect `7149` (+7/+8)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00595..0x4FB00597`, `0x4FB00599`, `0x4FB00600..0x4FB00606`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `none`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7149.json`

### Effect `7150` (+9/+10)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00583..0x4FB00589`, `0x4FB00590..0x4FB00594`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `0x4F010024`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7150.json`

### Effect `7151` (+11)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00571..0x4FB00579`, `0x4FB00580..0x4FB00582`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `0x4F010024`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7151.json`

### Effect `7152` (+12)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00559`, `0x4FB00560..0x4FB00569`, `0x4FB00570`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `0x4F010024`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7152.json`

### Effect `7153` (+13)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00547..0x4FB00549`, `0x4FB00550..0x4FB00558`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `0x4F010024`, `0x4F010039`, `0x4F01012C`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7153.json`

### Effect `7154` (+14)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00535..0x4FB00539`, `0x4FB00540..0x4FB00546`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `0x4F010024`, `0x4F010039`, `0x4F01012C`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7154.json`

### Effect `7155` (+15..+20)
- Body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00514`, `0x4FB00516..0x4FB00519`, `0x4FB00520..0x4FB00525`
- Body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Extra helper render keys: `0x4F010024`, `0x4F010039`, `0x4F01012C`
- Export JSON: `Debug/base_onyx_effect_exports/effect_7155.json`

## Full Family Body Texture Coverage
- Combined source body texture ids: `0x4FB00297..0x4FB00299`, `0x4FB00300..0x4FB00307`, `0x4FB00514`, `0x4FB00516..0x4FB00519`, `0x4FB00520..0x4FB00525`, `0x4FB00535..0x4FB00539`, `0x4FB00540..0x4FB00549`, `0x4FB00550..0x4FB00559`, `0x4FB00560..0x4FB00569`, `0x4FB00570..0x4FB00579`, `0x4FB00580..0x4FB00589`, `0x4FB00590..0x4FB00597`, `0x4FB00599`, `0x4FB00600..0x4FB00609`, `0x4FB00611..0x4FB00619`, `0x4FB00620..0x4FB00621`, `0x4FB00623..0x4FB00629`, `0x4FB00630..0x4FB00633`, `0x4FB00635..0x4FB00639`, `0x4FB00640..0x4FB00642`
- Combined source body texture files: `NStpeData00.NOS`, `NStpeData01.NOS`, `NStpeData02.NOS`, `NStpeData03.NOS`, `NStpeData04.NOS`, `NStpeData05.NOS`, `NStpeData06.NOS`, `NStpeData07.NOS`
- Late-level sparkle / helper growth starts at `7150` and becomes the full Onyx helper stack at `7153..7155`.
