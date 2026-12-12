#include <ksh/common.h>
#include <ksh/ast.h>
#include <ksh/ksh.h>
#include <ksh/builtins.h>
#include <ksh/help.h>

/* ========================================================================= */
/*               Category 2: Native Windows Process & System Built-ins        */
/* ========================================================================= */

bool Builtin_Tasklist(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: tasklist [/FO format] [/NH] [/FI filter]\n"
                L"Displays a list of currently running processes.\n\n"
                L"  /FO format    Specifies the output format: TABLE, LIST, CSV\n"
                L"  /NH           Specifies that the Column Header should not be displayed\n"
                L"  /FI filter    Filter running tasks (e.g. \"IMAGENAME eq notepad.exe\")\n");
        *code = 0;
        return true;
    }

    enum { FO_TABLE, FO_CSV, FO_LIST } format = FO_TABLE;
    bool no_header = false;
    const wchar_t* filter_name = NULL;

    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* arg = cmd->argv[i];
        if (_wcsicmp(arg, L"/NH") == 0) no_header = true;
        else if (_wcsicmp(arg, L"/FO") == 0 && i + 1 < cmd->argc) {
            i++;
            if (_wcsicmp(cmd->argv[i], L"CSV") == 0) format = FO_CSV;
            else if (_wcsicmp(cmd->argv[i], L"LIST") == 0) format = FO_LIST;
            else format = FO_TABLE;
        } else if (_wcsicmp(arg, L"/FI") == 0 && i + 1 < cmd->argc) {
            const wchar_t* f = cmd->argv[++i];
            const wchar_t* eq = wcsstr(f, L"eq ");
            if (eq) filter_name = eq + 3;
            else filter_name = f;
        }
    }

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) {
        *code = 1;
        return true;
    }

    if (!no_header) {
        if (format == FO_TABLE) {
            wprintf(L"Image Name                     PID Session Name        Session#    Mem Usage\n");
            wprintf(L"========================= ======== ================ =========== ============\n");
        } else if (format == FO_CSV) {
            wprintf(L"\"Image Name\",\"PID\",\"Session Name\",\"Session#\",\"Mem Usage\"\n");
        }
    }

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(hSnap, &pe)) {
        do {
            if (filter_name && _wcsicmp(pe.szExeFile, filter_name) != 0) {
                continue;
            }

            DWORD mem_kb = 0;
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (hProc) {
                PROCESS_MEMORY_COUNTERS pmc = {0};
                pmc.cb = sizeof(pmc);
                if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
                    mem_kb = (DWORD)(pmc.WorkingSetSize / 1024);
                }
                CloseHandle(hProc);
            }

            DWORD session_id = 1;
            ProcessIdToSessionId(pe.th32ProcessID, &session_id);

            if (format == FO_TABLE) {
                wprintf(L"%-25.25ls %8lu %-16ls %11lu %10lu K\n",
                        pe.szExeFile, pe.th32ProcessID, L"Console", session_id, mem_kb);
            } else if (format == FO_CSV) {
                wprintf(L"\"%ls\",\"%lu\",\"Console\",\"%lu\",\"%lu K\"\n",
                        pe.szExeFile, pe.th32ProcessID, session_id, mem_kb);
            } else {
                wprintf(L"Image Name:   %ls\nPID:          %lu\nSession Name: Console\nSession#:     %lu\nMem Usage:    %lu K\n\n",
                        pe.szExeFile, pe.th32ProcessID, session_id, mem_kb);
            }
        } while (Process32NextW(hSnap, &pe));
    }

    CloseHandle(hSnap);
    *code = 0;
    return true;
}

static void KillProcessTreeRecursive(DWORD pid) {
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(hSnap, &pe)) {
            do {
                if (pe.th32ParentProcessID == pid && pe.th32ProcessID != pid) {
                    KillProcessTreeRecursive(pe.th32ProcessID);
                }
            } while (Process32NextW(hSnap, &pe));
        }
        CloseHandle(hSnap);
    }
    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (hProc) {
        TerminateProcess(hProc, 1);
        CloseHandle(hProc);
    }
}

bool Builtin_Taskkill(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: taskkill [/PID processid | /IM imagename] [/F] [/T]\n"
                L"Terminate tasks by process id or image name.\n\n"
                L"  /PID  processid  Specifies the PID of the process to be terminated\n"
                L"  /IM   imagename  Specifies the image name of the process to be terminated\n"
                L"  /F               Forcefully terminate the process(es)\n"
                L"  /T               Terminates the specified process and any child processes\n");
        *code = 0;
        return true;
    }

    DWORD target_pid = 0;
    const wchar_t* target_im = NULL;
    bool force = false;
    bool tree = false;

    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* arg = cmd->argv[i];
        if (_wcsicmp(arg, L"/F") == 0) force = true;
        else if (_wcsicmp(arg, L"/T") == 0) tree = true;
        else if (_wcsicmp(arg, L"/PID") == 0 && i + 1 < cmd->argc) {
            target_pid = (DWORD)wcstoul(cmd->argv[++i], NULL, 10);
        } else if (_wcsicmp(arg, L"/IM") == 0 && i + 1 < cmd->argc) {
            target_im = cmd->argv[++i];
        }
    }

    if (target_pid == 0 && !target_im) {
        fwprintf(stderr, L"taskkill: must specify /PID or /IM\n");
        *code = 1;
        return true;
    }
    (void)force;

    int ret = 0;
    if (target_pid != 0) {
        if (tree) {
            KillProcessTreeRecursive(target_pid);
            wprintf(L"SUCCESS: The process with PID %lu and child processes have been terminated.\n", target_pid);
        } else {
            HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, target_pid);
            if (hProc && TerminateProcess(hProc, 1)) {
                wprintf(L"SUCCESS: The process with PID %lu has been terminated.\n", target_pid);
                CloseHandle(hProc);
            } else {
                if (hProc) CloseHandle(hProc);
                fwprintf(stderr, L"ERROR: The process with PID %lu could not be terminated.\n", target_pid);
                ret = 1;
            }
        }
    } else if (target_im) {
        HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnap != INVALID_HANDLE_VALUE) {
            PROCESSENTRY32W pe;
            pe.dwSize = sizeof(pe);
            int killed = 0;
            if (Process32FirstW(hSnap, &pe)) {
                do {
                    if (_wcsicmp(pe.szExeFile, target_im) == 0) {
                        if (tree) {
                            KillProcessTreeRecursive(pe.th32ProcessID);
                        } else {
                            HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                            if (hProc) {
                                TerminateProcess(hProc, 1);
                                CloseHandle(hProc);
                            }
                        }
                        wprintf(L"SUCCESS: The process \"%ls\" with PID %lu has been terminated.\n", pe.szExeFile, pe.th32ProcessID);
                        killed++;
                    }
                } while (Process32NextW(hSnap, &pe));
            }
            CloseHandle(hSnap);
            if (killed == 0) {
                fwprintf(stderr, L"ERROR: The process \"%ls\" not found.\n", target_im);
                ret = 1;
            }
        }
    }

    *code = ret;
    return true;
}

bool Builtin_Mode(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: mode [CON[:]] [COLS=c] [LINES=n]\n"
                L"Configures system devices or queries console display modes.\n");
        *code = 0;
        return true;
    }

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(hOut, &csbi)) {
        wprintf(L"Status for device CON:\n-------------------\n    Lines:          25\n    Columns:        80\n    Code page:      %u\n", GetConsoleOutputCP());
        *code = 0;
        return true;
    }

    int new_cols = 0;
    int new_lines = 0;
    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* arg = cmd->argv[i];
        if (_wcsnicmp(arg, L"cols=", 5) == 0) new_cols = (int)wcstol(arg + 5, NULL, 10);
        else if (_wcsnicmp(arg, L"lines=", 6) == 0) new_lines = (int)wcstol(arg + 6, NULL, 10);
    }

    if (new_cols > 0 || new_lines > 0) {
        SHORT cols = new_cols > 0 ? (SHORT)new_cols : csbi.dwSize.X;
        SHORT lines = new_lines > 0 ? (SHORT)new_lines : csbi.dwSize.Y;
        COORD size = { cols, lines };
        SMALL_RECT r = { 0, 0, cols - 1, lines - 1 };
        SMALL_RECT shrink = {
            0, 0,
            (cols < csbi.dwSize.X ? cols : csbi.dwSize.X) - 1,
            (lines < csbi.dwSize.Y ? lines : csbi.dwSize.Y) - 1
        };
        SetConsoleWindowInfo(hOut, TRUE, &shrink);
        SetConsoleScreenBufferSize(hOut, size);
        SetConsoleWindowInfo(hOut, TRUE, &r);
    } else {
        wprintf(L"Status for device CON:\n"
                L"-------------------\n"
                L"    Lines:          %d\n"
                L"    Columns:        %d\n"
                L"    Code page:      %u\n",
                csbi.srWindow.Bottom - csbi.srWindow.Top + 1,
                csbi.srWindow.Right - csbi.srWindow.Left + 1,
                GetConsoleOutputCP());
    }

    *code = 0;
    return true;
}

