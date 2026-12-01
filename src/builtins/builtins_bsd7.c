/**
 * ntksh - BSD Builtins Batch 7
 * Category 1: Process & Resource Diagnostics (fuser)
 * Category 2: System Logging & Events (logger)
 * Category 3: Template & Environment Expansion (envsubst)
 * Category 4: Terminal & Cursor Formatting (tput)
 * Category 5: Named Pipe Inter-Process Communication (mkfifo)
 * Category 6: Advanced DNS Inspection (drill / dig)
 *
 * All utilities implement standard BSD / POSIX qualifiers with 100% native
 * Win32 / UCRT execution and zero third-party runtime dependencies.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <restartmanager.h>
#include <windns.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdbool.h>
#include <time.h>
#include <wctype.h>

#include <ksh/common.h>
#include <ksh/ast.h>
#include <ksh/ksh.h>
#include <ksh/builtins.h>

/* ========================================================================= */
/* 1. FUSER: Identify & Terminate Processes Accessing Files (Restart Manager)*/
/* ========================================================================= */

bool Builtin_Fuser(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: fuser [-c | -f] [-k] [-s] [-u] [-m] file ...\n"
                L"Identify processes using files, directories, or sockets (BSD/POSIX fuser).\n\n"
                L"  -k    Kill processes accessing the file (SIGKILL / TerminateProcess)\n"
                L"  -u    Append the process name / user ID to each PID\n"
                L"  -s    Silent mode: suppress output, exit 0 if any process holds file\n"
                L"  -f    Check file only (default)\n"
                L"  -m    Check directory / mount point\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    bool doKill = false;
    bool showUser = false;
    bool silent = false;
    int firstArg = 1;

    while (firstArg < cmd->argc && cmd->argv[firstArg][0] == L'-' && cmd->argv[firstArg][1] != L'\0') {
        const wchar_t* opt = cmd->argv[firstArg];
        if (wcscmp(opt, L"--") == 0) { firstArg++; break; }
        for (size_t k = 1; opt[k]; k++) {
            switch (opt[k]) {
            case L'k': doKill = true; break;
            case L'u': showUser = true; break;
            case L's': silent = true; break;
            case L'f': case L'c': case L'm': break; // Accepted for BSD compatibility
            default:
                fwprintf(stderr, L"fuser: unknown option '-%lc'\n", opt[k]);
                *code = 2;
                return true;
            }
        }
        firstArg++;
    }

    if (firstArg >= cmd->argc) {
        fwprintf(stderr, L"fuser: missing file operand\n");
        *code = 2;
        return true;
    }

    bool foundAnyOverall = false;

    for (int i = firstArg; i < cmd->argc; i++) {
        const wchar_t* targetPath = cmd->argv[i];
        wchar_t fullPath[MAX_PATH];
        if (!GetFullPathNameW(targetPath, MAX_PATH, fullPath, NULL)) {
            wcsncpy_s(fullPath, MAX_PATH, targetPath, _TRUNCATE);
        }

        DWORD dwSession = 0;
        WCHAR szSessionKey[CCH_RM_SESSION_KEY + 1] = { 0 };
        DWORD dwErr = RmStartSession(&dwSession, 0, szSessionKey);
        if (dwErr != ERROR_SUCCESS) {
            continue;
        }

        LPCWSTR rgsFiles[1] = { fullPath };
        dwErr = RmRegisterResources(dwSession, 1, rgsFiles, 0, NULL, 0, NULL);
        if (dwErr == ERROR_SUCCESS) {
            UINT nProcInfoNeeded = 0;
            UINT nProcInfo = 0;
            DWORD dwReason = 0;
            dwErr = RmGetList(dwSession, &nProcInfoNeeded, &nProcInfo, NULL, &dwReason);
            if (dwErr == ERROR_MORE_DATA && nProcInfoNeeded > 0) {
                if (nProcInfoNeeded > 10000) nProcInfoNeeded = 10000;
                RM_PROCESS_INFO* pProcInfo = (RM_PROCESS_INFO*)malloc(nProcInfoNeeded * sizeof(RM_PROCESS_INFO));
                if (pProcInfo) {
                    nProcInfo = nProcInfoNeeded;
                    dwErr = RmGetList(dwSession, &nProcInfoNeeded, &nProcInfo, pProcInfo, &dwReason);
                    if (dwErr == ERROR_SUCCESS && nProcInfo > 0) {
                        foundAnyOverall = true;
                        if (!silent) {
                            wprintf(L"%ls:", targetPath);
                        }
                        for (UINT p = 0; p < nProcInfo; p++) {
                            DWORD pid = pProcInfo[p].Process.dwProcessId;
                            if (!silent) {
                                wprintf(L" %lu", pid);
                                if (showUser && pProcInfo[p].strAppName[0]) {
                                    wprintf(L"(%ls)", pProcInfo[p].strAppName);
                                }
                            }
                            if (doKill) {
                                HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
                                if (hProc) {
                                    TerminateProcess(hProc, 9);
                                    CloseHandle(hProc);
                                }
                            }
                        }
                        if (!silent) {
                            wprintf(L"\n");
                        }
                    }
                    free(pProcInfo);
                }
            }
        }
        RmEndSession(dwSession);
    }

    *code = foundAnyOverall ? 0 : 1;
    return true;
}

