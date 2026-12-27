# Exit compatibility for the stock Skyrim VR physics plugins

## Failure and scope

Skyrim Autotest observed a separate shutdown fault after otherwise successful VR gameplay. Six HIGGS dumps reached destruction of the local static array in GetContainedRigidBodies. Three reached release of the remaining physics world reference. Isolating those two paths in a separate diagnostic build exposed the PLANCK scratch array. The original HIGGS-only control failed on exit even without a grab. The VRIK-only control exited normally.

The reproducer, checks and compatibility package use the published binaries. The diagnostic forks are excluded. This module handles process teardown only. It does not intercept Quit, catch exceptions, unregister unrelated callbacks, invoke an allocator or modify instructions. It does change the ownership data listed below in the loaded images immediately before process teardown. In particular, a successful gameplay test does not prove a clean shutdown.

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

Section offsets in the table are decimal. Section 3 starts at 0xC2000 for HIGGS and 0xAA000 for PLANCK. The two hkArray layouts contain a pointer at 0, a 32-bit size at 8 and capacity/flags at 12. Both element types are trivial. Marking the array as non-owning retains its original pointer, size and capacity. The headers use the same bit 31 and capacity mask as CommonLibSSE-NG RE/H/hkArray.h. An empty unconstructed local static needs no change.

## Lifetime

The [SKSE bootstrap](../src/main/plugin.cpp) waits for PostPostLoad. It retains a loader reference to each supported module and then loads its own finalizer from a subdirectory. It checks the companion's digest and refuses a preloaded helper. This avoids relying on the order of the SKSE directory enumeration. Do not put the finalizer at the top level of SKSE/Plugins.

Only [DLL_PROCESS_DETACH with a non-null reserved argument](https://learn.microsoft.com/en-us/windows/win32/dlls/dllmain) executes the changes. Ordinary FreeLibrary and failed attachment stay inert. At this stage [Windows process exit](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-exitprocess) has already stopped the other threads. No engine or heap objects are dereferenced. Windows reclaims the remaining process memory. This is unsuitable for hot reload or module unload during active gameplay.

A test can create a zeroed, session-local 24-byte mapping before launch. The plugin only writes counters to this optional page. No values from it control any behavior. The six little-endian 32-bit fields are version, process ID, armed mask, changed mask, invalid mask and completion. The runner retains its view until the process has disappeared. The normal distribution creates neither the mapping nor any log files.
