// Windows only: runs the update script with administrator rights (shows the UAC prompt).
// Kept free of JUCE headers so <windows.h> can be included cleanly.
#ifdef _WIN32

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <string>

#pragma comment (lib, "shell32.lib")

/** 0 = success, -2 = the user declined the prompt, -1 = couldn't start, otherwise the script's exit code. */
int pitchShifterRunElevatedPowerShell (const wchar_t* scriptPath)
{
    std::wstring params = L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"";
    params += scriptPath;
    params += L"\"";

    SHELLEXECUTEINFOW info {};
    info.cbSize = sizeof (info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.lpVerb = L"runas";
    info.lpFile = L"powershell.exe";
    info.lpParameters = params.c_str();
    info.nShow = SW_HIDE;

    if (! ShellExecuteExW (&info))
        return GetLastError() == ERROR_CANCELLED ? -2 : -1;

    if (info.hProcess == nullptr)
        return -1;

    DWORD exitCode = 1;
    if (WaitForSingleObject (info.hProcess, 5 * 60 * 1000) == WAIT_OBJECT_0)
        GetExitCodeProcess (info.hProcess, &exitCode);
    CloseHandle (info.hProcess);
    return (int) exitCode;
}

#endif