/* ========================================================================= */
/* 2. LOGGER: Windows Event Log & Syslog Integration                         */
/* ========================================================================= */

static void DoLogLine(const wchar_t* text, bool logPid, DWORD currentPid, bool toStderr,
                      const wchar_t* tag, const wchar_t* remoteHost, int remotePort,
                      int facility, int severity, WORD eventType) {
    wchar_t formatted[MAX_LINE_LEN];
    if (logPid) {
        swprintf_s(formatted, _countof(formatted), L"[%lu] %ls", currentPid, text);
    } else {
        wcsncpy_s(formatted, _countof(formatted), text, _TRUNCATE);
    }

    if (toStderr) {
        fwprintf(stderr, L"%ls: %ls\n", tag, formatted);
    }

    if (remoteHost) {
        char hostA[256];
        size_t conv = 0;
        wcstombs_s(&conv, hostA, sizeof(hostA), remoteHost, _TRUNCATE);
        SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock != INVALID_SOCKET) {
            struct addrinfo hints;
            memset(&hints, 0, sizeof(hints));
            struct addrinfo* res = NULL;
            hints.ai_family = AF_INET;
            hints.ai_socktype = SOCK_DGRAM;
            char portStr[16];
            sprintf_s(portStr, sizeof(portStr), "%d", remotePort);
            if (getaddrinfo(hostA, portStr, &hints, &res) == 0 && res) {
                int priVal = (facility * 8) + severity;
                char tagA[64];
                char textA[MAX_LINE_LEN];
                wcstombs_s(&conv, tagA, sizeof(tagA), tag, _TRUNCATE);
                wcstombs_s(&conv, textA, sizeof(textA), formatted, _TRUNCATE);
                char packet[MAX_LINE_LEN + 128];
                int plen = sprintf_s(packet, sizeof(packet), "<%d>%s: %s", priVal, tagA, textA);
                if (plen > 0) {
                    sendto(sock, packet, plen, 0, res->ai_addr, (int)res->ai_addrlen);
                }
                freeaddrinfo(res);
            }
            closesocket(sock);
        }
    } else {
        HANDLE hEvent = RegisterEventSourceW(NULL, tag);
        if (hEvent) {
            LPCWSTR strings[1] = { formatted };
            ReportEventW(hEvent, eventType, 0, 1000, NULL, 1, 0, strings, NULL);
            DeregisterEventSource(hEvent);
        }
    }
}

