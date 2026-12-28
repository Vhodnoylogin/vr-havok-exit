#pragma once
#include "exit_state.h"

namespace vr_exit {
struct Build {
    const wchar_t* module;
    U32 fileSize;
    U32 imageSize;
    U32 pdbRva;
    const char* pdbIdentity; // RSDS + GUID + age, little endian
    const char* sha256;
    U32 dataRva;
    U32 dataSize;
};

inline constexpr Build higgs{
    L"higgs_vr.dll", 877568, 0xe2000, 0xb5584,
    "52534453b4e56059094e9c4d962c5438e7383fdc0e000000",
    "82105ee512767be621eadf73db038adf108c6cb3edb736838c60b78ffbc6a527",
    0xc2000, 0x14c44
};
inline constexpr Build planck{
    L"activeragdoll.dll", 736768, 0xc0000, 0x9de60,
    "52534453ea81061fee3801438d2a5d051f7b141329000000",
    "df207db9e469b0db71a73e4caef70808d80b6056e074652f014bd1404d6854d2",
    0xaa000, 0xb8bc
};

// Decimal offsets within section 3 from the matching public PDB files.
inline constexpr U32 worldRva = higgs.dataRva + 73968 + 272;
inline constexpr U32 pairsRva = higgs.dataRva + 84912;
inline constexpr U32 verticesRva = planck.dataRva + 4232;
inline constexpr U32 activeMapRva = planck.dataRva + 37712;
inline constexpr U32 activeListRva = activeMapRva + 8;
inline constexpr U32 drivingRva = planck.dataRva + 37440;

constexpr bool withinData(const Build& b, U32 rva, U32 size) noexcept {
    return rva >= b.dataRva && size <= b.dataSize && rva - b.dataRva <= b.dataSize - size;
}
static_assert(withinData(higgs, worldRva, sizeof(Address)));
static_assert(withinData(higgs, pairsRva, sizeof(ArrayHeader)));
static_assert(withinData(planck, verticesRva, sizeof(ArrayHeader)));
static_assert(withinData(planck, activeMapRva, 64));
static_assert(withinData(planck, activeListRva, sizeof(ListHeader)) && activeListRva % 8 == 0);
static_assert(withinData(planck, drivingRva, sizeof(SharedOwner)) && drivingRva % 8 == 0);
static_assert(worldRva % 8 == 0 && pairsRva % 8 == 0 && verticesRva % 8 == 0);
} // namespace vr_exit