bool Builtin_More(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: more [/C] [/P] [/S] [/T[n]] [+n] [FILE...]\n"
                L"Displays output one screen at a time.\n\n"
                L"  /C            Clear screen before displaying page\n"
                L"  /P            Expand FormFeed characters\n"
                L"  /S            Squeeze multiple blank lines into a single blank line\n"
                L"  /T[n]         Expand tabs to n spaces (default 8)\n"
                L"  +n            Start displaying the first file at line n\n");
        *code = 0;
        return true;
    }

    bool clear_scr = false;
    bool squeeze = false;
    int tabstop = 8;
    int start_line = 1;
    int file_start = 1;

    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* arg = cmd->argv[i];
        if (_wcsicmp(arg, L"/C") == 0) clear_scr = true;
        else if (_wcsicmp(arg, L"/S") == 0) squeeze = true;
        else if (_wcsnicmp(arg, L"/T", 2) == 0) {
            if (arg[2] != L'\0') tabstop = (int)wcstol(arg + 2, NULL, 10);
            else if (i + 1 < cmd->argc) tabstop = (int)wcstol(cmd->argv[++i], NULL, 10);
        } else if (arg[0] == L'+' && iswdigit(arg[1])) {
            start_line = (int)wcstol(arg + 1, NULL, 10);
        } else if (arg[0] != L'/') {
            file_start = i;
            break;
        }
        file_start = i + 1;
    }

    int files_count = cmd->argc - file_start;
    const wchar_t* dummy_stdin = L"-";
    const wchar_t* const* files = (files_count > 0) ? (const wchar_t* const*)(cmd->argv + file_start) : &dummy_stdin;
    if (files_count <= 0) files_count = 1;
    (void)tabstop;

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    bool is_console = GetConsoleScreenBufferInfo(hOut, &csbi);
    int page_height = is_console ? (csbi.srWindow.Bottom - csbi.srWindow.Top) : 24;
    if (page_height < 5) page_height = 24;

    wchar_t line[4096];
    for (int fi = 0; fi < files_count; fi++) {
        FILE* fp = wcscmp(files[fi], L"-") == 0 ? stdin : _wfsopen(files[fi], L"r", _SH_DENYNO);
        if (!fp) continue;

        if (clear_scr && is_console) {
            COORD coord = { 0, 0 };
            DWORD written = 0;
            DWORD bufSize = (DWORD)csbi.dwSize.X * (DWORD)csbi.dwSize.Y;
            FillConsoleOutputCharacterW(hOut, L' ', bufSize, coord, &written);
            FillConsoleOutputAttribute(hOut, csbi.wAttributes, bufSize, coord, &written);
            SetConsoleCursorPosition(hOut, coord);
        }

        int cur_line = 0;
        int lines_displayed = 0;
        bool last_was_blank = false;

        while (fgetws(line, sizeof(line) / sizeof(line[0]), fp)) {
            cur_line++;
            if (cur_line < start_line) continue;

            size_t len = wcslen(line);
            while (len > 0 && (line[len - 1] == L'\r' || line[len - 1] == L'\n')) line[--len] = L'\0';

            bool is_blank = (len == 0);
            if (squeeze && is_blank && last_was_blank) continue;
            last_was_blank = is_blank;

            wprintf(L"%ls\n", line);
            lines_displayed++;

            if (is_console && lines_displayed >= page_height) {
                wprintf(L"-- More --");
                int ch = _getch();
                wprintf(L"\r          \r");
                if (ch == 'q' || ch == 'Q') break;
                else if (ch == '\r' || ch == '\n') lines_displayed = page_height - 1;
                else lines_displayed = 0;
            }
        }
        if (fp != stdin) fclose(fp);
    }

    *code = 0;
    return true;
}

bool Builtin_Shutdown(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: shutdown [/s | /r | /l | /a] [/f] [/t xxx] [/c \"comment\"]\n"
                L"Shutdown, restart, or log off the current Windows machine.\n\n"
                L"  /s            Shutdown the computer\n"
                L"  /r            Restart the computer\n"
                L"  /l            Log off\n"
                L"  /a            Abort a system shutdown\n"
                L"  /t xxx        Set the time-out period before shutdown to xxx seconds\n"
                L"  /c \"comment\"  Comment on the reason for the restart or shutdown\n"
                L"  /f            Force running applications to close without warning\n");
        *code = 0;
        return true;
    }

    bool do_shutdown = false;
    bool do_restart = false;
    bool do_logoff = false;
    bool do_abort = false;
    bool force = false;
    DWORD timeout = 30;
    const wchar_t* comment = NULL;

    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* arg = cmd->argv[i];
        if (_wcsicmp(arg, L"/s") == 0) do_shutdown = true;
        else if (_wcsicmp(arg, L"/r") == 0) do_restart = true;
        else if (_wcsicmp(arg, L"/l") == 0) do_logoff = true;
        else if (_wcsicmp(arg, L"/a") == 0) do_abort = true;
        else if (_wcsicmp(arg, L"/f") == 0) force = true;
        else if (_wcsicmp(arg, L"/t") == 0 && i + 1 < cmd->argc) timeout = (DWORD)wcstoul(cmd->argv[++i], NULL, 10);
        else if (_wcsicmp(arg, L"/c") == 0 && i + 1 < cmd->argc) comment = cmd->argv[++i];
    }

    if (!do_shutdown && !do_restart && !do_logoff && !do_abort) {
        wprintf(L"shutdown: must specify /s, /r, /l, or /a\n");
        *code = 1;
        return true;
    }

    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        LookupPrivilegeValueW(NULL, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid);
        AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), NULL, NULL);
        CloseHandle(hToken);
    }

    if (do_abort) {
        if (AbortSystemShutdownW(NULL)) {
            wprintf(L"The shutdown was aborted.\n");
            *code = 0;
        } else {
            fwprintf(stderr, L"Unable to abort shutdown.\n");
            *code = 1;
        }
        return true;
    }

    if (do_logoff) {
        if (ExitWindowsEx(EWX_LOGOFF | (force ? EWX_FORCE : 0), 0)) {
            *code = 0;
        } else {
            fwprintf(stderr, L"Failed to log off.\n");
            *code = 1;
        }
        return true;
    }

    if (InitiateSystemShutdownExW(NULL, (wchar_t*)comment, timeout, force, do_restart, SHTDN_REASON_FLAG_PLANNED)) {
        *code = 0;
    } else {
        fwprintf(stderr, L"Failed to initiate %ls.\n", do_restart ? L"restart" : L"shutdown");
        *code = 1;
    }

    return true;
}

bool Builtin_Systeminfo(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: systeminfo [/FO format] [/NH]\n"
                L"Displays detailed configuration information about a computer and its operating system.\n\n"
                L"  /FO format    Specifies the format in which the output is displayed (TABLE, LIST, CSV)\n"
                L"  /NH           Specifies that the \"Column Header\" should not be displayed\n");
        *code = 0;
        return true;
    }

    wchar_t hostname[MAX_COMPUTERNAME_LENGTH + 1] = L"";
    DWORD hlen = MAX_COMPUTERNAME_LENGTH + 1;
    GetComputerNameW(hostname, &hlen);

    typedef LONG (WINAPI *RtlGetVersionPtr)(OSVERSIONINFOEXW*);
    OSVERSIONINFOEXW vi = { 0 };
    vi.dwOSVersionInfoSize = sizeof(vi);
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (hNt) {
        RtlGetVersionPtr pRtl = (RtlGetVersionPtr)GetProcAddress(hNt, "RtlGetVersion");
        if (pRtl) pRtl(&vi);
    }

    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    const wchar_t* arch = L"x64-based PC";
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64) arch = L"ARM64-based PC";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL) arch = L"x86-based PC";

    MEMORYSTATUSEX ms = { 0 };
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);

    wchar_t win_dir[MAX_PATH] = L"";
    GetWindowsDirectoryW(win_dir, MAX_PATH);

    wchar_t sys_dir[MAX_PATH] = L"";
    GetSystemDirectoryW(sys_dir, MAX_PATH);

    TIME_ZONE_INFORMATION tzi;
    GetTimeZoneInformation(&tzi);

    ULONGLONG uptime_ms = GetTickCount64();
    ULONGLONG uptime_sec = uptime_ms / 1000;
    ULONGLONG days = uptime_sec / 86400;
    ULONGLONG hours = (uptime_sec % 86400) / 3600;
    ULONGLONG minutes = (uptime_sec % 3600) / 60;
    ULONGLONG seconds = uptime_sec % 60;

    wprintf(L"Host Name:                 %ls\n", hostname);
    wprintf(L"OS Name:                   Microsoft Windows NT\n");
    wprintf(L"OS Version:                %lu.%lu.%lu N/A Build %lu\n", vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber, vi.dwBuildNumber);
    wprintf(L"OS Manufacturer:           Microsoft Corporation\n");
    wprintf(L"System Type:               %ls\n", arch);
    wprintf(L"System Boot Time:          Up %llu days, %llu hours, %llu minutes, %llu seconds\n", days, hours, minutes, seconds);
    wprintf(L"Windows Directory:         %ls\n", win_dir);
    wprintf(L"System Directory:          %ls\n", sys_dir);
    wprintf(L"Time Zone:                 %ls\n", tzi.StandardName);
    wprintf(L"Total Physical Memory:     %llu MB\n", ms.ullTotalPhys / (1024 * 1024));
    wprintf(L"Available Physical Memory: %llu MB\n", ms.ullAvailPhys / (1024 * 1024));
    wprintf(L"Virtual Memory: Max Size:  %llu MB\n", ms.ullTotalVirtual / (1024 * 1024));
    wprintf(L"Virtual Memory: Available: %llu MB\n", ms.ullAvailVirtual / (1024 * 1024));

    *code = 0;
    return true;
}

