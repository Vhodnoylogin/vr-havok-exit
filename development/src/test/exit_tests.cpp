#include "binding.h"
#include "finalizer_id.h"
#include <bit>
#include <cstdio>
#include <string>
#include <cwchar>
#include <memory>
#include <common/ITypes.h>
#include <skse64/PluginAPI.h>
#include <skse64_common/skse_version.h>

using namespace vr_exit;
namespace {
int checks{};
#define CHECK(x) do { ++checks; if (!(x)) { std::fprintf(stderr, "failed at %d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Fixture {
    Address world{0x87654320};
    ArrayHeader pairs{0xa000, 1, 4};
    ArrayHeader vertices{0xb000, 0, 32};
    ListHeader list{0, 2};
    Links sentinel{0x12340000, 0x56780000};
    Targets fields() noexcept { return {&world, &pairs, &vertices}; }
    bool unchanged() const {
        return world == 0x87654320 && pairs.data == 0xa000 && pairs.size == 1 && pairs.capacityAndFlags == 4 &&
            vertices.data == 0xb000 && !vertices.size && vertices.capacityAndFlags == 32 &&
            list.count == 2 && sentinel.next == 0x12340000 && sentinel.prev == 0x56780000;
    }
};

int child(const wchar_t* library, const wchar_t* mapping, bool unload) {
    const auto h = OpenFileMappingW(FILE_MAP_WRITE, FALSE, mapping);
    CHECK(h);
    auto data = static_cast<Fixture*>(MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, sizeof(Fixture)));
    CHECK(data && data->unchanged());
    const auto dll = LoadLibraryW(library);
    CHECK(dll);
    const auto arm = std::bit_cast<Arm>(GetProcAddress(dll, armName));
    CHECK(arm);
    auto fields = data->fields();
    data->list.head = reinterpret_cast<Address>(&data->sentinel);
    fields.ragdolls = &data->list;
    fields.sentinel = &data->sentinel;
    const Targets blank{};
    CHECK(!arm(nullptr, sizeof(Targets)));
    CHECK(!arm(&blank, sizeof(Targets)));
    CHECK(!arm(&fields, 1));
    CHECK(arm(&fields, sizeof(Targets)));
    CHECK(!arm(&fields, sizeof(Targets)));
    CHECK(data->unchanged());
    if (unload) {
        CHECK(FreeLibrary(dll));
        CHECK(data->unchanged());
    }
    // Let the OS perform a normal process exit with a distinctive return value.
    // This deliberately retains our small shared view until process teardown.
    return 23;
}