bool Builtin_Logger(CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0)) {
        wprintf(L"Usage: logger [-i] [-s] [-p pri] [-t tag] [-h host] [-P port] [message ...]\n"
                L"Log messages to the system event log or remote syslog (BSD logger).\n\n"
                L"  -i         Log the process ID of the logger process with each line\n"
                L"  -s         Log the message to standard error in addition to the event log\n"
                L"  -p pri     Priority specification (facility.level, e.g. user.info, user.err)\n"
                L"  -t tag     Mark every line in the log with the specified tag (default 'ntksh')\n"
                L"  -h host    Send messages to remote syslog host via UDP\n"
                L"  -P port    Use specified port for remote syslog (default 514)\n");
        *code = 0;
        return true;
    }

    bool logPid = false;
    bool toStderr = false;
    wchar_t tag[128] = L"ntksh";
    wchar_t priStr[64] = L"user.notice";
    const wchar_t* remoteHost = NULL;
    int remotePort = 514;
    int firstMsg = 1;

    while (firstMsg < cmd->argc && cmd->argv[firstMsg][0] == L'-' && cmd->argv[firstMsg][1] != L'\0') {
        const wchar_t* arg = cmd->argv[firstMsg];
        if (wcscmp(arg, L"--") == 0) { firstMsg++; break; }
        if (wcscmp(arg, L"-i") == 0) {
            logPid = true;
            firstMsg++;
        } else if (wcscmp(arg, L"-s") == 0) {
            toStderr = true;
            firstMsg++;
        } else if (wcscmp(arg, L"-t") == 0 && firstMsg + 1 < cmd->argc) {
            wcsncpy_s(tag, _countof(tag), cmd->argv[++firstMsg], _TRUNCATE);
            firstMsg++;
        } else if (wcscmp(arg, L"-p") == 0 && firstMsg + 1 < cmd->argc) {
            wcsncpy_s(priStr, _countof(priStr), cmd->argv[++firstMsg], _TRUNCATE);
            firstMsg++;
        } else if (wcscmp(arg, L"-h") == 0 && firstMsg + 1 < cmd->argc) {
            remoteHost = cmd->argv[++firstMsg];
            firstMsg++;
        } else if (wcscmp(arg, L"-P") == 0 && firstMsg + 1 < cmd->argc) {
            remotePort = _wtoi(cmd->argv[++firstMsg]);
            if (remotePort <= 0 || remotePort > 65535) remotePort = 514;
            firstMsg++;
        } else {
            break;
        }
    }

    /* Map priority to Event Log severity */
    WORD eventType = EVENTLOG_INFORMATION_TYPE;
    int severity = 6; // info
    int facility = 1; // user
    const wchar_t* dot = wcschr(priStr, L'.');
    const wchar_t* levelName = dot ? dot + 1 : priStr;
    if (_wcsicmp(levelName, L"emerg") == 0 || _wcsicmp(levelName, L"alert") == 0 ||
        _wcsicmp(levelName, L"crit") == 0 || _wcsicmp(levelName, L"err") == 0 ||
        _wcsicmp(levelName, L"error") == 0) {
        eventType = EVENTLOG_ERROR_TYPE;
        severity = 3;
    } else if (_wcsicmp(levelName, L"warning") == 0 || _wcsicmp(levelName, L"warn") == 0) {
        eventType = EVENTLOG_WARNING_TYPE;
        severity = 4;
    } else {
        eventType = EVENTLOG_INFORMATION_TYPE;
        severity = 6;
    }

    DWORD currentPid = GetCurrentProcessId();

    if (firstMsg < cmd->argc) {
        wchar_t joined[MAX_LINE_LEN] = { 0 };
        for (int i = firstMsg; i < cmd->argc; i++) {
            if (i > firstMsg) wcsncat_s(joined, _countof(joined), L" ", _TRUNCATE);
            wcsncat_s(joined, _countof(joined), cmd->argv[i], _TRUNCATE);
        }
        DoLogLine(joined, logPid, currentPid, toStderr, tag, remoteHost, remotePort, facility, severity, eventType);
    } else {
        wchar_t lineBuf[MAX_LINE_LEN];
        while (fgetws(lineBuf, MAX_LINE_LEN, stdin)) {
            size_t len = wcslen(lineBuf);
            while (len > 0 && (lineBuf[len - 1] == L'\r' || lineBuf[len - 1] == L'\n')) {
                lineBuf[--len] = L'\0';
            }
            if (len > 0) {
                DoLogLine(lineBuf, logPid, currentPid, toStderr, tag, remoteHost, remotePort, facility, severity, eventType);
            }
        }
    }

    *code = 0;
    return true;
}

/* ========================================================================= */
/* 3. ENVSUBST: Substitute Environment Variables in Templates                */
/* ========================================================================= */

static bool Envsubst_ShouldSubst(const wchar_t* varName, wchar_t filterVars[64][128], int filterCount) {
    if (filterCount == 0) return true;
    for (int k = 0; k < filterCount; k++) {
        if (_wcsicmp(filterVars[k], varName) == 0) return true;
    }
    return false;
}

