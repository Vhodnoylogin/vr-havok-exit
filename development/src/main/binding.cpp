#include "binding.h"
#include <bcrypt.h>
#include <Psapi.h>
#include <cstring>

namespace vr_exit {
namespace {
bool equalHex(const unsigned char* bytes, size_t size, const char* text) noexcept {
    static constexpr char alphabet[] = "0123456789abcdef";
    for (size_t i = 0; i < size; ++i) {
        if (alphabet[bytes[i] >> 4] != text[i * 2] ||
            alphabet[bytes[i] & 15] != text[i * 2 + 1]) return false;
    }
    return text[size * 2] == 0;
}

struct Handle {
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

bool suitablePage(HMODULE module, const void* address, size_t bytes, bool writable) noexcept {
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(address, &info, sizeof(info)) != sizeof(info) ||
        info.AllocationBase != module || info.State != MEM_COMMIT || info.Type != MEM_IMAGE ||
        (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto offset = reinterpret_cast<Address>(address) - reinterpret_cast<Address>(info.BaseAddress);
    if (bytes > info.RegionSize || offset > info.RegionSize - bytes) return false;
    const auto access = info.Protect & 0xff;
    if (writable) return access == PAGE_READWRITE || access == PAGE_WRITECOPY;
    return access == PAGE_READONLY || access == PAGE_READWRITE || access == PAGE_WRITECOPY;
}

template<class T>
T* field(HMODULE module, U32 rva) noexcept {
    auto p = reinterpret_cast<T*>(reinterpret_cast<Address>(module) + rva);
    return suitablePage(module, p, sizeof(T), true) ? p : nullptr;
}

} // namespace

// Capture the original empty sentinel before a world is loaded. Only trust
// the exact map's own doubly linked empty ring on a writable private page.
Links* emptySentinel(const ListHeader* list) noexcept {
    if (!list || list->count || !list->head || (list->head & 7u)) return nullptr;
    auto* const head = reinterpret_cast<Links*>(list->head);
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(head, &info, sizeof(info)) != sizeof(info) || info.State != MEM_COMMIT ||
        info.Type != MEM_PRIVATE || info.Protect != PAGE_READWRITE ||
        info.RegionSize < sizeof(Links) ||
        list->head - reinterpret_cast<Address>(info.BaseAddress) > info.RegionSize - sizeof(Links) ||
        head->next != list->head || head->prev != list->head) return nullptr;
    return head;
}

namespace {
bool matchesImage(HMODULE module, const Build& b) noexcept {
    MODULEINFO info{};
    if (!GetModuleInformation(GetCurrentProcess(), module, &info, sizeof(info)) ||
        info.lpBaseOfDll != module || info.SizeOfImage != b.imageSize) return false;
    const auto codeView = reinterpret_cast<const unsigned char*>(module) + b.pdbRva;
    if (!suitablePage(module, codeView, 24, false) || !equalHex(codeView, 24, b.pdbIdentity)) return false;
    wchar_t path[2048];
    const auto n = GetModuleFileNameW(module, path, 2048);
    return n && n < 2048 && matchesFile(path, b.fileSize, b.sha256);
}

HMODULE verified(const Build& b) noexcept {
    HMODULE module{};
    if (!GetModuleHandleExW(0, b.module, &module)) return nullptr;
    if (matchesImage(module, b)) return module;
    FreeLibrary(module);
    return nullptr;
}
} // namespace

bool matchesFile(const wchar_t* path, U32 size, const char* sha) noexcept {
    const Handle file{CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
    LARGE_INTEGER length{};
    if (file.value == INVALID_HANDLE_VALUE || !GetFileSizeEx(file.value, &length) ||
        length.QuadPart != size || !size) return false;
    const Handle map{CreateFileMappingW(file.value, nullptr, PAGE_READONLY, 0, 0, nullptr)};
    if (!map.value) return false;
    auto view = static_cast<PUCHAR>(MapViewOfFile(map.value, FILE_MAP_READ, 0, 0, size));
    if (!view) return false;
    unsigned char digest[32]{};
    const auto status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, view, size, digest, 32);
    UnmapViewOfFile(view);
    return BCRYPT_SUCCESS(status) && equalHex(digest, sizeof(digest), sha);
}

void Binding::discard() noexcept {
    targets = {};
    if (higgsModule) FreeLibrary(higgsModule);
    if (planckModule) FreeLibrary(planckModule);
    higgsModule = planckModule = nullptr;
}

Binding bindLoaded() noexcept {
    Binding b;
    if (const auto h = verified(higgs)) {
        auto* world = field<Address>(h, worldRva);
        auto* pairs = field<ArrayHeader>(h, pairsRva);
        if (world && pairs) {
            b.higgsModule = h;
            b.targets.world = world;
            b.targets.pairs = pairs;
        } else FreeLibrary(h);
    }
    if (const auto p = verified(planck)) {
        if (auto* vertices = field<ArrayHeader>(p, verticesRva)) {
            b.planckModule = p;
            b.targets.vertices = vertices;
            b.targets.driving = field<SharedOwner>(p, drivingRva);
            auto* list = field<ListHeader>(p, activeListRva);
            if (auto* sentinel = emptySentinel(list)) {
                b.targets.ragdolls = list;
                b.targets.sentinel = sentinel;
            }
        } else FreeLibrary(p);
    }
    return b;
}
} // namespace vr_exit
