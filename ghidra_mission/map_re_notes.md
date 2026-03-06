# Client map / map object RE notes

Scope: current Ghidra database reached through the local MCP SSE bridge on 2026-03-06.

## High-confidence function map

- `0x00543f8c` -> `SceneManager_LoadMapAndRefresh`
- `0x00543330` -> `SceneManager_ApplyMapIdAndEnvironment`
- `0x0054468c` -> `SceneManager_RenderScene`
- `0x00489570` -> `TerrainArchive_LoadSet`
- `0x004898dc` -> `MapGridArchive_Load`
- `0x00489f68` -> `MapHeight_ResolveFromStaticGeometry`
- `0x0048b128` -> `MapObjectPlacement_LoadForMapId`
- `0x0048b398` -> `MapObjectPlacement_BindGeometryAndHeightResolver`
- `0x00542874` -> `SceneManager_CollectVisibleStaticMapObjects`
- `0x00542a84` -> `SceneManager_RebuildStaticMapObjectBuckets`
- `0x00542d84` -> `SceneManager_RebuildDynamicActorBuckets`
- `0x00561c98` -> `MapObject_SendUseObjectPacketA`

## Map load pipeline

1. `SceneManager_LoadMapAndRefresh(scene, mapId)` is the map-enter entry point.
2. It calls `SceneManager_ApplyMapIdAndEnvironment(scene, mapId)`.
3. `SceneManager_ApplyMapIdAndEnvironment` does the hard work:
   - calls `MapObjectPlacement_LoadForMapId(*PTR_DAT_00788820, mapId)`
   - calls `MapObjectPlacement_BindGeometryAndHeightResolver(*PTR_DAT_00788820, *PTR_DAT_007880f4, ...)`
   - asks the manager at `PTR_DAT_0078a5c0` to select the current map record
   - copies the selected map grid/cell payload into `scene + 0x20`
   - calls `FUN_00542128(scene + 0x68, scene->mapGridLikeData)`
   - updates fog/light/sky/camera clamp values from the selected map record
4. After the map record is applied, it rebuilds scene buckets:
   - `SceneManager_RebuildStaticMapObjectBuckets`
   - `SceneManager_RebuildDynamicActorBuckets`
   - `FUN_00543144` for another timed/overlay bucket
5. The main draw pass is `SceneManager_RenderScene`.

## Archive sets involved

`TerrainArchive_LoadSet(basePath, extendedFlag)` loads the scene archives from the grid work directory:

- `NStpData.NOS`
- `NStgData.NOS`
- `NStuData.NOS`
- `NStkData.NOS`
- `NStcData.NOS`
- `NSedData.NOS`
- `NSemData.NOS`
- `NSesData.NOS`

With the extended flag set it also loads:

- `NStpeData.NOS`
- `NStgeData.NOS`
- `NStpuData.NOS`

`MapGridArchive_Load(basePath)` loads `NSgrdData.NOS`.

`FUN_004b4d90` reads `EW_Multi_Navigator -> GRIDWorkDir` from config, so this directory is part of the client-side map content root.

## What `NStkData.NOS` is doing

`MapObjectPlacement_LoadForMapId` is the clearest per-map object loader.

For a map id change, it:

- looks up the map id in the current archive
- loads a first counted array into `sceneData + 0x10`
- loads a second counted array into `sceneData + 0x14`

The first array entries are read as:

- `+0x04`: record/group id
- `+0x08`: layer byte
- `+0x0c`: world-space position vector
- `+0x18`: bounding / culling data block
- `+0x30`: second bounds block
- `+0x48`: transform/rotation block

Later, `MapObjectPlacement_BindGeometryAndHeightResolver` resolves each entry's geometry handle into `entry + 0x58`.

The second array is not another copy of static placement data. Its construction path resolves to the class name `TLBSBkMvInfoItem`, and runtime use shows it is a timed / animated background item list:

- `+0x04`: start tick
- `+0x08`: lifetime or expiry delta
- `+0x0c`: active / visibility flag
- `+0x0d`: secondary cache flag
- `+0x10`, `+0x14`, `+0x18`, `+0x1c`: world-space vector / basis payload
- `+0x20`: cached distance-like value
- `+0x24`: last refresh tick
- `+0x2c`: current list index written during rebuild

`FUN_00543144` and `FUN_0049d878` iterate these records, discard expired ones, and feed the scene's timed overlay / effect bucket.

Practical meaning: `NStkData.NOS` is the per-map background scene archive with two distinct payloads:

- a `TLBSBkNhInfoItem`-style static placement / chunk list
- a `TLBSBkMvInfoItem` moving or timed background list

## IDC-backed symbolic names around static placement

The old IDA IDC export gives exact internal class names for the static placement path:

