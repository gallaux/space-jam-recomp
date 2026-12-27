/* SpaceJamRecomp.exe: runs setup.py with the Python beside it. Without a window for launchers and once the game is
 * made; the first time by hand, with a console that shows how far it is. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>

#define ROOM 32768

static int exists(const wchar_t *path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }

int WINAPI wWinMain(HINSTANCE a, HINSTANCE b, PWSTR arguments, int show) {
    static wchar_t here[ROOM], python[ROOM], made[ROOM], command[2 * ROOM];
    STARTUPINFOW with = {sizeof with};
    PROCESS_INFORMATION child;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
    HANDLE together = CreateJobObjectW(NULL, NULL);
    DWORD code = 1, flags;
    const int by_hand = !wcsstr(arguments, L"--prepare") && !wcsstr(arguments, L"--play");
    (void)a, (void)b, (void)show;
    GetModuleFileNameW(NULL, here, ROOM);
    *wcsrchr(here, L'\\') = 0;
    _snwprintf(python, ROOM - 1, L"%ls\\toolchain\\python\\python.exe", here);
    _snwprintf(made, ROOM - 1, L"%ls\\recompdata\\ready.txt", here);
    _snwprintf(command, 2 * ROOM - 1, L"\"%ls\" -X utf8 -B \"%ls\\setup.py\" %ls", python, here, arguments);
    if (!exists(python)) {
        MessageBoxW(NULL, L"Unpack the whole download first, then start this again.", L"Space Jam", MB_ICONERROR);
        return 2;
    }
    flags = by_hand && (!exists(made) || *arguments) ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW;
    if (!by_hand) {
        with.dwFlags = STARTF_USESTDHANDLES;
        with.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        with.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        with.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    }
    /* who stops this program stops what it started too, compilers included */
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(together, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    if (!CreateProcessW(python, command, NULL, NULL, TRUE, flags | CREATE_SUSPENDED, NULL, NULL, &with, &child)) {
        MessageBoxW(NULL, L"Windows did not let it start.", L"Space Jam", MB_ICONERROR);
        return 2;
    }
    AssignProcessToJobObject(together, child.hProcess);
    ResumeThread(child.hThread);
    WaitForSingleObject(child.hProcess, INFINITE);
    GetExitCodeProcess(child.hProcess, &code);
    return (int)code;
}