bool Builtin_Subst(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: subst [drive1: [drive2:]path]\n"
                L"       subst drive1: /D\n\n"
                L"Associates a path with a drive letter, or displays current substitutions.\n");
        *code = 0;
        return true;
    }

    if (cmd->argc == 1) {
        wchar_t target[MAX_PATH];
        wchar_t drive[3] = L"A:";
        for (wchar_t c = L'A'; c <= L'Z'; c++) {
            drive[0] = c;
            if (QueryDosDeviceW(drive, target, MAX_PATH)) {
                if (wcsncmp(target, L"\\??\\", 4) == 0) {
                    wprintf(L"%ls\\: => %ls\n", drive, target + 4);
                }
            }
        }
        *code = 0;
        return true;
    }

    const wchar_t* drv = cmd->argv[1];
    if (cmd->argc > 2 && _wcsicmp(cmd->argv[2], L"/D") == 0) {
        if (DefineDosDeviceW(DDD_REMOVE_DEFINITION, drv, NULL)) {
            *code = 0;
        } else {
            fwprintf(stderr, L"subst: failed to remove drive %ls\n", drv);
            *code = 1;
        }
        return true;
    }

    if (cmd->argc > 2) {
        const wchar_t* path = cmd->argv[2];
        wchar_t full_path[KSH_PATH_MAX];
        DWORD flen = GetFullPathNameW(path, _countof(full_path), full_path, NULL);
        if (flen > 0 && flen < _countof(full_path) && DefineDosDeviceW(0, drv, full_path)) {
            *code = 0;
        } else {
            fwprintf(stderr, L"subst: failed to substitute %ls for %ls\n", drv, path);
            *code = 1;
        }
        return true;
    }

    *code = 1;
    return true;
}



/* ========================================================================= */
/*                   Category D: System, Uptime, Memory & Console            */
/* ========================================================================= */

bool Builtin_Uptime(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: uptime [options]\n"
                L"Tell how long the system has been running.\n\n"
                L"  -p, --pretty   show uptime in pretty format\n"
                L"  -s, --since    system up since\n");
        *code = 0;
        return true;
    }

    bool pretty = false, since = false;
    for (int i = 1; i < cmd->argc; i++) {
        if (wcscmp(cmd->argv[i], L"-p") == 0 || wcscmp(cmd->argv[i], L"--pretty") == 0) pretty = true;
        else if (wcscmp(cmd->argv[i], L"-s") == 0 || wcscmp(cmd->argv[i], L"--since") == 0) since = true;
    }

    ULONGLONG ticks = GetTickCount64();
    ULONGLONG total_sec = ticks / 1000;
    ULONGLONG days = total_sec / 86400;
    ULONGLONG hours = (total_sec % 86400) / 3600;
    ULONGLONG mins = (total_sec % 3600) / 60;

    SYSTEMTIME st;
    GetLocalTime(&st);

    if (since) {
        FILETIME ft;
        SystemTimeToFileTime(&st, &ft);
        ULARGE_INTEGER uli;
        uli.LowPart = ft.dwLowDateTime;
        uli.HighPart = ft.dwHighDateTime;
        uli.QuadPart -= ticks * 10000ULL; /* 100ns units */
        ft.dwLowDateTime = uli.LowPart;
        ft.dwHighDateTime = uli.HighPart;
        SYSTEMTIME boot_st;
        FileTimeToSystemTime(&ft, &boot_st);
        wprintf(L"%04d-%02d-%02d %02d:%02d:%02d\n",
                boot_st.wYear, boot_st.wMonth, boot_st.wDay,
                boot_st.wHour, boot_st.wMinute, boot_st.wSecond);
    } else if (pretty) {
        if (days > 0)
            wprintf(L"up %llu day%ls, %llu hour%ls, %llu minute%ls\n",
                    days, days == 1 ? L"" : L"s",
                    hours, hours == 1 ? L"" : L"s",
                    mins, mins == 1 ? L"" : L"s");
        else if (hours > 0)
            wprintf(L"up %llu hour%ls, %llu minute%ls\n",
                    hours, hours == 1 ? L"" : L"s",
                    mins, mins == 1 ? L"" : L"s");
        else
            wprintf(L"up %llu minute%ls\n", mins, mins == 1 ? L"" : L"s");
    } else {
        wprintf(L" %02d:%02d:%02d up ", st.wHour, st.wMinute, st.wSecond);
        if (days > 0)
            wprintf(L"%llu day%ls, %02llu:%02llu,  1 user,  load average: 0.00, 0.00, 0.00\n",
                    days, days == 1 ? L"" : L"s", hours, mins);
        else
            wprintf(L"%02llu:%02llu,  1 user,  load average: 0.00, 0.00, 0.00\n",
                    hours, mins);
    }
    *code = 0;
    return true;
}

static void FormatFreeVal(unsigned __int64 val, unsigned __int64 unit, bool human, wchar_t* buf, size_t sz) {
    if (human) FormatBytesHuman(val, buf, sz);
    else swprintf_s(buf, sz, L"%llu", val / unit);
}

bool Builtin_Free(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: free [options]\n"
                L"Display amount of free and used memory in the system.\n\n"
                L"  -b, --bytes         show output in bytes\n"
                L"  -k, --kibi          show output in kibibytes (default)\n"
                L"  -m, --mebi          show output in mebibytes\n"
                L"  -g, --gibi          show output in gibibytes\n"
                L"  -h, --human         show human-readable output\n"
                L"  -t, --total         show total for RAM + swap\n");
        *code = 0;
        return true;
    }

    bool human = false, show_total = false;
    unsigned __int64 unit = 1024;
    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* a = cmd->argv[i];
        if (wcscmp(a, L"-b") == 0 || wcscmp(a, L"--bytes") == 0) { unit = 1; human = false; }
        else if (wcscmp(a, L"-k") == 0 || wcscmp(a, L"--kibi") == 0) { unit = 1024; human = false; }
        else if (wcscmp(a, L"-m") == 0 || wcscmp(a, L"--mebi") == 0) { unit = 1024 * 1024; human = false; }
        else if (wcscmp(a, L"-g") == 0 || wcscmp(a, L"--gibi") == 0) { unit = 1024ULL * 1024 * 1024; human = false; }
        else if (wcscmp(a, L"-h") == 0 || wcscmp(a, L"--human") == 0) human = true;
        else if (wcscmp(a, L"-t") == 0 || wcscmp(a, L"--total") == 0) show_total = true;
    }

    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) {
        fwprintf(stderr, L"free: failed to query memory status\n");
        *code = 1;
        return true;
    }

    unsigned __int64 mem_total = ms.ullTotalPhys;
    unsigned __int64 mem_avail = ms.ullAvailPhys;
    unsigned __int64 mem_used = (mem_total >= mem_avail) ? (mem_total - mem_avail) : 0;
    unsigned __int64 mem_free = mem_avail;

    unsigned __int64 swap_total = (ms.ullTotalPageFile > ms.ullTotalPhys) ? (ms.ullTotalPageFile - ms.ullTotalPhys) : 0;
    unsigned __int64 swap_avail = (ms.ullAvailPageFile > ms.ullAvailPhys) ? (ms.ullAvailPageFile - ms.ullAvailPhys) : ms.ullAvailPageFile;
    unsigned __int64 swap_used = (swap_total >= swap_avail) ? (swap_total - swap_avail) : 0;
    unsigned __int64 swap_free = swap_avail;

    wchar_t mt[32], mu[32], mf[32], ma[32];
    FormatFreeVal(mem_total, unit, human, mt, _countof(mt));
    FormatFreeVal(mem_used, unit, human, mu, _countof(mu));
    FormatFreeVal(mem_free, unit, human, mf, _countof(mf));
    FormatFreeVal(mem_avail, unit, human, ma, _countof(ma));

    wchar_t st[32], su[32], sf[32];
    FormatFreeVal(swap_total, unit, human, st, _countof(st));
    FormatFreeVal(swap_used, unit, human, su, _countof(su));
    FormatFreeVal(swap_free, unit, human, sf, _countof(sf));

    wprintf(L"               total        used        free      shared  buff/cache   available\n");
    wprintf(L"Mem:    %12ls%12ls%12ls%12ls%12ls%12ls\n", mt, mu, mf, L"0", L"0", ma);
    wprintf(L"Swap:   %12ls%12ls%12ls\n", st, su, sf);

    if (show_total) {
        wchar_t tt[32], tu[32], tf[32];
        FormatFreeVal(mem_total + swap_total, unit, human, tt, _countof(tt));
        FormatFreeVal(mem_used + swap_used, unit, human, tu, _countof(tu));
        FormatFreeVal(mem_free + swap_free, unit, human, tf, _countof(tf));
        wprintf(L"Total:  %12ls%12ls%12ls\n", tt, tu, tf);
    }
    *code = 0;
    return true;
}

