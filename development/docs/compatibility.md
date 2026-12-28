# Exit compatibility for the stock Skyrim VR physics plugins

## Failure and scope

Skyrim Autotest observed a separate shutdown fault after otherwise successful VR gameplay. Six HIGGS dumps reached destruction of the local static array in GetContainedRigidBodies. Three reached release of the remaining physics world reference. Isolating those two paths in a separate diagnostic build exposed the PLANCK scratch array. The original HIGGS-only control failed on exit even without a grab. The VRIK-only control exited normally.

The reproducer, checks and compatibility package use the published binaries. The diagnostic forks are excluded. The module changes ownership data in the loaded images and two links in one heap sentinel during process teardown. It does not intercept Quit, catch exceptions, unregister unrelated callbacks, invoke an allocator during detach or modify instructions. A successful gameplay test does not prove a clean shutdown.

## Identity and ownership

The build table is in [builds.h](../src/main/builds.h). File names, exact size and SHA-256 identify the disk image. In memory the loader checks image size, the CodeView signature, GUID and age, ownership of each mapped page and writable data protection. No symbols are read in game. The two bindings are independent. The HIGGS binding needs both fields. An unknown build gets no writes.

| Module | Source commit used to identify declarations | CodeView GUID | Age |
|---|---|---|---|
| HIGGS | `4771b2fdf69b2da661b718d1da34eb097b8fffab` | `5960e5b4-4e09-4d9c-962c-5438e7383fdc` | 14 |
| PLANCK | `476ec16ce9fae0f37f4fcacb46fa238416ff00fb` | `1f0681ea-38ee-4301-8d2a-5d051f7b1413` | 41 |

The Nexus archives contain the matching PDBs. HIGGS PDB SHA-256 is `971744b043745c4c3634c5fcb3e4aad6af6baa36b35f51a59965b526d6b169f0`. PLANCK PDB SHA-256 is `4515f4f13df86de754f84f006f0e2c457a42b11a6fc1529eb503af24ed0c0ac5`. The public PDBs and original mod assets are not redistributed.

| Object | Source declaration and symbol | Layout from the PDB | Bit in test output |
|---|---|---|---|
| World | HIGGS src/main.cpp and include/physics.h, g_physicsListener.world | Section 3 + 73968 + 272. NiPointer&lt;bhkWorld&gt; has one pointer at byte 0. | 1 |
| Pairs | HIGGS src/physics.cpp, GetContainedRigidBodies static pairs | Section 3 + 84912. Local data symbol in physics.obj. | 2 |
| Vertices | PLANCK src/main.cpp, g_scratchHkArray | Section 3 + 4232. Global array of hkVector4. | 4 |
| Active list | PLANCK g_activeRagdolls | Section 3 + 37712 for the map. The embedded list starts eight bytes later. | 8 |
| Current owner | PLANCK g_currentlyDrivingRagdoll | Section 3 + 37440. The two pointer fields are read only for an explicit test. | Observation only |

Section offsets in the table are decimal. Section 3 starts at 0xC2000 for HIGGS and 0xAA000 for PLANCK. The two hkArray layouts contain a pointer at 0, a 32-bit size at 8 and capacity/flags at 12. Both element types are trivial. Marking the array as non-owning retains its original pointer, size and capacity. The headers use the same bit 31 and capacity mask as CommonLibSSE-NG RE/H/hkArray.h. An empty unconstructed local static needs no change.

## Direct quit from an active cell

With the first three paths covered, two independent direct quits reached the destructor of the active map, then the last release of an ActiveRagdoll through a shared pointer and the destructor of hkRefPtr&lt;hkaRagdollInstance&gt;. The WER stacks identify the release site. The time at which the physics reference became invalid is unknown.

The release PDB contains several records named ActiveRagdoll. No field inside that class is used. The PLANCK header from `40a395121772968ba7edc73bd14a85e257480daf` matches the recorded include/main.h digest after CRLF normalization. The main.cpp digest differs. Neither source revision is assumed to reproduce the exact release.

The release global symbol names type 0x9327, a 64-byte unordered_map. Following its base 0x1602C leads to _List at offset 8. The 16-byte list (0x19393) holds _Myhead at byte 0 and _Mysize at byte 8 through 0x1333F and 0xF52A. Node 0x1337D has size 40 with the two links at 0 and 8. The destructor at RVA 0x80800 disposes of the bucket vector first, then passes the original sentinel from RVA 0xB3358 to 0x3EAD0. That function breaks the ring at the previous node and walks from the next node. Zeroing the count alone would still destroy the elements.

At PostPostLoad the plugin accepts the sentinel only from an empty map with both links pointing back to itself on committed, writable private memory. When the process exits, a different head cancels this operation. A zero count causes no access to the sentinel, so the test makes no assertion about its links in that case. For a nonzero count the two links must be aligned, non-null, distinct from the head, and identical exactly for a single element. The finalizer restores both links to the head and writes zero to the count. It never follows the links, constructs a foreign STL object or touches a node payload. The original destructor still frees its sentinel and bucket storage.

This is a narrowly scoped workaround. The bucket index becomes stale and the list can no longer be used by a late reader. It assumes that the known sentinel is still valid and that no further gameplay operation uses this map. Heap integrity in general is not guaranteed at process termination. A separately owned current ragdoll can still be released before the map. The test rejects that case. Only the supported DLLs and observed shutdown orders are covered.

## Lifetime

The [SKSE bootstrap](../src/main/plugin.cpp) waits for PostPostLoad. It retains a loader reference to each supported module and then loads its own finalizer from a subdirectory. It checks the companion's digest and refuses a preloaded helper. This avoids relying on the order of the SKSE directory enumeration. Do not put the finalizer at the top level of SKSE/Plugins.

Only [DLL_PROCESS_DETACH with a non-null reserved argument](https://learn.microsoft.com/en-us/windows/win32/dlls/dllmain) executes the changes. Ordinary FreeLibrary and failed attachment stay inert. At this stage [Windows process exit](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-exitprocess) has already stopped the other threads. No engine or allocator calls are made. Windows reclaims the remaining process memory. This is unsuitable for hot reload or module unload during active gameplay.

A test can create a zeroed, session-local 32-byte mapping before launch. The plugin only writes observations to this optional page. No values from it control any behavior. The eight little-endian 32-bit fields are version (2), process ID, armed mask, changed mask, invalid mask, completion, original active count and the presence mask of _Ptr (1) and _Rep (2) in the current owner. The last two fields use 0xFFFFFFFF for unavailable data. The runner retains its view until the process has disappeared. An ordinary installation creates neither the mapping nor any log files.