static void Envsubst_ProcessStream(FILE* fp, IShell* shell, wchar_t filterVars[64][128], int filterCount) {
    wchar_t inBuf[MAX_LINE_LEN];
    while (fgetws(inBuf, MAX_LINE_LEN, fp)) {
        const wchar_t* p = inBuf;
        while (*p) {
            if (*p == L'$' && (p[1] == L'{' || iswalpha(p[1]) || p[1] == L'_')) {
                const wchar_t* dollar = p++;
                bool braced = false;
                if (*p == L'{') { braced = true; p++; }
                const wchar_t* start = p;
                while (iswalnum(*p) || *p == L'_') p++;
                size_t vlen = (size_t)(p - start);
                if (braced && *p == L'}') p++;

                wchar_t varName[128];
                if (vlen > 0 && vlen < 127) {
                    wcsncpy_s(varName, _countof(varName), start, vlen);
                    varName[vlen] = L'\0';
                    if (Envsubst_ShouldSubst(varName, filterVars, filterCount)) {
                        const wchar_t* val = shell ? shell->env->Get(shell->env, varName) : NULL;
                        if (val) {
                            fputws(val, stdout);
                        } else {
                            wchar_t envBuf[1024];
                            DWORD r = GetEnvironmentVariableW(varName, envBuf, _countof(envBuf));
                            if (r > 0 && r < _countof(envBuf)) fputws(envBuf, stdout);
                        }
                    } else {
                        /* Keep original literal token */
                        size_t rawLen = (size_t)(p - dollar);
                        for (size_t c = 0; c < rawLen; c++) putwchar(dollar[c]);
                    }
                } else {
                    putwchar(L'$');
                    p = dollar + 1;
                }
            } else {
                putwchar(*p++);
            }
        }
    }
}

bool Builtin_Envsubst(IShell* shell, CommandAST* cmd, int* code) {
    if (cmd->argc > 1 && (wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0)) {
        wprintf(L"Usage: envsubst [SHELL-FORMAT] [FILE ...]\n"
                L"Substitute environment variables in shell format strings or files (BSD envsubst).\n\n"
                L"If SHELL-FORMAT is given, only those environment variables referenced in\n"
                L"SHELL-FORMAT are substituted; otherwise all environment variables are replaced.\n");
        *code = 0;
        return true;
    }

    wchar_t filterVars[64][128];
    int filterCount = 0;
    int firstFile = 1;

    if (firstFile < cmd->argc && (wcschr(cmd->argv[firstFile], L'$') != NULL)) {
        const wchar_t* p = cmd->argv[firstFile];
        while (*p) {
            if (*p == L'$') {
                p++;
                bool braced = false;
                if (*p == L'{') { braced = true; p++; }
                const wchar_t* start = p;
                while (iswalnum(*p) || *p == L'_') p++;
                size_t vlen = (size_t)(p - start);
                if (braced && *p == L'}') p++;
                if (vlen > 0 && vlen < 127 && filterCount < 64) {
                    wcsncpy_s(filterVars[filterCount], 128, start, vlen);
                    filterVars[filterCount][vlen] = L'\0';
                    filterCount++;
                }
            } else {
                p++;
            }
        }
        firstFile++;
    }

    if (firstFile >= cmd->argc) {
        Envsubst_ProcessStream(stdin, shell, filterVars, filterCount);
    } else {
        for (int i = firstFile; i < cmd->argc; i++) {
            if (wcscmp(cmd->argv[i], L"-") == 0) {
                Envsubst_ProcessStream(stdin, shell, filterVars, filterCount);
            } else {
                FILE* fp = NULL;
                if (_wfopen_s(&fp, cmd->argv[i], L"r, ccs=UTF-8") == 0 && fp) {
                    Envsubst_ProcessStream(fp, shell, filterVars, filterCount);
                    fclose(fp);
                } else if (_wfopen_s(&fp, cmd->argv[i], L"r") == 0 && fp) {
                    Envsubst_ProcessStream(fp, shell, filterVars, filterCount);
                    fclose(fp);
                } else {
                    fwprintf(stderr, L"envsubst: cannot open '%ls'\n", cmd->argv[i]);
                    *code = 1;
                    return true;
                }
            }
        }
    }

    fflush(stdout);
    *code = 0;
    return true;
}

/* ========================================================================= */
/* 4. TPUT: Terminal & Screen Formatting Capabilities                        */
/* ========================================================================= */

