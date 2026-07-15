# Arcane SDK V2 feature parity ledger

Target: `Arcane.exe` 0.9.3.3252, SHA-256
`19BA79FB2ECA94A58CE4535211CCBCAD6B7334DF1C2D094360B6B54CC49F4F23`.

Status meanings:

- `complete`: V2 behavior, ownership boundary, and delivery path are implemented.
- `native`: packet/config state and native presentation are implemented; a remaining
  interaction or stock-style detail is called out in the boundary column.
- `model`: packet/config state is ported; native presentation or action binding remains.
- `foundation`: reusable V2 infrastructure exists and is being consumed by feature slices.
- `disabled`: the old address is not in a Ghidra-defined function for this exact client and V2 will not patch it.
- `pending`: implementation has not reached that slice yet.
- `removed`: the legacy slice was inert or intentionally outside product-feature
  parity; V2 carries neither dead hook declarations nor unrelated diagnostic hardening.

| Feature | V2 status | Exact-client boundary |
|---|---|---|
| Loader and stock splash forwarding | complete | exported splash ABI; exact package names |
| Client verification | complete | size, version, SHA-256 before patching |
| Host/agent IPC | complete | owner-only local pipe, PID and nonce binding, bounded frames |
| Host configuration | complete | bounded 64 KiB TOML subset; missing file uses defaults; malformed known values fail closed |
| Reusable UI components | native | `TntWindow`, `TntButton`, `TntLabel`, `TntGauge`, generational IDs, and stock item-backed `TntIconSlot` |
| Packet bridge | complete | `PacketSend` 0x004EB078 and `PacketRecv` 0x004DB62C, exact prologues |
| Login authorization / NoS0577 | complete | callsites 0x004EBE67 and 0x004EBE77; exact reversible language-gate normalization at `0x004EB718`; signed-token nonce extraction; server validates the JWT/nonce and derives the stable machine tag with its server-only HMAC secret; legacy proof validation remains compatible |
| Community quests | native | `cqst`, bounded 32-row model and native window/gauges |
| Status timers | native | `arc_tmr`, monotonic receive timestamp and native timer window |
| Specialist build sets | complete | `arc_spset` state, transport ID and client-owned outbound set actions |
| Gold Eater | complete | `gest`, `geres`, `gefin`, bounded 10 rewards and `gespin` action |
| Map boss counter | native | `ark_boss`, `mapout`, transition cleanup and native counter panel |
| Raid box drop preview | native | `rbxdrop`, bounded 32-row model, native preview window, and stock item icon slots |
| FT/PT Holy gauge | native | `ftpt` type 2 dynamic maximum and native gauge; legacy code patches remain disabled |
| Space target block | complete | `arc_tblk`, bounded atomic snapshot and exact `0x0055F090` filter hook |
| Act 4 guard talk | complete | `arc_gtalk`, bounded atomic snapshot and `npc_req 3 <id>` target action at exact `0x00571244` |
| Role/rank icons | complete | `ark_ico`, bounded atomic snapshot and four exact stock nameplate renderer hooks |
| Character customization | native | exact `TPlayerObjManager` constructor/global/class-pointer contract; guarded character-ID telemetry; role/name catalog; wing and dragon-fairy presentation |
| Connection state | complete | authentication/world packet transitions plus exact `0x004DAD10` socket-close lifecycle hook and deterministic state/UI cleanup |
| Map color | complete | exact fog/object references, guarded finite native telemetry and bounded host snapshot; the legacy `set_fog_rgb` helper had no production caller or action binding |
| Game-file / NScli catalog | removed | the verified hook populated `NscliCatalog`, but the catalog had zero production readers; V2 asset features use bounded native/archive readers instead |
| Battle pass | native | `bpo`, `bpm`, `bpm2`, `bpp`, `bpt`; bounded model and native mission/reward view |
| Raid list | native | all `rdlst*`/`rl` variants; bounded pages and native list/publish views |
| Standard info | native | exact `FUN_0065124c` manager/class/global contract; fixed-capacity reversible UI-thread layout reconciliation; unresolved `SlInfoUpdateCallsite` remains unpatched |
| Character creation | complete | four exact UTF-16 badges plus corrected unique requirement windows at `0x00770EDA`/`0x00771898` and exact class branch `0x0077131E`; reversible nine-site all-or-rollback transaction |
| Upgrade timing | complete | 23 exact `push 5000` instructions in `FUN_0072fbcc`; reversible all-or-rollback transaction changes them to 1000 ms and restores stock on disable/host loss |
| Upgrade booster | native | exact one-shot `up_gr` data6 rewrite; UI-thread embedded reusable TNT panel/button/item slot; stock card/equipment selection guards |
| Item buff slots | complete | exact parser plus fourteen stock info-render `cmp esi, 5` instructions; reversible all-or-rollback transaction changes the complete group to six slots |
| Companion skill bar | native | exact double-indirect stock globals; bounded packet slot masks; guarded UI-thread-only two-column merge and fixed-capacity `TList` reparenting |
| Ancelloan skill bar | complete | exact double-dereference root; reusable guarded stock-widget view; UI-thread-only depth-4/128-node bounded hide reconciliation |
| Minimap layout | complete | exact `0x006F10F2` stock refresh call; guarded stock/compact image bounds for selector count |
| Title favorite | native | verified UI-manager/title-window owner chain; bounded fixed-capacity stable ordering; reusable UI-thread TNT favorite/filter buttons; unresolved scroll callsite remains unpatched |
| Role/name color | complete | exact `0x0056C288` draw-frame hook; fixed embedded role colors/prefixes; guarded BSTR ownership transfer |
| Reputation icons | complete | shared four-site nameplate transaction with role/rank renderer; stock flags select the existing reputation renderer |
| Wing override | complete | exact `0x005A55A7` pre-resolve jump-table hook; embedded Blue Iced Onyx level mapping; stock and out-of-range paths preserved |
| Dragon fairy | complete | exact setup call and render prologue installed transactionally; four required NT archive entries verified locally; writes are geometry/visual-ID scoped and pointer guarded |
| Motion emotes | native | bounded `MotionEmoteConfig.ini` catalog and UI-thread hotkeys send the exact `guri 10 0 <character> <motion>` action; unresolved stock-list click callsites remain unpatched |
| Quickslot mount | complete | exact transactional drop, early source-kind, and qset sender gates; mount inventory type 9 only |
| SP perfection limited | complete | exact six-byte card gate at `0x006BE8F4`, verified accepted stock path `+0x80`, and complete Ghidra stone resolver `FUN_006be780`; two-hook all-or-rollback transaction |
| Crafting SP card | complete | exact six-byte unsigned gate at `0x006908A9`; reversible `JAE` to `JA` patch preserves surrounding inventory/VNUM checks |
| Family reward FXP | complete | exact `0x0064A547` status normalization for reward `0x261D`; stock path preserved by trampoline |
| Transport crypto | complete | transactional four-callsite hook group, fixed connection ownership, CNG RSA/P-256/HKDF/ChaCha20-Poly1305, exact server wire format |
| Stock safety guards | removed | legacy client-specific defensive detours were diagnostic hardening, not SDK product behavior; they are intentionally outside this rewrite and no unresolved site is patched |
| Discord presence | complete | optional host-only bounded Discord desktop IPC; server process image is verified; disabled by default |
| Rarity text | removed | legacy code only registered inert `HookDescriptor` entries; the registry had no installer/consumer and no rarity hook body existed |
| Resolution options | removed | no production mutation, hook installer, or action binding existed in the legacy runtime |
| Armor/weapon glow | removed | weapon/aura entries were inert descriptors; the armor NOP range was never installed and remains unresolved; working wing/dragon presentation is ported separately |
| FPS timing | complete | exact `0x007859D0` aligned timer global with two verified stock writers; atomic reversible unlock preserves the latest stock value |

The machine-readable Ghidra verification evidence is
`sdk-v2/contracts/arcane-0.9.3.3252.ghidra.json`. Any future native patch must have
its exact instruction boundary and ABI re-established for this binary before it is
enabled.
