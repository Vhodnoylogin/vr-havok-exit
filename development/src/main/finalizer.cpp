#include "exit_state.h"
#include <Windows.h>
#include <cwchar>

namespace {
using namespace vr_exit;
constinit Targets targets{};
constinit volatile Observation* report = nullptr;

// The test runner may supply a small shared page before starting Skyrim.
// No plugin logic consumes its contents. A normal install creates no report.
void attachProbe() noexcept {
    wchar_t path[2048];
    const auto length = GetModuleFileNameW(nullptr, path, 2048);
    if (!length || length >= 2048) return;
    const auto sep = std::wcsrchr(path, L'\\');
    if (!sep || _wcsicmp(sep + 1, L"SkyrimVR.exe") != 0) return;
    const auto handle = OpenFileMappingW(FILE_MAP_WRITE, FALSE, probeName);
    if (!handle) return;
    auto view = MapViewOfFile(handle, FILE_MAP_WRITE, 0, 0, sizeof(Observation));
    CloseHandle(handle);
    if (!view) return;
    report = static_cast<volatile Observation*>(view);
    report->version = 2;
    report->pid = GetCurrentProcessId();
    report->armed = armed(targets);
}
} // namespace

extern "C" __declspec(dllexport) bool VRHavokExit_ArmV2(
    const vr_exit::Targets* next, vr_exit::U32 size) noexcept {
    if (size != sizeof(targets) || !next || armed(targets) || !armed(*next)) return false;
    targets = *next;
    attachProbe();
    return true;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID reserved) {
    // A normal FreeLibrary (including an initialization rollback) must be inert.
    // No allocator or engine calls, file I/O, logging, waiting or loader APIs.
    if (reason == DLL_PROCESS_DETACH && reserved != nullptr) {
        if (report) {
            const auto count = targets.ragdolls ? targets.ragdolls->count : UINT32_MAX;
            report->activeCount = count < UINT32_MAX ? static_cast<U32>(count) : UINT32_MAX;
            report->drivingMask = vr_exit::drivingMask(targets.driving);
        }
        const auto result = vr_exit::finish(targets, true);
        if (report) {
            report->changed = result.changed;
            report->invalid = result.invalid;
            report->finished = 1;
        }
    }
    return TRUE;
}