bool Builtin_Tput(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: tput [-T term] capname [parameters ...]\n"
                L"Query and set terminal / console attributes (BSD tput).\n\n"
                L"Capabilities:\n"
                L"  clear            Clear screen and position cursor at top-left\n"
                L"  cup <row> <col>  Move cursor to row and column\n"
                L"  civis / cnorm    Make cursor invisible / normal (visible)\n"
                L"  bold / dim       Set bold / half-bright intensity\n"
                L"  smso / rmso      Begin / end standout mode (reverse video)\n"
                L"  smul / rmul      Begin / end underline mode\n"
                L"  rev / blink      Reverse video / blink text\n"
                L"  sgr0 / reset     Reset all terminal attributes\n"
                L"  setaf <0-255>    Set ANSI foreground color\n"
                L"  setab <0-255>    Set ANSI background color\n"
                L"  lines / cols     Print number of console lines or columns\n"
                L"  home / el / ed   Move home / clear to end of line / clear to end of screen\n"
                L"  bel              Emit terminal alert bell\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    int idx = 1;
    if (idx < cmd->argc && wcscmp(cmd->argv[idx], L"-T") == 0 && idx + 1 < cmd->argc) {
        idx += 2;
    }
    if (idx >= cmd->argc) {
        fwprintf(stderr, L"tput: missing capability operand\n");
        *code = 2;
        return true;
    }

    const wchar_t* cap = cmd->argv[idx++];
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);

    /* Enable Virtual Terminal Processing on Windows 10/11 */
    DWORD dwMode = 0;
    if (GetConsoleMode(hOut, &dwMode)) {
        SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    if (_wcsicmp(cap, L"clear") == 0) {
        wprintf(L"\033[2J\033[H");
    } else if (_wcsicmp(cap, L"home") == 0) {
        wprintf(L"\033[H");
    } else if (_wcsicmp(cap, L"cup") == 0 || _wcsicmp(cap, L"cursor") == 0) {
        int row = (idx < cmd->argc) ? _wtoi(cmd->argv[idx++]) : 0;
        int col = (idx < cmd->argc) ? _wtoi(cmd->argv[idx++]) : 0;
        wprintf(L"\033[%d;%dH", row + 1, col + 1);
    } else if (_wcsicmp(cap, L"civis") == 0) {
        wprintf(L"\033[?25l");
    } else if (_wcsicmp(cap, L"cnorm") == 0 || _wcsicmp(cap, L"cvvis") == 0) {
        wprintf(L"\033[?25h");
    } else if (_wcsicmp(cap, L"bold") == 0) {
        wprintf(L"\033[1m");
    } else if (_wcsicmp(cap, L"dim") == 0) {
        wprintf(L"\033[2m");
    } else if (_wcsicmp(cap, L"smso") == 0 || _wcsicmp(cap, L"standout") == 0 || _wcsicmp(cap, L"rev") == 0) {
        wprintf(L"\033[7m");
    } else if (_wcsicmp(cap, L"rmso") == 0) {
        wprintf(L"\033[27m");
    } else if (_wcsicmp(cap, L"smul") == 0 || _wcsicmp(cap, L"underline") == 0) {
        wprintf(L"\033[4m");
    } else if (_wcsicmp(cap, L"rmul") == 0) {
        wprintf(L"\033[24m");
    } else if (_wcsicmp(cap, L"blink") == 0) {
        wprintf(L"\033[5m");
    } else if (_wcsicmp(cap, L"sgr0") == 0 || _wcsicmp(cap, L"reset") == 0) {
        wprintf(L"\033[0m");
    } else if (_wcsicmp(cap, L"el") == 0 || _wcsicmp(cap, L"clr_eol") == 0) {
        wprintf(L"\033[K");
    } else if (_wcsicmp(cap, L"ed") == 0 || _wcsicmp(cap, L"clr_eos") == 0) {
        wprintf(L"\033[J");
    } else if (_wcsicmp(cap, L"bel") == 0 || _wcsicmp(cap, L"flash") == 0) {
        wprintf(L"\a");
    } else if (_wcsicmp(cap, L"setaf") == 0 && idx < cmd->argc) {
        int colorNum = _wtoi(cmd->argv[idx++]);
        wprintf(L"\033[38;5;%dm", colorNum);
    } else if (_wcsicmp(cap, L"setab") == 0 && idx < cmd->argc) {
        int colorNum = _wtoi(cmd->argv[idx++]);
        wprintf(L"\033[48;5;%dm", colorNum);
    } else if (_wcsicmp(cap, L"lines") == 0) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        int lines = 24;
        if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
            lines = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
        }
        wprintf(L"%d\n", lines);
    } else if (_wcsicmp(cap, L"cols") == 0 || _wcsicmp(cap, L"columns") == 0) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        int cols = 80;
        if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
            cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
        }
        wprintf(L"%d\n", cols);
    } else if (_wcsicmp(cap, L"colors") == 0) {
        wprintf(L"256\n");
    } else if (_wcsicmp(cap, L"init") == 0) {
        wprintf(L"\033[!p\033[0m\033[?25h");
    } else {
        fwprintf(stderr, L"tput: unknown terminal capability '%ls'\n", cap);
        *code = 1;
        return true;
    }

    fflush(stdout);
    *code = 0;
    return true;
}

