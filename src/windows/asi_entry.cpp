// MGRR-Online ASI plugin scaffold.
//
// This plugin intentionally touches no game memory and installs no hooks. It is a
// compile-verified, safe building block for the Windows handoff. The real-game adapter remains
// unverified until it is tested with the retail executable on a physical Windows machine.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>

#include "mgrr/online/adapter.hpp"
#include "mgrr/online/types.hpp"

namespace {

void appendDiagnosticLine(const char* line) noexcept {
    char tempPath[MAX_PATH]{};
    const DWORD length = GetTempPathA(MAX_PATH, tempPath);
    if (length == 0 || length >= MAX_PATH) {
        return;
    }
    char path[MAX_PATH]{};
    const char* fileName = "MGRROnline-asi.log";
    size_t offset = 0;
    for (; offset < length && offset + 1 < MAX_PATH; ++offset) {
        path[offset] = tempPath[offset];
    }
    for (size_t i = 0; fileName[i] != '\0' && offset + 1 < MAX_PATH; ++i) {
        path[offset++] = fileName[i];
    }
    path[offset] = '\0';

    const HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, line, static_cast<DWORD>(lstrlenA(line)), &written, nullptr);
    CloseHandle(file);
}

}  // namespace

extern "C" __declspec(dllexport) uint32_t MGRROnlinePluginAbiVersion() {
    return mgrr::online::kProtocolVersion;
}

extern "C" __declspec(dllexport) const char* MGRROnlinePluginKind() {
    return "safe-scaffold-no-hooks";
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        appendDiagnosticLine(
            "MGRR-Online ASI scaffold loaded. No game memory hooks are installed.\r\n");
    }
    return TRUE;
}
