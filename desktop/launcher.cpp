// No Qt or compiler runtime dependencies in the top-level directory.
#include <windows.h>
#include <cwchar>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    std::wstring path(32768, L'\0');
    const DWORD count = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (!count || count >= path.size()) return 1;
    path.resize(count);
    path.resize(path.find_last_of(L'\\') + 1);
    path += L"app\\CineSync.exe";
    std::wstring cmd = L"\"" + path + L"\" " + args;

    // Pre-1.1.3 updaters monitor the old entry point. A timed-out handover
    // must also stop its child before the updater starts the previous version.
    HANDLE job = nullptr;
    if (std::wcsncmp(args, L"--upgrade-start ", 16) == 0) {
        job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits))
            return 1;
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, std::wcsncmp(args, L"--smoke", 7) == 0,
                        job ? CREATE_SUSPENDED : 0, nullptr, nullptr, &si, &child)) {
        if (!*args) MessageBoxW(nullptr, L"无法启动 app\\CineSync.exe，请完整解压或重新安装 CineSync。", L"CineSync", MB_ICONERROR);
        return 1;
    }
    if (job && (!AssignProcessToJobObject(job, child.hProcess) || ResumeThread(child.hThread) == DWORD(-1))) {
        TerminateProcess(child.hProcess, 1);
        return 1;
    }
    CloseHandle(child.hThread);
    DWORD code = 0;
    if (*args) {
        WaitForSingleObject(child.hProcess, INFINITE);
        GetExitCodeProcess(child.hProcess, &code);
    }
    CloseHandle(child.hProcess);
    if (job) CloseHandle(job);
    return int(code);
}
