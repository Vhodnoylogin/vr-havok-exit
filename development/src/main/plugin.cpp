#include "binding.h"
#include "finalizer_id.h"
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <bit>
#include <common/ITypes.h>
#include <skse64/PluginAPI.h>
#include <skse64_common/skse_version.h>

namespace {
using namespace vr_exit;
constexpr wchar_t helperName[] = L"VRHavokExitFinalizer.dll";
constexpr wchar_t relativeName[] = L"Data\\SKSE\\Plugins\\VRHavokExit\\VRHavokExitFinalizer.dll";
using Path = wchar_t[2048];

bool helperPath(Path& path) noexcept {
    const auto n = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!n || n >= std::size(path)) return false;
    auto sep = std::wcsrchr(path, L'\\');
    if (!sep || _wcsicmp(sep + 1, L"SkyrimVR.exe") != 0) return false;
    if (static_cast<size_t>(sep + 1 - path) + std::size(relativeName) > std::size(path)) return false;
    std::memcpy(sep + 1, relativeName, sizeof(relativeName));
    return true;
}

bool compatible(const SKSEInterface* skse) noexcept {
    Path path;
    return skse && !skse->isEditor && skse->runtimeVersion == RUNTIME_VR_VERSION_1_4_15 &&
           skse->skseVersion == PACKED_SKSE_VERSION && helperPath(path);
}

void afterLoad(SKSEMessagingInterface::Message* message) noexcept {
    if (!message || message->type != SKSEMessagingInterface::kMessage_PostPostLoad ||
        !message->sender || std::strcmp(message->sender, "SKSE") != 0) return;

    // SKSE's DLL discovery order is unspecified. Resolve both providers first,
    // then load a distinct, late module to receive process detach before them.
    Path file;
    if (GetModuleHandleW(helperName) || !helperPath(file) ||
        !matchesFile(file, finalizerSize, finalizerSha256)) return;
    auto binding = bindLoaded();
    if (!armed(binding.targets)) return;
    const auto late = LoadLibraryExW(file, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (late) {
        const auto arm = std::bit_cast<Arm>(GetProcAddress(late, armName));
        if (arm && arm(&binding.targets, sizeof(Targets))) return;
        FreeLibrary(late);
    }
    binding.discard();
}
} // namespace

extern "C" __declspec(dllexport) bool SKSEPlugin_Query(
    const SKSEInterface* skse, PluginInfo* info) noexcept {
    if (!info) return false;
    *info = {PluginInfo::kInfoVersion, "VRHavokExit", 1};
    return compatible(skse);
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSEInterface* skse) noexcept {
    if (!compatible(skse) || !skse->GetPluginHandle || !skse->QueryInterface) return false;
    const auto handle = skse->GetPluginHandle();
    const auto* bus = static_cast<const SKSEMessagingInterface*>(skse->QueryInterface(kInterface_Messaging));
    return handle != kPluginHandle_Invalid && bus &&
        bus->interfaceVersion >= SKSEMessagingInterface::kInterfaceVersion &&
        bus->RegisterListener && bus->RegisterListener(handle, "SKSE", afterLoad);
}