bool Builtin_Watch(IShell* shell, CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: watch [options] command\n"
                L"Execute a program periodically, showing output fullscreen.\n\n"
                L"  -n, --interval <secs>  seconds to wait between updates (default 2.0)\n"
                L"  -t, --no-title         turn off header\n"
                L"  -d, --differences      highlight differences between updates\n");
        *code = 0;
        return true;
    }

    double interval = 2.0;
    bool no_title = false;
    int cmd_start = cmd->argc;

    for (int i = 1; i < cmd->argc; i++) {
        if ((wcscmp(cmd->argv[i], L"-n") == 0 || wcscmp(cmd->argv[i], L"--interval") == 0) && i + 1 < cmd->argc) {
            interval = _wtof(cmd->argv[++i]);
            if (interval < 0.1) interval = 0.1;
        } else if (wcscmp(cmd->argv[i], L"-t") == 0 || wcscmp(cmd->argv[i], L"--no-title") == 0) no_title = true;
        else if (wcscmp(cmd->argv[i], L"-d") == 0 || wcscmp(cmd->argv[i], L"--differences") == 0) { }
        else if (cmd->argv[i][0] != L'-') {
            cmd_start = i;
            break;
        }
    }

    if (cmd_start >= cmd->argc) {
        fwprintf(stderr, L"watch: command missing\n");
        *code = 1;
        return true;
    }

    wchar_t full_cmd[4096] = {0};
    for (int i = cmd_start; i < cmd->argc; i++) {
        /* Arguments are already expanded; quote them so ExecuteLine can't expand them again. */
        if (!Ksh_AppendShellWord(full_cmd, _countof(full_cmd), cmd->argv[i])) {
            fwprintf(stderr, L"watch: command too long\n");
            *code = 1;
            return true;
        }
    }

    bool is_interactive = _isatty(_fileno(stdout)) != 0;
    do {
        if (!no_title) {
            SYSTEMTIME st; GetLocalTime(&st);
            wprintf(L"Every %.1fs: %ls    %04d-%02d-%02d %02d:%02d:%02d\n\n",
                    interval, full_cmd, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        }
        shell->ExecuteLine(shell, full_cmd);
        if (!is_interactive) break;
        Sleep((DWORD)(interval * 1000));
        if (_kbhit()) { (void)_getch(); break; }
    } while (true);

    *code = 0;
    return true;
}

bool Builtin_Stty(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0)) {
        wprintf(L"Usage: stty [-a] [size]\n"
                L"Print terminal characteristics.\n\n"
                L"  size        print the number of rows and columns\n"
                L"  -a, --all   print all current settings in human-readable form\n");
        *code = 0;
        return true;
    }

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    int rows = 24, cols = 80;
    if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
        rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
        cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    }

    if (cmd->argc > 1 && wcscmp(cmd->argv[1], L"size") == 0) {
        wprintf(L"%d %d\n", rows, cols);
        *code = 0;
        return true;
    }

    wprintf(L"speed 38400 baud; rows %d; columns %d; line = 0;\n"
            L"intr = ^C; quit = ^\\; erase = ^?; kill = ^U; eof = ^D; eol = <undef>;\n",
            rows, cols);
    *code = 0;
    return true;
}

/* ========================================================================= */
/* TOP: Authentic Interactive & Batch Process Monitor                        */
/* ========================================================================= */

typedef enum TopSortField {
    TOP_SORT_CPU = 0,
    TOP_SORT_MEM,
    TOP_SORT_TIME,
    TOP_SORT_PID,
    TOP_SORT_RES,
    TOP_SORT_VIRT,
    TOP_SORT_SHR,
    TOP_SORT_USER,
    TOP_SORT_COMMAND,
    TOP_SORT_THR
} TopSortField;

typedef struct TopProcEntry {
    DWORD pid;
    DWORD threads;
    int priority;
    int nice;
    unsigned __int64 virt_bytes;
    unsigned __int64 res_bytes;
    unsigned __int64 shr_bytes;
    unsigned __int64 cpu_time_100ns;
    double cpu_pct;
    double mem_pct;
    wchar_t state;
    wchar_t user[64];
    wchar_t comm[64];
    wchar_t full_path[KSH_PATH_MAX];
} TopProcEntry;

typedef struct TopPrevSample {
    DWORD pid;
    unsigned __int64 cpu_time_100ns;
} TopPrevSample;

typedef struct TopSortCtx {
    TopSortField field;
    bool reverse;
} TopSortCtx;

static unsigned __int64 TopFileTimeToU64(const FILETIME* ft) {
    ULARGE_INTEGER u;
    u.LowPart = ft->dwLowDateTime;
    u.HighPart = ft->dwHighDateTime;
    return u.QuadPart;
}

static void TopFormatMem(unsigned __int64 bytes, wchar_t scale, wchar_t* out, size_t out_cap) {
    double val = 0.0;
    const wchar_t* sfx = L"";
    if (scale == L'k') {
        unsigned __int64 kb = bytes / 1024ULL;
        _snwprintf_s(out, out_cap, _TRUNCATE, L"%7llu", kb);
        return;
    } else if (scale == L'm') {
        val = (double)bytes / (1024.0 * 1024.0);
        sfx = L"m";
    } else if (scale == L'g') {
        val = (double)bytes / (1024.0 * 1024.0 * 1024.0);
        sfx = L"g";
    } else if (scale == L't') {
        val = (double)bytes / (1024.0 * 1024.0 * 1024.0 * 1024.0);
        sfx = L"t";
    } else {
        if (bytes >= 10ULL * 1024ULL * 1024ULL * 1024ULL) {
            val = (double)bytes / (1024.0 * 1024.0 * 1024.0);
            _snwprintf_s(out, out_cap, _TRUNCATE, L"%6.1fg", val);
        } else if (bytes >= 10ULL * 1024ULL * 1024ULL) {
            val = (double)bytes / (1024.0 * 1024.0);
            _snwprintf_s(out, out_cap, _TRUNCATE, L"%6.1fm", val);
        } else {
            _snwprintf_s(out, out_cap, _TRUNCATE, L"%7llu", bytes / 1024ULL);
        }
        return;
    }
    _snwprintf_s(out, out_cap, _TRUNCATE, L"%6.1f%ls", val, sfx);
}

static int TopPriorityToNice(DWORD pclass, int* out_pr) {
    switch (pclass) {
    case REALTIME_PRIORITY_CLASS:     *out_pr = -20; return -20;
    case HIGH_PRIORITY_CLASS:         *out_pr = 5;   return -15;
    case ABOVE_NORMAL_PRIORITY_CLASS: *out_pr = 10;  return -10;
    case NORMAL_PRIORITY_CLASS:       *out_pr = 20;  return 0;
    case BELOW_NORMAL_PRIORITY_CLASS: *out_pr = 30;  return 10;
    case IDLE_PRIORITY_CLASS:         *out_pr = 39;  return 19;
    default:                          *out_pr = 20;  return 0;
    }
}

static int __cdecl TopCompareProcs(void* ctx_ptr, const void* a, const void* b) {
    const TopSortCtx* ctx = (const TopSortCtx*)ctx_ptr;
    const TopProcEntry* pa = (const TopProcEntry*)a;
    const TopProcEntry* pb = (const TopProcEntry*)b;
    int cmp = 0;

    switch (ctx->field) {
    case TOP_SORT_CPU:
        cmp = (pa->cpu_pct > pb->cpu_pct) ? -1 : (pa->cpu_pct < pb->cpu_pct ? 1 : 0);
        if (cmp == 0) cmp = (pa->mem_pct > pb->mem_pct) ? -1 : (pa->mem_pct < pb->mem_pct ? 1 : 0);
        break;
    case TOP_SORT_MEM:
        cmp = (pa->mem_pct > pb->mem_pct) ? -1 : (pa->mem_pct < pb->mem_pct ? 1 : 0);
        break;
    case TOP_SORT_TIME:
        cmp = (pa->cpu_time_100ns > pb->cpu_time_100ns) ? -1 : (pa->cpu_time_100ns < pb->cpu_time_100ns ? 1 : 0);
        break;
    case TOP_SORT_PID:
        cmp = (pa->pid < pb->pid) ? -1 : (pa->pid > pb->pid ? 1 : 0);
        break;
    case TOP_SORT_RES:
        cmp = (pa->res_bytes > pb->res_bytes) ? -1 : (pa->res_bytes < pb->res_bytes ? 1 : 0);
        break;
    case TOP_SORT_VIRT:
        cmp = (pa->virt_bytes > pb->virt_bytes) ? -1 : (pa->virt_bytes < pb->virt_bytes ? 1 : 0);
        break;
    case TOP_SORT_SHR:
        cmp = (pa->shr_bytes > pb->shr_bytes) ? -1 : (pa->shr_bytes < pb->shr_bytes ? 1 : 0);
        break;
    case TOP_SORT_USER:
        cmp = _wcsicmp(pa->user, pb->user);
        break;
    case TOP_SORT_COMMAND:
        cmp = _wcsicmp(pa->comm, pb->comm);
        break;
    case TOP_SORT_THR:
        cmp = (pa->threads > pb->threads) ? -1 : (pa->threads < pb->threads ? 1 : 0);
        break;
    }

    if (cmp == 0) cmp = (pa->pid < pb->pid) ? -1 : (pa->pid > pb->pid ? 1 : 0);
    return ctx->reverse ? -cmp : cmp;
}

