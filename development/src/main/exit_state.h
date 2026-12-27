#pragma once
#include <cstddef>
#include <cstdint>

namespace vr_exit {
using U32 = std::uint32_t;
using Address = std::uintptr_t;

// Layout shared by the two trivial-element hkArray specializations. Never
// follow the buffer or world pointers, and never call the engine during detach.
struct ArrayHeader {
    Address data;
    U32 size;
    U32 capacityAndFlags;
};
static_assert(sizeof(Address) == 8);
static_assert(sizeof(ArrayHeader) == 16 && offsetof(ArrayHeader, capacityAndFlags) == 12);
inline constexpr U32 dontDeallocate = 0x80000000u;
inline constexpr U32 capacityMask = 0x3fffffffu;

struct Targets {
    volatile Address* world;
    volatile ArrayHeader* pairs;
    volatile ArrayHeader* vertices;
};

// Optional, write-only test observations. No addresses or input from the test.
enum Bits : U32 { World = 1, Pairs = 2, Vertices = 4 };
struct Observation {
    U32 version;
    U32 pid;
    U32 armed;
    U32 changed;
    U32 invalid;
    U32 finished;
};
static_assert(sizeof(Observation) == 24);
inline constexpr wchar_t probeName[] = L"Local\\VRHavokExit.Test.v1";

inline U32 armed(const Targets& t) noexcept {
    return (t.world ? World : 0u) | (t.pairs ? Pairs : 0u) | (t.vertices ? Vertices : 0u);
}

struct Result {
    U32 changed{};
    U32 invalid{};
};

inline void relinquish(volatile ArrayHeader* array, U32 bit, Result& result) noexcept {
    if (!array) return;
    const U32 flags = array->capacityAndFlags;
    if (flags & dontDeallocate) return;
    const Address data = array->data;
    const U32 capacity = flags & capacityMask;
    const U32 size = array->size;
    if (!data && !capacity && !size) return;  // local static never used
    if (!data || (data & 7u) || !capacity || size > capacity) {
        result.invalid |= bit;
        return;
    }
    // Keep pointer, size, capacity and other flags. Only the allocator's
    // ownership bit changes. Windows will reclaim this process's pages.
    array->capacityAndFlags = flags | dontDeallocate;
    result.changed |= bit;
}

inline Result finish(const Targets& t, bool processTerminating) noexcept {
    Result result{};
    if (!processTerminating) return result;
    if (t.world) {
        const Address current = *t.world;
        if (current & 7u) {
            result.invalid |= World;
        } else if (current) {
            *t.world = 0;
            result.changed |= World;
        }
    }
    relinquish(t.pairs, Pairs, result);
    relinquish(t.vertices, Vertices, result);
    return result;
}
} // namespace vr_exit
