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

// The verified PLANCK build owns a list sentinel for the lifetime of its map.
// The sentinel has no payload. Never follow either link into a ragdoll node.
struct Links {
    Address next;
    Address prev;
};
struct ListHeader {
    Address head;
    Address count;
};
struct SharedOwner {
    Address pointer;
    Address control;
};
static_assert(sizeof(Links) == 16 && offsetof(Links, prev) == 8);
static_assert(sizeof(ListHeader) == 16 && offsetof(ListHeader, count) == 8);
static_assert(sizeof(SharedOwner) == 16 && offsetof(SharedOwner, control) == 8);

struct Targets {
    volatile Address* world;
    volatile ArrayHeader* pairs;
    volatile ArrayHeader* vertices;
    volatile ListHeader* ragdolls{};
    volatile Links* sentinel{};
    const volatile SharedOwner* driving{};  // optional test observation only
};

// Optional, write-only test observations. No addresses or input from the test.
enum Bits : U32 { World = 1, Pairs = 2, Vertices = 4, Ragdolls = 8 };
struct Observation {
    U32 version;
    U32 pid;
    U32 armed;
    U32 changed;
    U32 invalid;
    U32 finished;
    U32 activeCount;
    U32 drivingMask;
};
static_assert(sizeof(Observation) == 32);
inline constexpr wchar_t probeName[] = L"Local\\VRHavokExit.Test.v2";

inline U32 armed(const Targets& t) noexcept {
    return (t.world ? World : 0u) | (t.pairs ? Pairs : 0u) | (t.vertices ? Vertices : 0u) |
           (t.ragdolls && t.sentinel ? Ragdolls : 0u);
}

struct Result {
    U32 changed{};
    U32 invalid{};
};

inline U32 drivingMask(const volatile SharedOwner* owner) noexcept {
    if (!owner) return UINT32_MAX;
    return (owner->pointer ? 1u : 0u) | (owner->control ? 2u : 0u);
}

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

inline void unlinkRagdolls(const Targets& t, Result& result) noexcept {
    if (!t.ragdolls && !t.sentinel) return;
    const auto head = reinterpret_cast<Address>(t.sentinel);
    if (!t.ragdolls || !head || (head & 7u) || t.ragdolls->head != head) {
        result.invalid |= Ragdolls;
        return;
    }
    const Address count = t.ragdolls->count;
    if (!count) return; // no heap access for an empty list
    const Address next = t.sentinel->next;
    const Address prev = t.sentinel->prev;
    if (!next || !prev || ((next | prev) & 7u) || next == head || prev == head ||
        (count == 1) != (next == prev) || count > SIZE_MAX / 40) {
        result.invalid |= Ragdolls;
        return;
    }
    // Restore the original empty ring. PLANCK still frees its own sentinel
    // and bucket array. The OS reclaims the detached nodes with the process.
    t.sentinel->next = head;
    t.sentinel->prev = head;
    t.ragdolls->count = 0;
    result.changed |= Ragdolls;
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
    unlinkRagdolls(t, result);
    return result;
}
} // namespace vr_exit
