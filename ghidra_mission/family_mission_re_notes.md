# Family Mission window RE notes (removing hardcore raids + Celestial Spire catacombs)

Goal: remove the `[Daily/Hardcore] Complete the <boss> raid 5x` rows and the
`[Monthly] Complete Celestial Spire Catacombs ...` rows from the in-game
"List of Family Missions" window.

Binary: `C:/Arcane/NostaleClientX.exe` (Borland Delphi, image base 0x400000).
Server side: these missions are already inert — not in `family_missions_configuration.yaml`,
no increment handlers; only dead constants in `srcs/WingsAPI.Game/Families/FamilyMissionVnums.cs`
(hardcore 9092-9124, catacombs 9167-9190). The window content is purely client-side.

## conststring.dat IDs (in NScliData_UK.NOS, entry `conststring.dat`)
Record format: `<asciiId> 0x0B <text> \r\n`.
- 5243 = "Complete Celestial Spire Catacombs level %d %d times."
- 5244 = "Complete Celestial Spire Catacombs level %d within %d seconds."
- 5275 = "Complete the %s hardcore raid %d times."
- 5240 = "Hardcore Raids", 5241 = "Hardcore Family Raids", 5242 = "Celestial Spire Catacombs"
- 5238 = "Celestial Spire Catacombs Level %d"

## Layer 1 — description-template table builder: FUN_004b7718
Huge function. Contains a counter loop (`[esi]` = type code 0..51, ptr `[ebp-0x10]`
walks a global string array starting at 0x91d13c, +4 each iter). Per-range switch maps
the type code to a conststring ID, formats it (call 0x4d5e8c), and assigns it into the
global string slot (call 0x405420 = Delphi LStrAsg).

Relevant cases (VA):
- 0x4c5a56: `cmp [esi],0x32; jg 0x4c5a79` — counters 49,50 -> id = [esi]+5194 = 5243/5244 (CATACOMBS). jg byte `7f` @ file 0xc4e59.
- 0x4c5a79: `cmp [esi],0x33; jnz 0x4c5a94; mov edx,0x149b` — counter 51 -> 5275 (HARDCORE). jnz byte `75` @ file 0xc4e7c.
- loop tail 0x4c5a94: `inc [esi]; add [ebp-0x10],4; cmp [esi],0x34; jnz 0x4c595b`.
A second loop right after (0x4c5aa3+) fills table 0x91d20c (ids 0x1477=5239, [esi]+0xe4e=3662...).

IMPORTANT: this only builds the global TYPE->description **lookup tables**
(0x91d13c, 0x91d20c, ...). Patching the jg/jnz here would only blank/skip the
template strings — the window rows would still render (empty text), NOT disappear.
So this is NOT the correct patch site for "remove the rows".

## Layer 2 — table consumers (getters)
- FUN_00648578 (0x648578-0x648628): READs table 0x91d20c. Likely "get description for type".
- FUN_0064913c (0x64913c-0x6491e2): also references 0x91d20c; assigned as a callback
  (`*(iVar8+0xb8) = FUN_0064913c`) inside FUN_00645330.

## Layer 3 — family window form constructor: FUN_00645330(int param_1, char param_2)
Delphi VCL form setup: builds controls via several do-while loops (counters != 3/5/7/9),
installs FUN_0064913c as an event callback at object+0xB8, calls FUN_00648578 near the end
(line ~1546 of decompile). `param_2` (char) looks like a tab/category selector.

## SOLVED — render choke point + patch
The single row-emit point is `FUN_00648770` (the family-mission list populate worker,
called via `FUN_006486d8` <- tab handler `FUN_0064913c`). It loops the family mission
list at `form+0x110` (count at `+8`); per entry it loads the vnum `MOV DX,word[entry]`
(0x6487db), looks up the definition, and under the tab filter (`form+0x21c`) calls the
**exclusive** add-row sink `FUN_00649368` (only 4 callers, all in this loop). So gating by
vnum here removes the rows on every tab, regardless of how `+0x110` was filled.

Detour patch (applied to a COPY: `C:/Arcane/NostaleClientX_nofammissions.exe`):
- Site 0x6487de (`MOV EAX,[0x78d924]`, A1 24 D9 78 00 — exactly 5 bytes) -> `E9` jmp to cave.
- Code cave @ VA 0x576c88 (file 0x176088, 94 zero bytes, no xrefs). 50-byte stub:
  `cmp dx,9092; jb keep; cmp dx,9129; jbe skip; cmp dx,9146; je skip; cmp dx,9167; jb keep;
   cmp dx,9188; jbe skip; keep: mov eax,[0x78d924]; jmp 0x6487e3; skip: jmp 0x6488cb`
  (0x6488cb = loop-continue `INC EBX; DEC [EBP-0x18]; JNZ 0x6487c8`).
- Ranges (from FamilyMissionVnums.cs): HARDCORE 9092-9129 + 9146 ; CATACOMBS 9167-9188.
  NOTE 9189/9190 = Nezarun / Crusher Nezarun NORMAL raids -> kept. 9084-9091 normal -> kept.
- DX (vnum) preserved through cmps; flags unused by 0x6487e3 (mov/call); only 52 bytes differ.
- Revert = use the untouched original exe.

## BLOCKER — client anti-tamper ("Error Language Mode.Restart Client -1 0")
Deploying the patch made the client show "Error Language Mode.Restart Client -1 0" on the
login screen (startup), then it won't run. Rolled back to the original immediately.

The check that emits it:
- Error string "Error Language Mode.Restart Client " is hardcoded in the exe @ VA 0x4eb91c
  (file 0xead1c), referenced (DATA) from 0x4eb72d (`push 0x4eb91c`).