- `0x0048b07c`: `TLBSBkRsInfo.Create`
- `0x0048ad7c`: `TLBSBkNhInfoItem.Create`
- `0x0048add0`: `TLBSBkNhInfoList.Create`
- `0x0048adf0`: `TLBSBkNhInfoList.Destroy`
- `0x0048ae70`: `TLBSBkNhInfoList.Clear`
- `0x0048aef0`: `TLBSBkMvInfoItem.Create`
- `0x0048af5c`: `TLBSBkMvInfoList.Create`
- `0x0048af7c`: `TLBSBkMvInfoList.Destroy`
- `0x0048affc`: `TLBSBkMvInfoList.Clear`

The small helper wrappers around those classes are not named in the IDC, but their roles are clear from the code:

- `0x0048ae1c`: best-supported original name `TLBSBkNhInfoList.GetItems`
- `0x0048ae30`: best-supported original name `TLBSBkNhInfoList.Add`
- `0x0048ae50`: best-supported original name `TLBSBkNhInfoList.Delete`
- `0x0048ae98`: best-supported original name `TLBSBkNhInfoList.SetCount`
- `0x0048afa8`: best-supported original name `TLBSBkMvInfoList.GetItems`
- `0x0048afbc`: best-supported original name `TLBSBkMvInfoList.Add`
- `0x0048afdc`: best-supported original name `TLBSBkMvInfoList.Delete`
- `0x0048b024`: best-supported original name `TLBSBkMvInfoList.SetCount`
- `0x00486bb8`: best-supported original name `TLBSNodeList.GetItems`
- `0x00486bcc`: best-supported original name `TLBSNodeList.Add`
- `0x00486bec`: best-supported original name `TLBSNodeList.Delete`
- `0x00486c34`: best-supported original name `TLBSNodeList.SetCount`
- `0x0048a664`: best-supported original name `TLBSGmInBulkList.GetItems`

Those names are not printed literally in the IDC export, but they follow the exact same Delphi typed-list pattern as the recognized `TClassList.GetItems`, plus direct `TList.Add`, `TList.Delete`, and `TList.SetCount` call patterns in the wrapper bodies. This is now strong enough to treat them as likely original method names unless a future symbol source contradicts it.

So the static map placement manager is not just a loose archive loader. It is the `TLBSBkRsInfo` object, with `TLBSBkNhInfoList` for static placement records and `TLBSBkMvInfoList` for moving / timed background records.

## Static map object pipeline

`SceneManager_RebuildStaticMapObjectBuckets` clears buckets at:

- `scene + 0x70`
- `scene + 0x74`
- `scene + 0x78`
- `scene + 0x7c`

Then it:

- samples the camera position and view volume
- traverses the currently selected map's static object tree
- classifies visible nodes through `SceneManager_CollectVisibleStaticMapObjects`

`SceneManager_CollectVisibleStaticMapObjects(tree, mapChunkId, cameraPos, referencePos, frameCtx)` recursively walks child lists at `node + 0x18` and dispatches by `*(char *)(node + 4)`:

- type `0` -> `TLBSNullGmItem`
- type `1` -> `TLBSBaseGmItem` -> bucket `scene + 0x70`
- type `2` -> `TLBSFixtGmItem` -> bucket `scene + 0x74` or `scene + 0x78`
- type `3` -> `TLBSEffectGmItem` -> bucket `scene + 0x7c`

Type `2` is split by `FUN_00542794`, which uses camera/object relation tests. The important detail is what happens after the split:

- if `scene + 0x30 == 0`, every `scene + 0x78` entry is merged back into `scene + 0x74`
- if `scene + 0x30 != 0`, `scene + 0x78` remains a separate post-actor bucket

So `scene + 0x78` is not a different asset class. It is the foreground / occluder subset of type `2` static objects that must render after actors to preserve canopy, wall-edge, or overlay ordering. `scene + 0x74` is the normal pre-actor bucket for the same type.

The type byte mapping comes directly from the node-tree parser at `0x0048a760`, which instantiates one of four subclasses from the VMTs:

- `TLBSNullGmItem`
- `TLBSBaseGmItem`
- `TLBSFixtGmItem`
- `TLBSEffectGmItem`

Render order inside `SceneManager_RenderScene` is:

1. bucket `+0x70`
2. bucket `+0x74`
3. bucket `+0x7c`
4. dynamic actor bucket `+0x80`
5. UI/effect bucket `+0x84`
6. bucket `+0x78`

That order matters if you replace or create objects with transparency or canopy-like occlusion.

## Grid / collision / height resolution

`MapGridArchive_Load` loads `NSgrdData.NOS`.

`MapObjectPlacement_BindGeometryAndHeightResolver` switches the global height resolver depending on whether a grid record exists for the current map object set:

- if the grid record exists, the resolver pointer at `DAT_0077c2f0 / DAT_0077c2f4` is switched to a grid-backed path
- otherwise the fallback is `MapHeight_ResolveFromStaticGeometry`

The grid-backed path is now clear:

- stub `0x00489504` forwards to `0x00488b64` when `DAT_0077c2ec->0x1c` is populated
- stub `0x00489538` writes a temporary query struct and forwards to the same `0x00488b64`
- `0x00488b64` performs a vertical raycast against the current `NSgrdData.NOS` record
- `0x00488a54` converts a world position into a grid cell pointer
- `0x00488abc` iterates the triangles referenced by that cell and keeps the nearest ray hit

