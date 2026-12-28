#pragma once
#include "builds.h"
#include <Windows.h>

namespace vr_exit {
inline constexpr char armName[] = "VRHavokExit_ArmV2";
using Arm = bool (*)(const Targets*, U32) noexcept;

// Each successful bind keeps the loader reference until process exit. The
// finalizer can then access the already checked data without looking up a DLL.
struct Binding {
    HMODULE higgsModule{};
    HMODULE planckModule{};
    Targets targets{};
    void discard() noexcept;
};
Binding bindLoaded() noexcept;
Links* emptySentinel(const ListHeader* list) noexcept;
bool matchesFile(const wchar_t* path, U32 size, const char* sha) noexcept;
} // namespace vr_exit