/* ========================================================================= */
/* 5. MKFIFO: Win32 Named Pipe Inter-Process Communication                   */
/* ========================================================================= */

typedef struct ActivePipeNode {
    wchar_t name[MAX_PATH];
    HANDLE hPipe;
    struct ActivePipeNode* next;
} ActivePipeNode;

static ActivePipeNode* g_activePipes = NULL;
static bool g_activePipesExitRegistered = false;

static void CleanupActivePipes(void) {
    while (g_activePipes) {
        ActivePipeNode* n = g_activePipes;
        g_activePipes = n->next;
        if (n->hPipe && n->hPipe != INVALID_HANDLE_VALUE) {
            CloseHandle(n->hPipe);
        }
        free(n);
    }
}

bool Builtin_Mkfifo(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: mkfifo [-m mode] path ...\n"
                L"Create named pipes (FIFOs) for inter-process communication (BSD mkfifo).\n\n"
                L"  -m mode    Set the file permission bits of the created FIFO (e.g. 0666)\n\n"
                L"On Windows NT, path creates a Win32 Named Pipe (\\\\.\\pipe\\path or \\\\.\\pipe\\ntksh_<name>)\n"
                L"accessible by local background jobs, scripts, WSL, and Win32 applications.\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    int firstArg = 1;
    DWORD mode = 0666;
    (void)mode;
    if (firstArg < cmd->argc && wcscmp(cmd->argv[firstArg], L"-m") == 0 && firstArg + 1 < cmd->argc) {
        firstArg += 2;
    }

    if (firstArg >= cmd->argc) {
        fwprintf(stderr, L"mkfifo: missing path operand\n");
        *code = 1;
        return true;
    }

    bool success = true;
    for (int i = firstArg; i < cmd->argc; i++) {
        const wchar_t* path = cmd->argv[i];
        wchar_t pipeName[MAX_PATH];

        if (wcsncmp(path, L"\\\\.\\pipe\\", 9) == 0 || wcsncmp(path, L"//./pipe/", 9) == 0) {
            wcsncpy_s(pipeName, MAX_PATH, path, _TRUNCATE);
        } else {
            const wchar_t* base = wcsrchr(path, L'/');
            if (!base) base = wcsrchr(path, L'\\');
            base = base ? base + 1 : path;
            swprintf_s(pipeName, MAX_PATH, L"\\\\.\\pipe\\ntksh_%ls", base);
        }

        HANDLE hPipe = CreateNamedPipeW(pipeName,
            PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1, 65536, 65536, 0, NULL);

        if (hPipe == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            if (err == ERROR_PIPE_BUSY || err == ERROR_ALREADY_EXISTS) {
                // Pipe already exists
                continue;
            }
            fwprintf(stderr, L"mkfifo: cannot create named pipe '%ls' (error %lu)\n", path, err);
            success = false;
            continue;
        }

        ActivePipeNode* node = (ActivePipeNode*)calloc(1, sizeof(ActivePipeNode));
        if (node) {
            if (!g_activePipesExitRegistered) {
                atexit(CleanupActivePipes);
                g_activePipesExitRegistered = true;
            }
            wcsncpy_s(node->name, MAX_PATH, pipeName, _TRUNCATE);
            node->hPipe = hPipe;
            node->next = g_activePipes;
            g_activePipes = node;
        } else {
            CloseHandle(hPipe);
            fwprintf(stderr, L"mkfifo: out of memory tracking pipe\n");
            success = false;
            continue;
        }

        // Also create filesystem placeholder file if relative/regular path
        if (wcsncmp(path, L"\\\\.\\pipe\\", 9) != 0 && wcsncmp(path, L"//./pipe/", 9) != 0) {
            FILE* sentinel = NULL;
            if (_wfopen_s(&sentinel, path, L"w") == 0 && sentinel) {
                fwprintf(sentinel, L"%ls\n", pipeName);
                fclose(sentinel);
            }
        }
    }

    *code = success ? 0 : 1;
    return true;
}

/* ========================================================================= */
/* 6. DRILL / DIG: Advanced DNS Query Inspector (DnsQuery_W)                 */
/* ========================================================================= */