- The gate is at 0x4eb716: `mov eax,[0x78f3f8]; movzx eax,byte[eax]; cmp ebx,eax; je 0x4eb774`.
  `eax` = a "language mode" byte (=0 in the failure); `ebx` = a value parsed via StrToIntDef
  with default -1 (0x4eb704 `or edx,-1`; call 0x40c5f8 @0x4eb707) — `ebx` = -1 means parse
  failed. Mismatch -> builds & shows the error (args -1, 0).
- My patch touched neither 0x78f3f8 nor the parsed source, yet this fired only after patching
  => the compared value is derived from a code checksum / tamper state, i.e. this is an
  anti-tamper check disguised as a "language mode" check.
- The whole region ~0x4eb000-0x4eb900 is NOT analyzable by Ghidra (no functions; disassemble/
  decompile return nothing) => protected/obfuscated code. Consistent with the Arcane launcher
  packing/verifying the client (see memory arcane-launcher-packing). There may be multiple
  checks and/or a launcher-side exe-hash handshake, so a single-branch bypass likely isn't
  enough, and even a perfect client patch may fail launcher verification.

CONCLUSION: direct exe byte-patching is not viable on this protected client without a full
anti-tamper-defeat effort (high risk, cat-and-mouse). Not worth it for a cosmetic change to
missions that are already inert server-side. The family-mission render patch itself is correct
(see SOLVED section) and would work on an unprotected build.

## Remaining work (the actual patch site)
The per-mission ROW emit (which iterates the family's mission catalog and decides which
rows to draw) is in the populate callback path (FUN_0064913c and/or what FUN_00645330's
loops drive), one layer below this constructor — NOT yet pinned down. The correct fix is
to gate out the hardcore-raid and catacomb mission entries there, then:
  1. patch a COPY of NostaleClientX.exe,
  2. launch + open the family mission window in-game to confirm the rows are gone and the
     client doesn't crash,
  3. only then distribute via the patcher.

This last layer is best finished interactively in Ghidra (navigate FUN_0064913c callers/
callees, set the form/struct types) with live client testing — the GhidraMCP REST API alone
(8080) makes the iteration slow, and the change can't be validated without running the client.

## Useful endpoints used
GhidraMCP REST on http://localhost:8080 : `/strings`, `/get_function_by_address?address=`,
`/disassemble_function?address=`, `/decompile_function?address=`, `/xrefs_to?address=`.
(The SSE MCP on 8081 was intermittently down.)

## UPDATE 2 — achievements hardcore/catacomb + level>20 (verified via live catalog dump)
Family missions AND achievements are built from one shared catalog: a sorted TList
at `[[0x78d924]]` (= [0x91d3f4] -> heap list obj, vtable 0x4cc544, FList, FCount~3436,
items sorted by vnum). Lookup = FUN_004d551c -> FUN_004d550c (binary search) +
FUN_0041ccf4 (FList[idx]). Defn struct: vnum @[0], flag @[0xC] (0=mission,1=achiev),
category e @[0xE], sub @[0x10], required level @[0x14] (verified at the requirement
render 0x648CB6: `MOVSX EAX, word[EDI+0x14]` -> "[Requirement: Family level %d or above]").

Live dump (191 family defns, vnums 9000-9199) grouping by (flag,e,sub):
  missions  e=1 sub=9  -> hardcore raids (9092-9112); sub 10/11/12 -> hardcore boss
  missions  e=2        -> catacombs (9167-9174); e=1 sub 13/14 -> catacomb no-life
  achiev.   e<=2 (9018-9074) -> LEGIT (level-unlocked, rainbow, act4/Berios) KEEP
  achiev.   e>=3 -> client-only HARDCORE/CATACOMB: e=3 (9115-9135,21), e=4 (9147-9166,20),
            e=5 (9175-9182,8) = 49 entries. No flag=0 entry has e>=3.
  achiev.   e=0 vnum 9136-9145 -> kept (legit misc, NOT hardcore/catacomb).
Max required level across all family defns = 20 -> "level>20" filter is a NO-OP.

ACHIEVEMENTS patch (added to patch_family_missions_exe.py): hook FUN_00649490 at
0x6494B4 (`cmp word[ebx+0xC],1`) -> cave @ 0x77C372: keep only if flag==1 && e(0xE)<3,
else jmp loop-continue 0x649512. Removes the 49 hardcore/catacomb achievements.

Full patched client SHA-256 (login-lang + missions + achievements) =
80448C72AC61BF9C982069C204752C165F96705F568F536FFBCDFA942595CE9C.

## UPDATE 3 — "Family Level 21-30 Unlocked" achievements (above level-20 cap)
"things for family level above 20" meant these level-unlock achievements, NOT a
required_level>20 filter. Level-unlock achievements are e=0 sub=0: legit levels 2-20
= vnums 9018-9036; the above-cap ones (levels 21-30) = vnums 9136-9145 (their title id
[0xa] is 13428-13437 vs 9618-9636 for the legit ones). Extended the achievements cave
(@0x77C372, now 38 bytes) to also skip vnum in [9136,9145]:
  cmp[ebx+0xc],1; jnz skip; cmp[ebx+0xe],3; jge skip;
  cmp word[ebx],9136; jl add; cmp word[ebx],9145; jle skip; add: jmp 0x6494bb; skip: jmp 0x649512
Full patched client SHA-256 (login-lang + missions + achievements incl level21-30) =
6E1235EA9F7B2683FCC184DB1B2AAB3BD581F8866A904FD276241FF532484432.