Operationally, `0x00488b64` lifts a ray origin up to about `1000.0f`, finds the relevant cell, tests the cell triangles, and writes the resolved floor height back into the query position. This is a grid-cell accelerated floor / collision resolver, not a generic archive lookup.

`MapHeight_ResolveFromStaticGeometry(pos, staticList)` is the fallback path. It raycasts against resolved static geometry handles. Missing geometry trips `"Null Geometry"`. Bad resolved indices trip `"NhInfoIdx Over!!"`.

Implication: a missing `NSgrdData.NOS` entry does not necessarily stop rendering, but height, collision, and walkability degrade back to slower geometry tests.

## Best-supported archive semantics

The names below are the strongest current interpretation from code usage and nearby RTTI, not pure filename guessing:

- `NStkData.NOS`: per-map background scene archive containing static chunk placement plus `TLBSBkMvInfoItem` moving / timed background items
- `NStcData.NOS`: current map metadata / environment record source selected by `PTR_DAT_0078a5c0`
- `NStgData.NOS`: static geometry set used to resolve the first `NStkData` array into renderable geometry handles
- `NStuData.NOS`: indexed object-definition / lookup archive used while binding current map object roots
- `NStpData.NOS`: terrain / background resource set paired with the geometry managers
- `NStgeData.NOS`: extended geometry set
- `NStpeData.NOS`: extended terrain / background resource set
- `NStpuData.NOS`: extended object / resource companion set
- `NSedData.NOS`: `TTextureAnimation` archive feeding the `TLBSEffectGmItem` color / tint animation channel through `0x00485f20`; best match to the `NSeffData` color-patch family
- `NSemData.NOS`: `TTextureAnimation` archive feeding the `TLBSEffectGmItem` texture-transform channel through `0x00486160`; best match to the `NSeffData` texture rotation / scale / translation patch family
- `NSesData.NOS`: `TTextureAnimation` archive feeding the `TLBSEffectGmItem` texture-selection channel through `0x004860e0`; best match to the `NSeffData` texture-patch family

The exact suffix-letter expansion is still not printed anywhere in the client, but the strongest current interpretation is:

- `e` = effect
- `d` = diffuse / color
- `m` = matrix / mapping, specifically texture-transform animation
- `s` = texture swap / sequence selection

That last line is still an inference, but the archive-to-channel split itself is now tightly anchored by both the client render path and the published `NSeffData` patch families.

## Dynamic actors vs map objects

Static map objects are the `NStkData`-driven buckets above.

Dynamic actors are rebuilt separately by `SceneManager_RebuildDynamicActorBuckets`, which fills `scene + 0x80` from four live object lists and performs frustum/visibility tests each frame. Those are not the same system as static map props.

## Interactive map object packet path

`MapObject_SendUseObjectPacketA` builds and sends:

- `useobj a <DAT_00918d64>`

That is a strong indicator that interactive map props are activated by a server object id stored in `DAT_00918d64`.

Nearby code also uses the `mg 1` through `mg 9` string family with the same state variables (`DAT_00918d64`, `DAT_00918d60`). So the client appears to run a server-driven interaction state machine after `useobj a ...`, likely for object-specific minigame/progress UI.

## Practical modding guidance

### Replace an existing map

This is the low-risk path.

- Reuse an existing numeric map id.
- Replace that map's placement record in `NStkData.NOS`.
- Keep geometry/material references coherent with the `NStg*` set.
- Keep or update the matching `NSgrdData.NOS` entry.
- Keep the map metadata entry reachable through the manager at `PTR_DAT_0078a5c0`.

This avoids server/client enum drift and avoids adding new ids to multiple lookup layers.

### Create a brand new map id

This is the high-risk path. You need all of the following aligned:

- a new map metadata record selected by `PTR_DAT_0078a5c0`
- a new `NStkData.NOS` placement record for the new map id
- valid geometry/material references for every static object record
- a matching `NSgrdData.NOS` entry if you want correct walkability and height
- server-side usage of the same numeric map id in movement / teleport packets

If only part of that exists, the client can render partially, but collisions, culling, or lighting can break.

### Modify map objects in memory

The most useful live hooks are:

- current static object placement store: `*PTR_DAT_00788820`
- scene buckets: `scene + 0x70`, `+0x74`, `+0x78`, `+0x7c`
- dynamic actor bucket: `scene + 0x80`
- scene grid payload: `scene + 0x20`

Changing static object placement after load is possible, but you need to rerun at least:

- `SceneManager_RebuildStaticMapObjectBuckets`
- usually also `SceneManager_RebuildDynamicActorBuckets`
- and the render path assumes geometry handles at `entry + 0x58` are valid

## Remaining unknowns

- No high-confidence unresolved items in the core map / static-object pipeline remain. The only soft spot is that the `NSed` / `NSem` / `NSes` letter expansion is still inferred from behavior rather than printed by a symbol source.