int lifecycle(const wchar_t* self, const wchar_t* dll, bool unload) {
    const auto name = L"Local\\VRHavokExit.fixture." + std::to_wstring(GetCurrentProcessId());
    HANDLE view = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Fixture), name.c_str());
    CHECK(view && GetLastError() != ERROR_ALREADY_EXISTS);
    auto data = static_cast<Fixture*>(MapViewOfFile(view, FILE_MAP_WRITE, 0, 0, sizeof(Fixture)));
    CHECK(data);
    *data = Fixture{};
    std::wstring command = L"\"" + std::wstring(self) + L"\" \"" + dll + L"\" " + name +
                           (unload ? L" unload" : L" exit");
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION proc{};
    CHECK(CreateProcessW(self, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                         nullptr, nullptr, &si, &proc));
    CHECK(WaitForSingleObject(proc.hProcess, 15000) == WAIT_OBJECT_0);
    DWORD code{};
    CHECK(GetExitCodeProcess(proc.hProcess, &code) && code == 23);
    CloseHandle(proc.hProcess);
    CloseHandle(proc.hThread);
    if (unload) {
        CHECK(data->unchanged());
    } else {
        CHECK(data->world == 0);
        CHECK(data->pairs.capacityAndFlags == (4 | dontDeallocate));
        CHECK(data->vertices.capacityAndFlags == (32 | dontDeallocate));
        CHECK(data->pairs.data == 0xa000 && data->pairs.size == 1);
        CHECK(data->vertices.data == 0xb000 && !data->vertices.size);
        CHECK(data->list.count == 0 && data->list.head != 0);
        CHECK(data->sentinel.next == data->list.head && data->sentinel.prev == data->list.head);
    }
    UnmapViewOfFile(data);
    CloseHandle(view);
    return 0;
}
int activeListTests() {
    Links head{};
    const auto original = reinterpret_cast<Address>(&head);
    head = {original, original};
    ListHeader list{original, 0};
    Targets fields{nullptr, nullptr, nullptr, &list, &head};
    CHECK(activeListRva == 0xb3358 && drivingRva == 0xb3240);
    CHECK(armed(fields) == Ragdolls);
    CHECK(emptySentinel(&list) == &head && !emptySentinel(nullptr));
    CHECK(!finish(fields, true).changed && head.next == original && head.prev == original);
    head.next = 0xb000;
    CHECK(!emptySentinel(&list));
    list.count = 1;
    CHECK(!emptySentinel(&list) && finish(fields, true).invalid == Ragdolls);
    CHECK(list.count == 1 && head.next == 0xb000 && head.prev == original);
    head.prev = 0xb000;
    CHECK(!finish(fields, false).changed && list.count == 1 && head.next == 0xb000);
    CHECK(finish(fields, true).changed == Ragdolls);
    CHECK(!list.count && list.head == original && head.next == original && head.prev == original);
    CHECK(!finish(fields, true).changed);
    list.count = 2;
    for (const Links bad : {Links{0, 0}, Links{0xb000, 0xb000}, Links{0xb003, 0xc000},
                            Links{0xb000, 0xc001}, Links{original, 0xc000}, Links{0, 0x20000}}) {
        head = bad;
        const auto result = finish(fields, true);
        CHECK(result.invalid == Ragdolls && !result.changed);
        CHECK(head.next == bad.next && head.prev == bad.prev && list.count == 2);
    }
    head = {0xb000, 0xc000};
    list.count = SIZE_MAX;
    CHECK(finish(fields, true).invalid == Ragdolls && list.count == SIZE_MAX);
    list = {0x8000, 2};
    CHECK(finish(fields, true).invalid == Ragdolls && head.next == 0xb000 && list.count == 2);
    fields.sentinel = nullptr;
    CHECK(finish(fields, true).invalid == Ragdolls && !armed(fields));
    list = {8, 0};
    CHECK(!emptySentinel(&list));
    fields.sentinel = reinterpret_cast<Links*>(list.head);
    CHECK(!finish(fields, true).changed); // count zero never reads the heap
    list = {original, 1};
    fields.sentinel = &head;
    CHECK(finish(fields, true).invalid == Ragdolls && head.prev == 0xc000);
    list.count = 2;
    const auto valid = finish(fields, true);
    CHECK(!valid.invalid && valid.changed == Ragdolls && !list.count);
    CHECK(head.next == original && head.prev == original);
    CHECK(drivingMask(nullptr) == UINT32_MAX);
    for (U32 mask = 0; mask < 4; ++mask) {
        const SharedOwner owner{mask & 1u, mask & 2u};
        CHECK(drivingMask(&owner) == mask);
    }
    // A current owner sharing the node's control block is kept alive. An
    // unrelated current owner would still reach its own destruction path.
    auto node = std::make_shared<int>(1);
    auto current = node;
    std::weak_ptr<int> observed = current;
    current.reset();
    CHECK(!observed.expired() && node.use_count() == 1);
    current = std::make_shared<int>(2);
    observed = current;
    current.reset();
    CHECK(observed.expired() && node.use_count() == 1);
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 4) return child(argv[1], argv[2], !std::wcscmp(argv[3], L"unload"));
    CHECK(argc == 3);
    CHECK(activeListTests() == 0);
    Fixture mock;
    const auto fields = mock.fields();
    CHECK(armed(fields) == 7);
    CHECK(!finish(fields, false).changed && mock.unchanged());
    CHECK(finish(fields, true).changed == 7);
    CHECK(!finish(fields, true).changed);
    CHECK(!finish({}, true).changed);
    CHECK(!armed(bindLoaded().targets));
    CHECK(worldRva == 0xd4200 && pairsRva == 0xd6bb0 && verticesRva == 0xab088);
    CHECK(!withinData(higgs, 0xffffffff, 16));
    CHECK(!withinData(planck, planck.dataRva + planck.dataSize - 8, 16));
    mock = {};
    CHECK(finish({fields.world, fields.pairs, nullptr}, true).changed == 3);
    CHECK(mock.vertices.capacityAndFlags == 32);
    mock = {};
    CHECK(finish({nullptr, nullptr, fields.vertices}, true).changed == 4);
    CHECK(mock.world && mock.pairs.capacityAndFlags == 4);
    mock = {0x31, {0, 1, 1}, {0xb000, 40, 3}};
    auto invalid = finish(fields, true);
    CHECK(invalid.invalid == 7 && !invalid.changed && mock.world == 0x31);
    mock = {0, {}, {0xb000, 40, 0x80000028}};
    auto idle = finish(fields, true);
    CHECK(!idle.invalid && !idle.changed);
    mock = {0, {0xa000, 0, 0x40000004}, {0xb002, 0, 4}};
    auto marked = finish(fields, true);
    CHECK(marked.changed == Pairs && marked.invalid == Vertices);
    CHECK(mock.pairs.capacityAndFlags == 0xc0000004);
    CHECK(!matchesFile(argv[1], higgs.fileSize, higgs.sha256));
    CHECK(!matchesFile(L"", 1, higgs.sha256));
    CHECK(matchesFile(argv[1], finalizerSize, finalizerSha256));
    CHECK(!matchesFile(argv[1], finalizerSize, planck.sha256));
    CHECK(!matchesFile(argv[1], finalizerSize + 1, finalizerSha256));
    CHECK(!matchesFile(argv[2], finalizerSize, finalizerSha256));
    const auto plugin = LoadLibraryW(argv[2]);
    CHECK(plugin);
    using Query = bool (*)(const SKSEInterface*, PluginInfo*);
    using Load = bool (*)(const SKSEInterface*);
    auto query = std::bit_cast<Query>(GetProcAddress(plugin, "SKSEPlugin_Query"));
    auto load = std::bit_cast<Load>(GetProcAddress(plugin, "SKSEPlugin_Load"));
    CHECK(query && load);
    PluginInfo info{};
    SKSEInterface skse{};
    CHECK(!query(nullptr, &info) && !query(&skse, nullptr));
    CHECK(!query(&skse, &info) && !load(&skse));
    skse.runtimeVersion = RUNTIME_VR_VERSION_1_4_15;
    skse.skseVersion = PACKED_SKSE_VERSION;
    skse.isEditor = 1;
    CHECK(!query(&skse, &info));
    skse.isEditor = 0;
    CHECK(!query(&skse, &info) && !load(&skse)); // not SkyrimVR.exe
    CHECK(FreeLibrary(plugin));
    CHECK(lifecycle(argv[0], argv[1], true) == 0);
    CHECK(lifecycle(argv[0], argv[1], false) == 0);
    std::printf("%d checks passed including unload and process detach\n", checks);
    return 0;
}
