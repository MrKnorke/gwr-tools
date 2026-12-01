#include "Core.h"

#include <gwr/Version.h>

#include <Windows.h>

extern "C" __declspec(dllexport) const char* GwrVersion = gwr::kVersion;

// Thread entry for the launcher's "Unload" (CreateRemoteThread). Only signals and returns,
// the worker thread frees the dll once this thread has left our code.
#pragma comment(linker, "/EXPORT:GwrUnload=_GwrUnload@4")
extern "C" DWORD WINAPI GwrUnload(LPVOID)
{
    gwr::core::RequestUnload();
    return 0;
}

BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        gwr::core::Start(module);
    }
    return TRUE;
}
