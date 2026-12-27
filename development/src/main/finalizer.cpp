#include "exit_state.h"
#include <Windows.h>

namespace {
using namespace vr_exit;
constinit Targets targets{};
constinit volatile Observation* report = nullptr;

// The test runner may supply a small shared page before starting Skyrim.
// No plugin logic consumes its contents. A normal install creates no report.
void attachProbe() noexcept {
    const auto handle = OpenFileMappingW(FILE_MAP_WRITE, FALSE, probeName);
    if (!handle) return;
    auto view = MapViewOfFile(handle, FILE_MAP_WRITE, 0, 0, sizeof(Observation));
    CloseHandle(handle);
    if (!view) return;
    report = static_cast<volatile Observation*>(view);
    report->version = 1;
    report->pid = GetCurrentProcessId();
    report->armed = armed(targets);
}
} // namespace

extern "C" __declspec(dllexport) bool VRHavokExit_ArmV1(
    const vr_exit::Targets* next, vr_exit::U32 size) noexcept {
    if (size != sizeof(targets) || !next || armed(targets) || !armed(*next)) return false;
    targets = *next;
    attachProbe();
    return true;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID reserved) {
    // A normal FreeLibrary (including an initialization rollback) must be inert.
    // No heap access, engine calls, file I/O, logging, waiting or loader APIs.
    if (reason == DLL_PROCESS_DETACH && reserved != nullptr) {
        const auto result = vr_exit::finish(targets, true);
        if (report) {
            report->changed = result.changed;
            report->invalid = result.invalid;
            report->finished = 1;
        }
    }
    return TRUE;
}