static bool TopParseSortField(const wchar_t* s, TopSortField* out_field, bool* out_rev) {
    if (!s || !*s) return false;
    if (*s == L'+') { *out_rev = true; s++; }
    else if (*s == L'-') { *out_rev = false; s++; }
    if (_wcsicmp(s, L"%CPU") == 0 || _wcsicmp(s, L"CPU") == 0 || _wcsicmp(s, L"pcpu") == 0) { *out_field = TOP_SORT_CPU; return true; }
    if (_wcsicmp(s, L"%MEM") == 0 || _wcsicmp(s, L"MEM") == 0 || _wcsicmp(s, L"pmem") == 0) { *out_field = TOP_SORT_MEM; return true; }
    if (_wcsicmp(s, L"TIME") == 0 || _wcsicmp(s, L"TIME+") == 0) { *out_field = TOP_SORT_TIME; return true; }
    if (_wcsicmp(s, L"PID") == 0) { *out_field = TOP_SORT_PID; return true; }
    if (_wcsicmp(s, L"RES") == 0 || _wcsicmp(s, L"RSS") == 0) { *out_field = TOP_SORT_RES; return true; }
    if (_wcsicmp(s, L"VIRT") == 0) { *out_field = TOP_SORT_VIRT; return true; }
    if (_wcsicmp(s, L"SHR") == 0) { *out_field = TOP_SORT_SHR; return true; }
    if (_wcsicmp(s, L"USER") == 0) { *out_field = TOP_SORT_USER; return true; }
    if (_wcsicmp(s, L"COMMAND") == 0 || _wcsicmp(s, L"COMM") == 0) { *out_field = TOP_SORT_COMMAND; return true; }
    if (_wcsicmp(s, L"THR") == 0 || _wcsicmp(s, L"NLWP") == 0) { *out_field = TOP_SORT_THR; return true; }
    return false;
}

static void TopQueryUserForPid(HANDLE hProc, DWORD pid, wchar_t* out, size_t out_cap) {
    if (pid == 0 || pid == 4) {
        wcsncpy_s(out, out_cap, L"SYSTEM", _TRUNCATE);
        return;
    }
    HANDLE hToken = NULL;
    if (OpenProcessToken(hProc, TOKEN_QUERY, &hToken)) {
        DWORD len = 0;
        GetTokenInformation(hToken, TokenUser, NULL, 0, &len);
        if (len > 0) {
            TOKEN_USER* pTu = (TOKEN_USER*)malloc(len);
            if (pTu && GetTokenInformation(hToken, TokenUser, pTu, len, &len)) {
                wchar_t name[64] = {0}, dom[64] = {0};
                DWORD nl = _countof(name), dl = _countof(dom);
                SID_NAME_USE use;
                if (LookupAccountSidW(NULL, pTu->User.Sid, name, &nl, dom, &dl, &use)) {
                    wcsncpy_s(out, out_cap, name, _TRUNCATE);
                    free(pTu);
                    CloseHandle(hToken);
                    return;
                }
            }
            free(pTu);
        }
        CloseHandle(hToken);
    }
    wcsncpy_s(out, out_cap, L"-", _TRUNCATE);
}

static size_t TopCollectProcesses(TopProcEntry** out_list, unsigned __int64 total_phys,
                                  const TopPrevSample* prev, size_t prev_count,
                                  unsigned __int64 wall_delta_100ns, DWORD ncpu,
                                  const DWORD* pid_filter, int pid_filter_count,
                                  const wchar_t* user_filter, bool show_cmdpath) {
    *out_list = NULL;
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) return 0;

    size_t cap = 128, count = 0;
    TopProcEntry* list = (TopProcEntry*)calloc(cap, sizeof(TopProcEntry));
    if (!list) { CloseHandle(hSnap); return 0; }

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(hSnap, &pe)) {
        do {
            if (pid_filter_count > 0) {
                bool matched_pid = false;
                for (int p = 0; p < pid_filter_count; p++) {
                    if (pid_filter[p] == pe.th32ProcessID) { matched_pid = true; break; }
                }
                if (!matched_pid) continue;
            }

            if (count == cap) {
                size_t ncap = cap * 2;
                TopProcEntry* grown = (TopProcEntry*)realloc(list, ncap * sizeof(TopProcEntry));
                if (!grown) break;
                list = grown;
                cap = ncap;
            }

            TopProcEntry* ent = &list[count];
            memset(ent, 0, sizeof(*ent));
            ent->pid = pe.th32ProcessID;
            ent->threads = pe.cntThreads;
            ent->priority = 20;
            ent->nice = 0;
            ent->state = L'S';
            wcsncpy_s(ent->comm, _countof(ent->comm), pe.szExeFile, _TRUNCATE);
            wcsncpy_s(ent->full_path, _countof(ent->full_path), pe.szExeFile, _TRUNCATE);
            wcsncpy_s(ent->user, _countof(ent->user), L"-", _TRUNCATE);

            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (hProc) {
                TopQueryUserForPid(hProc, pe.th32ProcessID, ent->user, _countof(ent->user));

                DWORD pclass = GetPriorityClass(hProc);
                if (pclass) ent->nice = TopPriorityToNice(pclass, &ent->priority);

                PROCESS_MEMORY_COUNTERS_EX pmc = {0};
                pmc.cb = sizeof(pmc);
                if (GetProcessMemoryInfo(hProc, (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc))) {
                    ent->res_bytes = pmc.WorkingSetSize;
                    ent->virt_bytes = pmc.PrivateUsage ? pmc.PrivateUsage : pmc.PagefileUsage;
                    ent->shr_bytes = pmc.QuotaPagedPoolUsage + pmc.QuotaNonPagedPoolUsage;
                    if (total_phys > 0) {
                        ent->mem_pct = ((double)ent->res_bytes * 100.0) / (double)total_phys;
                    }
                }

                FILETIME ftC, ftE, ftK, ftU;
                if (GetProcessTimes(hProc, &ftC, &ftE, &ftK, &ftU)) {
                    ent->cpu_time_100ns = TopFileTimeToU64(&ftK) + TopFileTimeToU64(&ftU);
                }

                if (show_cmdpath) {
                    DWORD plen = _countof(ent->full_path);
                    QueryFullProcessImageNameW(hProc, 0, ent->full_path, &plen);
                }
                CloseHandle(hProc);
            } else if (pe.th32ProcessID == 0 || pe.th32ProcessID == 4) {
                wcsncpy_s(ent->user, _countof(ent->user), L"SYSTEM", _TRUNCATE);
            }

            if (user_filter && *user_filter) {
                if (!StrContainsW(ent->user, user_filter, true)) continue;
            }

            if (prev && wall_delta_100ns > 0 && ncpu > 0) {
                for (size_t k = 0; k < prev_count; k++) {
                    if (prev[k].pid == ent->pid) {
                        if (ent->cpu_time_100ns >= prev[k].cpu_time_100ns) {
                            unsigned __int64 d = ent->cpu_time_100ns - prev[k].cpu_time_100ns;
                            ent->cpu_pct = ((double)d * 100.0) / ((double)wall_delta_100ns * (double)ncpu);
                            if (ent->cpu_pct > 100.0 * (double)ncpu) ent->cpu_pct = 100.0 * (double)ncpu;
                            if (ent->cpu_pct >= 0.05) ent->state = L'R';
                        }
                        break;
                    }
                }
            }
            count++;
        } while (Process32NextW(hSnap, &pe));
    }

    CloseHandle(hSnap);
    *out_list = list;
    return count;
}

typedef struct TopFrameBuf {
    wchar_t* data;
    size_t len;
    size_t cap;
} TopFrameBuf;

