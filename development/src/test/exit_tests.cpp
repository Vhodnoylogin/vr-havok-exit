#include "binding.h"
#include "finalizer_id.h"
#include <bit>
#include <cstdio>
#include <string>
#include <cwchar>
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
    Targets fields() noexcept { return {&world, &pairs, &vertices}; }
    bool unchanged() const {
        return world == 0x87654320 && pairs.data == 0xa000 && pairs.size == 1 && pairs.capacityAndFlags == 4 &&
            vertices.data == 0xb000 && !vertices.size && vertices.capacityAndFlags == 32;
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
    const auto fields = data->fields();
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
    }
    UnmapViewOfFile(data);
    CloseHandle(view);
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 4) return child(argv[1], argv[2], !std::wcscmp(argv[3], L"unload"));
    CHECK(argc == 3);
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
