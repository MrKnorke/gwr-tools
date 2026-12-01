#pragma once

#include <Windows.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace gwr::launcher {

struct GameProcess {
    DWORD pid = 0;
    std::wstring exe_path;
    HWND window = nullptr;
    bool injected = false;
    bool accessible = true;  // false when Guild Wars runs elevated and we do not
    std::chrono::system_clock::time_point started{};
};

std::vector<GameProcess> FindGameProcesses(const std::wstring& core_dll_name);

struct InjectResult {
    bool ok = false;
    std::string message;
};

// Loads gwr_core.dll into the process with CreateRemoteThread(LoadLibraryW).
// The launcher is 32-bit like Gw.exe, so kernel32 addresses match in both processes.
InjectResult Inject(DWORD pid, const std::filesystem::path& dll);

// Same, for a process handle the caller already holds (e.g. a Gw.exe it started suspended).
// The handle needs PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ.
InjectResult InjectInto(HANDLE process, const std::filesystem::path& dll);

// Calls the exported GwrUnload in the target, which shuts the overlay down cleanly.
InjectResult Unload(DWORD pid, const std::filesystem::path& dll);

}