static void TopBufAppendf(TopFrameBuf* fb, const wchar_t* fmt, ...) {
    if (!fb) return;
    if (!fb->data) {
        fb->cap = 16384;
        fb->data = (wchar_t*)malloc(fb->cap * sizeof(wchar_t));
        if (!fb->data) { fb->cap = 0; return; }
        fb->data[0] = L'\0';
    }
    for (;;) {
        size_t avail = fb->cap - fb->len;
        va_list ap;
        va_start(ap, fmt);
        int needed = _vsnwprintf_s(fb->data + fb->len, avail, _TRUNCATE, fmt, ap);
        va_end(ap);
        if (needed >= 0 && (size_t)needed < avail - 1) {
            fb->len += (size_t)needed;
            return;
        }
        size_t new_cap = fb->cap * 2;
        if (new_cap <= fb->cap) return;
        wchar_t* next = (wchar_t*)realloc(fb->data, new_cap * sizeof(wchar_t));
        if (!next) return;
        fb->data = next;
        fb->cap = new_cap;
    }
}

bool Builtin_Top(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (_wcsicmp(cmd->argv[1], L"/?") == 0 || wcscmp(cmd->argv[1], L"--help") == 0 || wcscmp(cmd->argv[1], L"-h") == 0)) {
        wprintf(L"Usage:\n"
                L"  top -hv | -bcHiOSs -d secs -n max -u|U user -p pid[,pid...] -o field -w [cols]\n\n"
                L"Display dynamic real-time view of running processes.\n\n"
                L"  -b           Batch-mode operation (no ANSI cursor escapes)\n"
                L"  -c           Command-line / full image path toggle\n"
                L"  -d SECS      Delay time interval between updates (default 1.5s)\n"
                L"  -s SECS      BSD alias for -d\n"
                L"  -E SCALE     Scale summary/task memory: k (KiB), m (MiB), g (GiB), t (TiB)\n"
                L"  -H           Show thread counts (THR column)\n"
                L"  -i           Hide idle processes (0.0%% CPU)\n"
                L"  -n NUM       Number of iterations before exiting\n"
                L"  -o FIELD     Sort by field (%%CPU, %%MEM, PID, TIME+, RES, VIRT, SHR, USER, COMMAND, THR)\n"
                L"  -p PID,...   Monitor only specified process ID(s)\n"
                L"  -S           Cumulative CPU time mode\n"
                L"  -u, -U USER  Monitor only processes owned by USER\n"
                L"  -1           Toggle per-CPU / aggregate CPU header\n"
                L"  -w [COLS]    Override output width\n"
                L"  -v, -V       Print version information and exit\n\n"
                L"Interactive keys: q/Esc quit, Space refresh, P sort %%CPU, M sort %%MEM,\n"
                L"  T sort TIME+, N sort PID, R reverse sort, i idle toggle, c cmdline toggle,\n"
                L"  H threads toggle, k kill PID, r renice PID, h/? help\n");
        *code = 0;
        return true;
    }

    bool batch_mode = (_isatty(_fileno(stdout)) == 0);
    bool show_cmdpath = false;
    bool show_threads = false;
    bool hide_idle = false;
    bool cumulative = false;
    bool single_cpu_detail = false;
    double delay_sec = 1.5;
    long max_iters = -1;
    wchar_t mem_scale = 0;
    int width_override = 0;
    TopSortField sort_field = TOP_SORT_CPU;
    bool sort_reverse = false;
    const wchar_t* user_filter = NULL;
    DWORD pid_filter[64];
    int pid_filter_count = 0;

    for (int i = 1; i < cmd->argc; i++) {
        const wchar_t* arg = cmd->argv[i];
        if (wcscmp(arg, L"--version") == 0) {
            wprintf(L"top (%ls)\n", NTKSH_VERSION);
            *code = 0;
            return true;
        }
        if (arg[0] == L'-' && arg[1] != L'\0') {
            for (int j = 1; arg[j]; j++) {
                wchar_t c = arg[j];
                if (c == L'v' || c == L'V') {
                    wprintf(L"top (%ls)\n", NTKSH_VERSION);
                    *code = 0;
                    return true;
                } else if (c == L'b') {
                    batch_mode = true;
                } else if (c == L'c') {
                    show_cmdpath = true;
                } else if (c == L'H') {
                    show_threads = true;
                } else if (c == L'i') {
                    hide_idle = true;
                } else if (c == L'S') {
                    cumulative = true;
                } else if (c == L'1') {
                    single_cpu_detail = !single_cpu_detail;
                } else if (c == L'd' || c == L's') {
                    const wchar_t* val = arg[j + 1] ? (arg + j + 1) : ((i + 1 < cmd->argc) ? cmd->argv[++i] : NULL);
                    if (!val) { fwprintf(stderr, L"top: -%lc requires an argument\n", c); *code = 1; return true; }
                    delay_sec = _wtof(val);
                    if (delay_sec < 0.1) delay_sec = 0.1;
                    break;
                } else if (c == L'n') {
                    const wchar_t* val = arg[j + 1] ? (arg + j + 1) : ((i + 1 < cmd->argc) ? cmd->argv[++i] : NULL);
                    if (!val) { fwprintf(stderr, L"top: -n requires an argument\n", c); *code = 1; return true; }
                    max_iters = wcstol(val, NULL, 10);
                    if (max_iters < 1) max_iters = 1;
                    break;
                } else if (c == L'u' || c == L'U') {
                    const wchar_t* val = arg[j + 1] ? (arg + j + 1) : ((i + 1 < cmd->argc) ? cmd->argv[++i] : NULL);
                    if (!val) { fwprintf(stderr, L"top: -%lc requires an argument\n", c); *code = 1; return true; }
                    user_filter = val;
                    break;
                } else if (c == L'o') {
                    const wchar_t* val = arg[j + 1] ? (arg + j + 1) : ((i + 1 < cmd->argc) ? cmd->argv[++i] : NULL);
                    if (!val || !TopParseSortField(val, &sort_field, &sort_reverse)) {
                        fwprintf(stderr, L"top: invalid sort field '%ls'\n", val ? val : L"");
                        *code = 1;
                        return true;
                    }
                    break;
                } else if (c == L'E' || c == L'e') {
                    const wchar_t* val = arg[j + 1] ? (arg + j + 1) : ((i + 1 < cmd->argc) ? cmd->argv[++i] : NULL);
                    if (!val) { fwprintf(stderr, L"top: -%lc requires an argument\n", c); *code = 1; return true; }
                    mem_scale = (wchar_t)towlower(val[0]);
                    break;
                } else if (c == L'w') {
                    if (arg[j + 1] && iswdigit(arg[j + 1])) {
                        width_override = (int)wcstol(arg + j + 1, NULL, 10);
                    } else if (i + 1 < cmd->argc && iswdigit(cmd->argv[i + 1][0])) {
                        width_override = (int)wcstol(cmd->argv[++i], NULL, 10);
                    }
                    break;
                } else if (c == L'p') {
                    const wchar_t* val = arg[j + 1] ? (arg + j + 1) : ((i + 1 < cmd->argc) ? cmd->argv[++i] : NULL);
                    if (!val) { fwprintf(stderr, L"top: -p requires PID(s)\n"); *code = 1; return true; }
                    const wchar_t* p = val;
                    while (*p && pid_filter_count < 64) {
                        wchar_t* endp = NULL;
                        DWORD pid = (DWORD)wcstoul(p, &endp, 10);
                        if (endp != p) pid_filter[pid_filter_count++] = pid;
                        if (*endp == L',') p = endp + 1;
                        else break;
                    }
                    break;
                } else {
                    fwprintf(stderr, L"top: unknown option '-%lc'\n", c);
                    *code = 1;
                    return true;
                }
            }
        }
    }
    (void)cumulative;

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    DWORD ncpu = si.dwNumberOfProcessors ? si.dwNumberOfProcessors : 1;

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD origConMode = 0;
    bool vt_enabled = false;
    if (!batch_mode && GetConsoleMode(hOut, &origConMode)) {
        if (SetConsoleMode(hOut, origConMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) {
            vt_enabled = true;
        }
    }

    if (!batch_mode && vt_enabled) {
        DWORD written = 0;
        const wchar_t* enter_seq = L"\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H";
        WriteConsoleW(hOut, enter_seq, (DWORD)wcslen(enter_seq), &written, NULL);
    }

    TopFrameBuf fb = {0};

    /* Take a short initial baseline sample so %CPU is populated even on iteration 1. */
    FILETIME ftIdle0, ftKern0, ftUser0;
    GetSystemTimes(&ftIdle0, &ftKern0, &ftUser0);
    ULONGLONG wall0 = GetTickCount64();

    MEMORYSTATUSEX ms0 = {0};
    ms0.dwLength = sizeof(ms0);
    GlobalMemoryStatusEx(&ms0);

    TopProcEntry* baseline_list = NULL;
    size_t baseline_count = TopCollectProcesses(&baseline_list, ms0.ullTotalPhys, NULL, 0, 0, ncpu,
                                                pid_filter, pid_filter_count, user_filter, false);
    TopPrevSample* prev = baseline_count ? (TopPrevSample*)malloc(baseline_count * sizeof(TopPrevSample)) : NULL;
    size_t prev_count = 0;
    if (prev) {
        for (size_t i = 0; i < baseline_count; i++) {
            prev[i].pid = baseline_list[i].pid;
            prev[i].cpu_time_100ns = baseline_list[i].cpu_time_100ns;
        }
        prev_count = baseline_count;
    }
    free(baseline_list);

    Sleep(150);

    long iter = 0;
    bool show_help_overlay = false;
    while (!g_interrupted && (max_iters < 0 || iter < max_iters)) {
        FILETIME ftIdle1, ftKern1, ftUser1;
        GetSystemTimes(&ftIdle1, &ftKern1, &ftUser1);
        ULONGLONG wall1 = GetTickCount64();

        unsigned __int64 d_idle = TopFileTimeToU64(&ftIdle1) - TopFileTimeToU64(&ftIdle0);
        unsigned __int64 d_kern = TopFileTimeToU64(&ftKern1) - TopFileTimeToU64(&ftKern0);
        unsigned __int64 d_user = TopFileTimeToU64(&ftUser1) - TopFileTimeToU64(&ftUser0);
        unsigned __int64 d_sys = d_kern + d_user;
        double us_pct = d_sys ? ((double)d_user * 100.0) / (double)d_sys : 0.0;
        double sy_pct = d_sys ? ((double)(d_kern - d_idle) * 100.0) / (double)d_sys : 0.0;
        if (sy_pct < 0.0) sy_pct = 0.0;
        double id_pct = d_sys ? ((double)d_idle * 100.0) / (double)d_sys : 100.0;
        double total_cpu_pct = 100.0 - id_pct;
        if (total_cpu_pct < 0.0) total_cpu_pct = 0.0;

        unsigned __int64 wall_delta_100ns = (wall1 > wall0) ? ((unsigned __int64)(wall1 - wall0) * 10000ULL) : 10000ULL;

        ftIdle0 = ftIdle1; ftKern0 = ftKern1; ftUser0 = ftUser1;
        wall0 = wall1;

        MEMORYSTATUSEX ms = {0};
        ms.dwLength = sizeof(ms);
        GlobalMemoryStatusEx(&ms);

        TopProcEntry* procs = NULL;
        size_t nprocs = TopCollectProcesses(&procs, ms.ullTotalPhys, prev, prev_count, wall_delta_100ns, ncpu,
                                            pid_filter, pid_filter_count, user_filter, show_cmdpath);

        /* Save current times for next iteration */
        free(prev);
        prev_count = 0;
        prev = nprocs ? (TopPrevSample*)malloc(nprocs * sizeof(TopPrevSample)) : NULL;
        if (prev) {
            for (size_t i = 0; i < nprocs; i++) {
                prev[i].pid = procs[i].pid;
                prev[i].cpu_time_100ns = procs[i].cpu_time_100ns;
            }
            prev_count = nprocs;
        }

        size_t running_cnt = 0;
        for (size_t i = 0; i < nprocs; i++) {
            if (procs[i].state == L'R') running_cnt++;
        }

        TopSortCtx sctx = { sort_field, sort_reverse };
        if (nprocs > 1) qsort_s(procs, nprocs, sizeof(TopProcEntry), TopCompareProcs, &sctx);

        int term_rows = 24, term_cols = 100;
        if (!batch_mode) {
            CONSOLE_SCREEN_BUFFER_INFO csbi;
            if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
                term_rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
                term_cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
            }
        }
        if (width_override > 0) term_cols = width_override;

        fb.len = 0;
        if (fb.data) fb.data[0] = L'\0';
        const wchar_t* eol = (!batch_mode && vt_enabled) ? L"\x1b[K\n" : L"\n";

        if (!batch_mode) {
            if (vt_enabled) {
                TopBufAppendf(&fb, L"\x1b[H");
            } else {
                COORD origin = { 0, 0 };
                SetConsoleCursorPosition(hOut, origin);
            }
        }

        SYSTEMTIME lt;
        GetLocalTime(&lt);
        ULONGLONG up_sec = GetTickCount64() / 1000ULL;
        unsigned long up_days = (unsigned long)(up_sec / 86400ULL);
        unsigned long up_hrs = (unsigned long)((up_sec % 86400ULL) / 3600ULL);
        unsigned long up_mins = (unsigned long)((up_sec % 3600ULL) / 60ULL);
        double load1 = (total_cpu_pct / 100.0) * (double)ncpu;

        TopBufAppendf(&fb, L"top - %02d:%02d:%02d up %lu day%ls, %2lu:%02lu,  1 user,  load average: %.2f, %.2f, %.2f%ls",
                      lt.wHour, lt.wMinute, lt.wSecond, up_days, up_days == 1 ? L"" : L"s", up_hrs, up_mins,
                      load1, load1, load1, eol);
        TopBufAppendf(&fb, L"Tasks: %3zu total, %3zu running, %3zu sleeping,   0 stopped,   0 zombie%ls",
                      nprocs, running_cnt, nprocs >= running_cnt ? nprocs - running_cnt : 0, eol);

        if (single_cpu_detail) {
            for (DWORD c = 0; c < ncpu && c < 8; c++) {
                TopBufAppendf(&fb, L"%%Cpu%-2lu : %5.1f us, %5.1f sy,  0.0 ni, %5.1f id,  0.0 wa,  0.0 hi,  0.0 si%ls",
                              c, us_pct, sy_pct, id_pct, eol);
            }
        } else {
            TopBufAppendf(&fb, L"%%Cpu(s): %5.1f us, %5.1f sy,  0.0 ni, %5.1f id,  0.0 wa,  0.0 hi,  0.0 si%ls",
                          us_pct, sy_pct, id_pct, eol);
        }

        double mem_div = 1024.0 * 1024.0;
        const wchar_t* mem_unit = L"MiB";
        if (mem_scale == L'k') { mem_div = 1024.0; mem_unit = L"KiB"; }
        else if (mem_scale == L'g') { mem_div = 1024.0 * 1024.0 * 1024.0; mem_unit = L"GiB"; }
        else if (mem_scale == L't') { mem_div = 1024.0 * 1024.0 * 1024.0 * 1024.0; mem_unit = L"TiB"; }

        double mem_tot = (double)ms.ullTotalPhys / mem_div;
        double mem_free = (double)ms.ullAvailPhys / mem_div;
        double mem_used = mem_tot - mem_free;
        double swp_tot = (double)ms.ullTotalPageFile / mem_div;
        double swp_free = (double)ms.ullAvailPageFile / mem_div;
        double swp_used = (swp_tot >= swp_free) ? (swp_tot - swp_free) : 0.0;

        TopBufAppendf(&fb, L"%ls Mem : %8.1f total, %8.1f free, %8.1f used, %8.1f buff/cache%ls",
                      mem_unit, mem_tot, mem_free, mem_used, 0.0, eol);
        TopBufAppendf(&fb, L"%ls Swap: %8.1f total, %8.1f free, %8.1f used. %8.1f avail Mem%ls%ls",
                      mem_unit, swp_tot, swp_free, swp_used, mem_free, eol, eol);

        if (show_help_overlay) {
            TopBufAppendf(&fb, L"Interactive commands: q/Esc=quit  Space=refresh  P=%%CPU  M=%%MEM  T=TIME+  N=PID  R=reverse%ls"
                               L"  i=hide idle  c=full path  H=threads  k=kill PID  r=renice PID  h/?=toggle help%ls%ls",
                          eol, eol, eol);
        }

        if (show_threads) {
            TopBufAppendf(&fb, L"%7ls %-10ls %3ls %3ls %7ls %7ls %7ls %ls %5ls %5ls %4ls %9ls %ls%ls",
                          L"PID", L"USER", L"PR", L"NI", L"VIRT", L"RES", L"SHR", L"S", L"%CPU", L"%MEM", L"THR", L"TIME+", L"COMMAND", eol);
        } else {
            TopBufAppendf(&fb, L"%7ls %-10ls %3ls %3ls %7ls %7ls %7ls %ls %5ls %5ls %9ls %ls%ls",
                          L"PID", L"USER", L"PR", L"NI", L"VIRT", L"RES", L"SHR", L"S", L"%CPU", L"%MEM", L"TIME+", L"COMMAND", eol);
        }

        size_t header_rows = 6 + (single_cpu_detail ? (ncpu < 8 ? ncpu : 8) : 1) + (show_help_overlay ? 3 : 0);
        size_t max_rows = batch_mode ? nprocs : (size_t)(term_rows > (int)header_rows + 1 ? term_rows - (int)header_rows - 1 : 5);
        size_t printed = 0;
        for (size_t i = 0; i < nprocs && printed < max_rows; i++) {
            const TopProcEntry* p = &procs[i];
            if (hide_idle && p->cpu_pct < 0.05) continue;

            wchar_t vbuf[16], rbuf[16], sbuf[16];
            TopFormatMem(p->virt_bytes, mem_scale, vbuf, _countof(vbuf));
            TopFormatMem(p->res_bytes, mem_scale, rbuf, _countof(rbuf));
            TopFormatMem(p->shr_bytes, mem_scale, sbuf, _countof(sbuf));

            unsigned __int64 cs = p->cpu_time_100ns / 100000ULL;
            unsigned __int64 mins = cs / 6000ULL;
            unsigned __int64 secs = (cs % 6000ULL) / 100ULL;
            unsigned __int64 huns = cs % 100ULL;
            wchar_t tbuf[24];
            _snwprintf_s(tbuf, _countof(tbuf), _TRUNCATE, L"%3llu:%02llu.%02llu", mins, secs, huns);

            const wchar_t* cmd_text = show_cmdpath ? p->full_path : p->comm;
            int cmd_avail = term_cols - (show_threads ? 82 : 77);
            if (cmd_avail < 8) cmd_avail = 8;

            if (show_threads) {
                TopBufAppendf(&fb, L"%7lu %-10.10ls %3d %3d %7ls %7ls %7ls %lc %5.1f %5.1f %4lu %9ls %.*ls%ls",
                              p->pid, p->user, p->priority, p->nice, vbuf, rbuf, sbuf, p->state,
                              p->cpu_pct, p->mem_pct, p->threads, tbuf, cmd_avail, cmd_text, eol);
            } else {
                TopBufAppendf(&fb, L"%7lu %-10.10ls %3d %3d %7ls %7ls %7ls %lc %5.1f %5.1f %9ls %.*ls%ls",
                              p->pid, p->user, p->priority, p->nice, vbuf, rbuf, sbuf, p->state,
                              p->cpu_pct, p->mem_pct, tbuf, cmd_avail, cmd_text, eol);
            }
            printed++;
        }
        if (!batch_mode && vt_enabled) {
            TopBufAppendf(&fb, L"\x1b[J");
            if (fb.data && fb.len > 0) {
                DWORD written = 0;
                WriteConsoleW(hOut, fb.data, (DWORD)fb.len, &written, NULL);
            }
        } else if (fb.data && fb.len > 0) {
            fputws(fb.data, stdout);
            fflush(stdout);
        }
        free(procs);

        iter++;
        if (max_iters >= 0 && iter >= max_iters) break;

        DWORD sleep_ms = (DWORD)(delay_sec * 1000.0);
        if (batch_mode) {
            Sleep(sleep_ms);
        } else {
            DWORD elapsed = 0;
            bool quit_now = false;
            bool refresh_now = false;
            while (elapsed < sleep_ms && !g_interrupted) {
                if (_kbhit()) {
                    wint_t ch = _getwch();
                    if (ch == 0 || ch == 0xE0) { (void)_getwch(); continue; }
                    if (ch == L'q' || ch == L'Q' || ch == 27 || ch == 3) { quit_now = true; break; }
                    if (ch == L' ' || ch == L'\r' || ch == L'\n') { refresh_now = true; break; }
                    if (ch == L'P') { sort_field = TOP_SORT_CPU; sort_reverse = false; refresh_now = true; break; }
                    if (ch == L'M') { sort_field = TOP_SORT_MEM; sort_reverse = false; refresh_now = true; break; }
                    if (ch == L'T') { sort_field = TOP_SORT_TIME; sort_reverse = false; refresh_now = true; break; }
                    if (ch == L'N') { sort_field = TOP_SORT_PID; sort_reverse = false; refresh_now = true; break; }
                    if (ch == L'R') { sort_reverse = !sort_reverse; refresh_now = true; break; }
                    if (ch == L'i') { hide_idle = !hide_idle; refresh_now = true; break; }
                    if (ch == L'c') { show_cmdpath = !show_cmdpath; refresh_now = true; break; }
                    if (ch == L'H') { show_threads = !show_threads; refresh_now = true; break; }
                    if (ch == L'1') { single_cpu_detail = !single_cpu_detail; refresh_now = true; break; }
                    if (ch == L'h' || ch == L'?') { show_help_overlay = !show_help_overlay; refresh_now = true; break; }
                    if (ch == L'k') {
                        if (vt_enabled) wprintf(L"\x1b[?25h");
                        wprintf(L"\nPID to kill: ");
                        fflush(stdout);
                        wchar_t kbuf[32] = {0};
                        if (fgetws(kbuf, _countof(kbuf), stdin)) {
                            DWORD kpid = (DWORD)wcstoul(kbuf, NULL, 10);
                            if (kpid > 0) {
                                HANDLE hp = OpenProcess(PROCESS_TERMINATE, FALSE, kpid);
                                if (hp) { TerminateProcess(hp, 15); CloseHandle(hp); }
                            }
                        }
                        if (vt_enabled) wprintf(L"\x1b[?25l");
                        fflush(stdout);
                        refresh_now = true;
                        break;
                    }
                    if (ch == L'r') {
                        if (vt_enabled) wprintf(L"\x1b[?25h");
                        wprintf(L"\nPID to renice: ");
                        fflush(stdout);
                        wchar_t rbuf[32] = {0};
                        if (fgetws(rbuf, _countof(rbuf), stdin)) {
                            DWORD rpid = (DWORD)wcstoul(rbuf, NULL, 10);
                            wprintf(L"Renice PID %lu to value (-20..19): ", rpid);
                            fflush(stdout);
                            wchar_t nbuf[32] = {0};
                            if (rpid > 0 && fgetws(nbuf, _countof(nbuf), stdin)) {
                                int nv = _wtoi(nbuf);
                                DWORD pc = NORMAL_PRIORITY_CLASS;
                                if (nv <= -15) pc = HIGH_PRIORITY_CLASS;
                                else if (nv < 0) pc = ABOVE_NORMAL_PRIORITY_CLASS;
                                else if (nv >= 15) pc = IDLE_PRIORITY_CLASS;
                                else if (nv > 0) pc = BELOW_NORMAL_PRIORITY_CLASS;
                                HANDLE hp = OpenProcess(PROCESS_SET_INFORMATION, FALSE, rpid);
                                if (hp) { SetPriorityClass(hp, pc); CloseHandle(hp); }
                            }
                        }
                        if (vt_enabled) wprintf(L"\x1b[?25l");
                        fflush(stdout);
                        refresh_now = true;
                        break;
                    }
                }
                DWORD step = (sleep_ms - elapsed > 50) ? 50 : (sleep_ms - elapsed);
                Sleep(step);
                elapsed += step;
            }
            if (quit_now) break;
            (void)refresh_now;
        }
    }

    free(fb.data);
    free(prev);
    if (!batch_mode && vt_enabled) {
        DWORD written = 0;
        const wchar_t* leave_seq = L"\x1b[?25h\x1b[?1049l";
        WriteConsoleW(hOut, leave_seq, (DWORD)wcslen(leave_seq), &written, NULL);
    }
    if (vt_enabled) SetConsoleMode(hOut, origConMode);
    *code = 0;
    return true;
}