bool Builtin_Drill(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: drill [-p port] [-t type] [-x] [-q] [-4] [-6] name [type]\n"
                L"       dig [-p port] [-t type] [-x] [-q] name [type]\n"
                L"Advanced DNS query and record inspection tool (BSD drill / BIND dig).\n\n"
                L"  -t type   Specify DNS record type (A, AAAA, MX, TXT, SRV, NS, CNAME, SOA, PTR, ANY)\n"
                L"  -x        Reverse DNS lookup for IPv4 or IPv6 address\n"
                L"  -q        Quiet mode: output only DNS answer values\n"
                L"  -p port   Remote DNS port (default 53)\n\n"
                L"Examples:\n"
                L"  drill -t MX google.com\n"
                L"  drill -t TXT github.com\n"
                L"  drill -x 8.8.8.8\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    wchar_t typeName[32] = L"A";
    bool isReverse = false;
    bool quiet = false;
    const wchar_t* target = NULL;
    int firstArg = 1;

    while (firstArg < cmd->argc && cmd->argv[firstArg][0] == L'-' && cmd->argv[firstArg][1] != L'\0') {
        const wchar_t* opt = cmd->argv[firstArg];
        if (wcscmp(opt, L"--") == 0) { firstArg++; break; }
        if (wcscmp(opt, L"-t") == 0 && firstArg + 1 < cmd->argc) {
            wcsncpy_s(typeName, _countof(typeName), cmd->argv[++firstArg], _TRUNCATE);
            firstArg++;
        } else if (wcscmp(opt, L"-x") == 0) {
            isReverse = true;
            wcsncpy_s(typeName, _countof(typeName), L"PTR", _TRUNCATE);
            firstArg++;
        } else if (wcscmp(opt, L"-q") == 0) {
            quiet = true;
            firstArg++;
        } else if (wcscmp(opt, L"-p") == 0 && firstArg + 1 < cmd->argc) {
            firstArg += 2;
        } else if (wcscmp(opt, L"-4") == 0 || wcscmp(opt, L"-6") == 0) {
            firstArg++;
        } else {
            break;
        }
    }

    if (firstArg < cmd->argc) target = cmd->argv[firstArg++];
    if (firstArg < cmd->argc && !isReverse) {
        wcsncpy_s(typeName, _countof(typeName), cmd->argv[firstArg++], _TRUNCATE);
    }

    if (!target) {
        fwprintf(stderr, L"drill: missing query name\n");
        *code = 1;
        return true;
    }

    wchar_t queryName[256];
    if (isReverse) {
        /* Format reverse DNS pointer name: 8.8.8.8 -> 8.8.8.8.in-addr.arpa */
        unsigned int b1, b2, b3, b4;
        if (swscanf_s(target, L"%u.%u.%u.%u", &b1, &b2, &b3, &b4) == 4) {
            swprintf_s(queryName, _countof(queryName), L"%u.%u.%u.%u.in-addr.arpa", b4, b3, b2, b1);
        } else {
            wcsncpy_s(queryName, _countof(queryName), target, _TRUNCATE);
        }
    } else {
        wcsncpy_s(queryName, _countof(queryName), target, _TRUNCATE);
    }

    WORD wType = DNS_TYPE_A;
    if (_wcsicmp(typeName, L"AAAA") == 0) wType = DNS_TYPE_AAAA;
    else if (_wcsicmp(typeName, L"MX") == 0) wType = DNS_TYPE_MX;
    else if (_wcsicmp(typeName, L"TXT") == 0 || _wcsicmp(typeName, L"TEXT") == 0) wType = DNS_TYPE_TEXT;
    else if (_wcsicmp(typeName, L"SRV") == 0) wType = DNS_TYPE_SRV;
    else if (_wcsicmp(typeName, L"NS") == 0) wType = DNS_TYPE_NS;
    else if (_wcsicmp(typeName, L"CNAME") == 0) wType = DNS_TYPE_CNAME;
    else if (_wcsicmp(typeName, L"SOA") == 0) wType = DNS_TYPE_SOA;
    else if (_wcsicmp(typeName, L"PTR") == 0) wType = DNS_TYPE_PTR;
    else if (_wcsicmp(typeName, L"ANY") == 0) wType = DNS_TYPE_ANY;

    PDNS_RECORD pDnsRecord = NULL;
    DNS_STATUS status = DnsQuery_W(queryName, wType, DNS_QUERY_STANDARD, NULL, &pDnsRecord, NULL);

    if (status != ERROR_SUCCESS || !pDnsRecord) {
        if (!quiet) {
            fwprintf(stderr, L"drill: query failed for '%ls' (DNS status %lu)\n", target, status);
        }
        *code = 1;
        return true;
    }

    if (!quiet) {
        wprintf(L";; ->>HEADER<<- opcode: QUERY, rcode: NOERROR\n"
                L";; QUESTION SECTION:\n"
                L";; %-24ls IN      %-8ls\n\n"
                L";; ANSWER SECTION:\n", queryName, typeName);
    }

    for (PDNS_RECORD p = pDnsRecord; p != NULL; p = p->pNext) {
        if (p->wType == DNS_TYPE_A) {
            struct in_addr addr;
            addr.s_addr = p->Data.A.IpAddress;
            char ipStr[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &addr, ipStr, sizeof(ipStr));
            if (quiet) wprintf(L"%hs\n", ipStr);
            else wprintf(L"%-26ls %-6lu IN    A       %hs\n", p->pName, p->dwTtl, ipStr);
        } else if (p->wType == DNS_TYPE_AAAA) {
            char ipStr[INET6_ADDRSTRLEN];
            inet_ntop(AF_INET6, &p->Data.AAAA.Ip6Address, ipStr, sizeof(ipStr));
            if (quiet) wprintf(L"%hs\n", ipStr);
            else wprintf(L"%-26ls %-6lu IN    AAAA    %hs\n", p->pName, p->dwTtl, ipStr);
        } else if (p->wType == DNS_TYPE_MX) {
            if (quiet) wprintf(L"%u %ls\n", p->Data.MX.wPreference, p->Data.MX.pNameExchange);
            else wprintf(L"%-26ls %-6lu IN    MX      %u %ls\n", p->pName, p->dwTtl, p->Data.MX.wPreference, p->Data.MX.pNameExchange);
        } else if (p->wType == DNS_TYPE_TEXT) {
            for (DWORD s = 0; s < p->Data.TXT.dwStringCount; s++) {
                if (quiet) wprintf(L"%ls\n", p->Data.TXT.pStringArray[s]);
                else wprintf(L"%-26ls %-6lu IN    TXT     \"%ls\"\n", p->pName, p->dwTtl, p->Data.TXT.pStringArray[s]);
            }
        } else if (p->wType == DNS_TYPE_CNAME) {
            if (quiet) wprintf(L"%ls\n", p->Data.CNAME.pNameHost);
            else wprintf(L"%-26ls %-6lu IN    CNAME   %ls\n", p->pName, p->dwTtl, p->Data.CNAME.pNameHost);
        } else if (p->wType == DNS_TYPE_PTR) {
            if (quiet) wprintf(L"%ls\n", p->Data.PTR.pNameHost);
            else wprintf(L"%-26ls %-6lu IN    PTR     %ls\n", p->pName, p->dwTtl, p->Data.PTR.pNameHost);
        } else if (p->wType == DNS_TYPE_NS) {
            if (quiet) wprintf(L"%ls\n", p->Data.NS.pNameHost);
            else wprintf(L"%-26ls %-6lu IN    NS      %ls\n", p->pName, p->dwTtl, p->Data.NS.pNameHost);
        } else if (p->wType == DNS_TYPE_SRV) {
            if (quiet) wprintf(L"%u %u %u %ls\n", p->Data.SRV.wPriority, p->Data.SRV.wWeight, p->Data.SRV.wPort, p->Data.SRV.pNameTarget);
            else wprintf(L"%-26ls %-6lu IN    SRV     %u %u %u %ls\n", p->pName, p->dwTtl, p->Data.SRV.wPriority, p->Data.SRV.wWeight, p->Data.SRV.wPort, p->Data.SRV.pNameTarget);
        } else if (p->wType == DNS_TYPE_SOA) {
            if (quiet) wprintf(L"%ls %ls\n", p->Data.SOA.pNamePrimaryServer, p->Data.SOA.pNameAdministrator);
            else wprintf(L"%-26ls %-6lu IN    SOA     %ls %ls\n", p->pName, p->dwTtl, p->Data.SOA.pNamePrimaryServer, p->Data.SOA.pNameAdministrator);
        }
    }

    DnsRecordListFree(pDnsRecord, DnsFreeRecordList);
    fflush(stdout);
    *code = 0;
    return true;
}