bool Builtin_Fork(IShell* shell, CommandAST* cmd, int* code) {
    if (!shell || !cmd || !code) return true;
    bool background = false;
    bool scriptMode = false;
    int argi = 1;

    while (argi < cmd->argc && cmd->argv[argi] && cmd->argv[argi][0] == L'-') {
        const wchar_t* opt = cmd->argv[argi];
        if (wcscmp(opt, L"--") == 0) {
            argi++;
            break;
        }
        if (wcscmp(opt, L"-h") == 0 || wcscmp(opt, L"--help") == 0) {
            wprintf(L"Usage: fork [-b] [-c script | command [args...]]\n");
            wprintf(L"  -b    Run forked child in background (sets $!)\n");
            wprintf(L"  -c    Execute single script string in forked child\n");
            *code = 0;
            return true;
        }
        bool matched = false;
        for (const wchar_t* p = opt + 1; *p; p++) {
            if (*p == L'b') { background = true; matched = true; }
            else if (*p == L'c') { scriptMode = true; matched = true; }
            else {
                fwprintf(stderr, L"fork: unknown option: -%lc\n", *p);
                *code = 1;
                return true;
            }
        }
        if (!matched) break;
        argi++;
        if (scriptMode) break;
    }

    if (argi >= cmd->argc) {
        fwprintf(stderr, L"Usage: fork [-b] [-c script | command [args...]]\n");
        *code = 1;
        return true;
    }

    const wchar_t* commandStr = NULL;
    wchar_t* builtCmd = NULL;
    if (scriptMode) {
        commandStr = cmd->argv[argi];
    } else {
        size_t cap = 256;
        for (int i = argi; i < cmd->argc; i++) {
            if (cmd->argv[i]) cap += wcslen(cmd->argv[i]) * 2 + 8;
        }
        builtCmd = (wchar_t*)calloc(cap, sizeof(wchar_t));
        if (!builtCmd) {
            *code = 1;
            return true;
        }
        for (int i = argi; i < cmd->argc; i++) {
            if (!Ksh_AppendShellWord(builtCmd, cap, cmd->argv[i] ? cmd->argv[i] : L"")) {
                free(builtCmd);
                fwprintf(stderr, L"fork: command too long\n");
                *code = 1;
                return true;
            }
        }
        commandStr = builtCmd;
    }

    int childExit = 0;
    DWORD childPid = 0;
    bool ok = Shell_ForkSpawn(shell, commandStr, background, &childExit, &childPid);
    free(builtCmd);
    if (!ok) {
        fwprintf(stderr, L"fork: failed to spawn child shell\n");
        *code = 1;
        return true;
    }
    *code = background ? 0 : childExit;
    return true;
}

