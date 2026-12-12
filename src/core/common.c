#include <ksh/common.h>
#include <ksh/ast.h>
#include <ksh/ksh.h>
#include <ksh/builtins.h>
#include <ksh/help.h>

/* ========================================================================= */
/* KshArena: Region / Arena Memory Management                                */
/* ========================================================================= */

KshArena* KshArena_Create(size_t default_block_size) {
    KshArena* arena = (KshArena*)malloc(sizeof(KshArena));
    if (!arena) return NULL;
    arena->default_block_size = default_block_size >= 1024 ? default_block_size : 65536;
    arena->blocks = NULL;
    return arena;
}

void* KshArena_Alloc(KshArena* arena, size_t size) {
    if (!arena || size == 0) return NULL;
    if (size > SIZE_MAX - 15 - sizeof(KshArenaBlock)) return NULL;
    /* Align to 16 bytes for 64-bit alignment */
    size_t aligned = (size + 15) & ~((size_t)15);

    KshArenaBlock* b = arena->blocks;
    if (b && b->used + aligned <= b->capacity) {
        void* ptr = (void*)(((char*)(b + 1)) + b->used);
        b->used += aligned;
        return ptr;
    }

    size_t block_cap = arena->default_block_size;
    if (aligned > block_cap) {
        block_cap = aligned;
    }
    KshArenaBlock* new_block = (KshArenaBlock*)malloc(sizeof(KshArenaBlock) + block_cap);
    if (!new_block) return NULL;
    new_block->capacity = block_cap;
    new_block->used = aligned;
    new_block->next = arena->blocks;
    arena->blocks = new_block;

    return (void*)(new_block + 1);
}

void* KshArena_Calloc(KshArena* arena, size_t count, size_t elem_size) {
    if (count == 0 || elem_size == 0) return NULL;
    if (count > SIZE_MAX / elem_size) return NULL;
    size_t total = count * elem_size;
    void* ptr = KshArena_Alloc(arena, total);
    if (ptr) memset(ptr, 0, total);
    return ptr;
}

wchar_t* KshArena_StrDup(KshArena* arena, const wchar_t* src) {
    if (!arena || !src) return NULL;
    size_t len = wcslen(src);
    wchar_t* dest = (wchar_t*)KshArena_Alloc(arena, (len + 1) * sizeof(wchar_t));
    if (dest) {
        memcpy(dest, src, (len + 1) * sizeof(wchar_t));
    }
    return dest;
}

wchar_t* KshArena_StrNDup(KshArena* arena, const wchar_t* src, size_t len) {
    if (!arena || !src) return NULL;
    wchar_t* dest = (wchar_t*)KshArena_Alloc(arena, (len + 1) * sizeof(wchar_t));
    if (dest) {
        memcpy(dest, src, len * sizeof(wchar_t));
        dest[len] = L'\0';
    }
    return dest;
}

void KshArena_Reset(KshArena* arena) {
    if (!arena) return;
    for (KshArenaBlock* b = arena->blocks; b; b = b->next) {
        b->used = 0;
    }
}

void KshArena_Destroy(KshArena* arena) {
    if (!arena) return;
    KshArenaBlock* b = arena->blocks;
    while (b) {
        KshArenaBlock* next = b->next;
        free(b);
        b = next;
    }
    free(arena);
}

/* ========================================================================= */
/* KshStream: Fast Sfio-Style Stream Buffer Engine                          */
/* ========================================================================= */

KshStreamBuffer* KshStream_OpenMemory(size_t initial_cap) {
    KshStreamBuffer* s = (KshStreamBuffer*)calloc(1, sizeof(KshStreamBuffer));
    if (!s) return NULL;
    s->capacity = initial_cap >= 256 ? initial_cap : 1024;
    s->buffer = (char*)malloc(s->capacity);
    if (!s->buffer) { free(s); return NULL; }
    s->is_memory = true;
    s->hFile = INVALID_HANDLE_VALUE;
    return s;
}

size_t KshStream_Write(KshStreamBuffer* stream, const void* data, size_t bytes) {
    if (!stream || !data || bytes == 0) return 0;
    if (bytes > SIZE_MAX - stream->pos) return 0;
    if (stream->pos + bytes > stream->capacity) {
        if (stream->capacity > (SIZE_MAX - bytes) / 2) return 0;
        size_t new_cap = (stream->capacity * 2) + bytes;
        char* new_buf = (char*)realloc(stream->buffer, new_cap);
        if (!new_buf) return 0;
        stream->buffer = new_buf;
        stream->capacity = new_cap;
    }
    memcpy(stream->buffer + stream->pos, data, bytes);
    stream->pos += bytes;
    if (stream->pos > stream->size) stream->size = stream->pos;
    return bytes;
}

size_t KshStream_Read(KshStreamBuffer* stream, void* out_data, size_t bytes) {
    if (!stream || !out_data || bytes == 0 || stream->pos >= stream->size) return 0;
    size_t avail = stream->size - stream->pos;
    size_t to_read = bytes < avail ? bytes : avail;
    memcpy(out_data, stream->buffer + stream->pos, to_read);
    stream->pos += to_read;
    return to_read;
}

void KshStream_Close(KshStreamBuffer* stream) {
    if (!stream) return;
    if (stream->buffer) free(stream->buffer);
    if (stream->hFile != INVALID_HANDLE_VALUE) CloseHandle(stream->hFile);
    free(stream);
}

/* ========================================================================= */
/* Long Path (Extended NT Path > MAX_PATH) Support                           */
/* ========================================================================= */

bool Ksh_IsExtendedPath(const wchar_t* path) {
    if (!path) return false;
    return (wcsncmp(path, L"\\\\?\\", 4) == 0 || wcsncmp(path, L"\\\\.\\", 4) == 0);
}

bool Ksh_IsVirtualPath(const wchar_t* path) {
    if (!path || !*path) return false;
    if (_wcsicmp(path, L"/dev/zero") == 0 ||
        _wcsicmp(path, L"/dev/urandom") == 0 ||
        _wcsicmp(path, L"/dev/random") == 0 ||
        _wcsicmp(path, L"/dev/full") == 0 ||
        _wcsicmp(path, L"/dev/stdin") == 0 ||
        _wcsicmp(path, L"/dev/stdout") == 0 ||
        _wcsicmp(path, L"/dev/stderr") == 0 ||
        _wcsicmp(path, L"/proc/cpuinfo") == 0 ||
        _wcsicmp(path, L"/proc/meminfo") == 0 ||
        _wcsicmp(path, L"/proc/uptime") == 0) {
        return true;
    }
    if (_wcsnicmp(path, L"/dev/fd/", 8) == 0 && iswdigit(path[8])) return true;
    if (_wcsnicmp(path, L"/proc/self/fd/", 14) == 0 && iswdigit(path[14])) return true;
    return false;
}

typedef struct VirtualFeederArgs {
    HANDLE hWrite;
    bool isRandom;
} VirtualFeederArgs;

static DWORD WINAPI VirtualStreamFeederThread(LPVOID param) {
    VirtualFeederArgs* args = (VirtualFeederArgs*)param;
    if (!args) return 0;
    HANDLE hWrite = args->hWrite;
    bool isRandom = args->isRandom;
    free(args);

    BYTE buf[4096];
    HCRYPTPROV hProv = 0;
    if (isRandom) {
        if (!CryptAcquireContextW(&hProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) {
            hProv = 0;
        }
    } else {
        memset(buf, 0, sizeof(buf));
    }

    DWORD written = 0;
    for (;;) {
        if (isRandom) {
            if (!hProv || !CryptGenRandom(hProv, sizeof(buf), buf)) {
                ULONGLONG seed = GetTickCount64() ^ (ULONGLONG)GetCurrentThreadId();
                for (size_t i = 0; i < sizeof(buf); i++) {
                    seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
                    buf[i] = (BYTE)(seed >> 56);
                }
            }
        }
        if (!WriteFile(hWrite, buf, sizeof(buf), &written, NULL) || written == 0) {
            break;
        }
    }
    if (hProv) CryptReleaseContext(hProv, 0);
    CloseHandle(hWrite);
    return 0;
}

static int OpenPipeFromText(const char* text, size_t len, int flags) {
    HANDLE hRead = NULL, hWrite = NULL;
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    if (!CreatePipe(&hRead, &hWrite, &sa, (DWORD)(len + 64))) return -1;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);
    if (len > 0) {
        DWORD written = 0;
        WriteFile(hWrite, text, (DWORD)len, &written, NULL);
    }
    CloseHandle(hWrite);
    int fd = _open_osfhandle((intptr_t)hRead, _O_RDONLY | ((flags & _O_TEXT) ? _O_TEXT : _O_BINARY));
    if (fd < 0) CloseHandle(hRead);
    return fd;
}

int Ksh_OpenVirtualFd(const wchar_t* path, int flags) {
    if (!path) return -1;
    if (_wcsicmp(path, L"/dev/full") == 0) {
        if (flags & (_O_WRONLY | _O_RDWR)) {
            errno = ENOSPC;
            SetLastError(ERROR_DISK_FULL);
            return -1;
        }
        path = L"/dev/zero";
    }
    if (_wcsicmp(path, L"/dev/zero") == 0 ||
        _wcsicmp(path, L"/dev/urandom") == 0 ||
        _wcsicmp(path, L"/dev/random") == 0) {
        if (flags & (_O_WRONLY | _O_RDWR)) {
            /* Writing to /dev/zero or /dev/urandom succeeds by discarding like NUL */
            int fd = -1;
            if (_wsopen_s(&fd, L"NUL", flags, _SH_DENYNO, 0666) == 0) return fd;
            return -1;
        }
        HANDLE hRead = NULL, hWrite = NULL;
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        if (!CreatePipe(&hRead, &hWrite, &sa, 16384)) return -1;
        SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);
        VirtualFeederArgs* args = (VirtualFeederArgs*)malloc(sizeof(VirtualFeederArgs));
        if (!args) { CloseHandle(hRead); CloseHandle(hWrite); return -1; }
        args->hWrite = hWrite;
        args->isRandom = (_wcsicmp(path, L"/dev/zero") != 0);
        HANDLE hThread = CreateThread(NULL, 0, VirtualStreamFeederThread, args, 0, NULL);
        if (!hThread) {
            free(args);
            CloseHandle(hRead);
            CloseHandle(hWrite);
            return -1;
        }
        CloseHandle(hThread);
        int fd = _open_osfhandle((intptr_t)hRead, _O_RDONLY | _O_BINARY);
        if (fd < 0) CloseHandle(hRead);
        return fd;
    }

    int targetFd = -1;
    if (_wcsicmp(path, L"/dev/stdin") == 0) targetFd = 0;
    else if (_wcsicmp(path, L"/dev/stdout") == 0) targetFd = 1;
    else if (_wcsicmp(path, L"/dev/stderr") == 0) targetFd = 2;
    else if (_wcsnicmp(path, L"/dev/fd/", 8) == 0) targetFd = _wtoi(path + 8);
    else if (_wcsnicmp(path, L"/proc/self/fd/", 14) == 0) targetFd = _wtoi(path + 14);

    if (targetFd >= 0) {
        HANDLE hSrc = NULL;
        if (targetFd == 0) hSrc = GetStdHandle(STD_INPUT_HANDLE);
        else if (targetFd == 1) hSrc = GetStdHandle(STD_OUTPUT_HANDLE);
        else if (targetFd == 2) hSrc = GetStdHandle(STD_ERROR_HANDLE);
        else if (targetFd < KSH_FD_COUNT && g_active_shell) hSrc = g_active_shell->fdTable[targetFd];
        if (!hSrc || hSrc == INVALID_HANDLE_VALUE) { errno = EBADF; return -1; }
        HANDLE hDup = NULL;
        if (!DuplicateHandle(GetCurrentProcess(), hSrc, GetCurrentProcess(), &hDup, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
            errno = EBADF;
            return -1;
        }
        int osfMode = (flags & (_O_WRONLY | _O_RDWR)) ? _O_WRONLY : _O_RDONLY;
        int fd = _open_osfhandle((intptr_t)hDup, osfMode | _O_BINARY);
        if (fd < 0) CloseHandle(hDup);
        return fd;
    }

    if (_wcsicmp(path, L"/proc/cpuinfo") == 0) {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        char model[128] = "x86_64 Processor";
        HKEY hKey = NULL;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            wchar_t wModel[128] = {0};
            DWORD cb = sizeof(wModel);
            if (RegQueryValueExW(hKey, L"ProcessorNameString", NULL, NULL, (LPBYTE)wModel, &cb) == ERROR_SUCCESS) {
                WideCharToMultiByte(CP_UTF8, 0, wModel, -1, model, sizeof(model), NULL, NULL);
            }
            RegCloseKey(hKey);
        }
        char buf[8192];
        size_t pos = 0;
        DWORD count = si.dwNumberOfProcessors > 0 ? si.dwNumberOfProcessors : 1;
        if (count > 64) count = 64;
        for (DWORD i = 0; i < count && pos + 256 < sizeof(buf); i++) {
            int n = snprintf(buf + pos, sizeof(buf) - pos,
                "processor\t: %lu\nmodel name\t: %s\ncpu cores\t: %lu\n\n",
                (unsigned long)i, model, (unsigned long)count);
            if (n > 0) pos += (size_t)n;
        }
        return OpenPipeFromText(buf, pos, flags);
    }

    if (_wcsicmp(path, L"/proc/meminfo") == 0) {
        MEMORYSTATUSEX ms;
        ms.dwLength = sizeof(ms);
        GlobalMemoryStatusEx(&ms);
        unsigned long long totalKb = ms.ullTotalPhys / 1024ULL;
        unsigned long long availKb = ms.ullAvailPhys / 1024ULL;
        char buf[512];
        int n = snprintf(buf, sizeof(buf),
            "MemTotal:       %10llu kB\nMemFree:        %10llu kB\nMemAvailable:   %10llu kB\n",
            totalKb, availKb, availKb);
        return n > 0 ? OpenPipeFromText(buf, (size_t)n, flags) : -1;
    }

    if (_wcsicmp(path, L"/proc/uptime") == 0) {
        ULONGLONG ms = GetTickCount64();
        char buf[128];
        int n = snprintf(buf, sizeof(buf), "%llu.%02llu 0.00\n",
            (unsigned long long)(ms / 1000ULL), (unsigned long long)((ms % 1000ULL) / 10ULL));
        return n > 0 ? OpenPipeFromText(buf, (size_t)n, flags) : -1;
    }

    return -1;
}

FILE* Ksh_OpenVirtualStream(const wchar_t* path, const wchar_t* mode) {
    if (!Ksh_IsVirtualPath(path)) return NULL;
    int flags = (mode && wcschr(mode, L'b')) ? _O_BINARY : _O_TEXT;
    bool isWrite = (mode && (wcschr(mode, L'w') || wcschr(mode, L'a')));
    flags |= isWrite ? _O_WRONLY : _O_RDONLY;
    int fd = Ksh_OpenVirtualFd(path, flags);
    if (fd < 0) return NULL;
    FILE* fp = _wfdopen(fd, mode ? mode : L"rb");
    if (!fp) _close(fd);
    return fp;
}

int Ksh_MapWin32ExitCode(DWORD ec) {
    switch (ec) {
        case 0xC000014B: /* STATUS_PIPE_BROKEN */
        case 109:        /* ERROR_BROKEN_PIPE */
            return 141;  /* SIGPIPE */
        case 0xC000013A: /* STATUS_CONTROL_C_EXIT */
            return 130;  /* SIGINT */
        case 0xC0000005: /* STATUS_ACCESS_VIOLATION */
        case 0xC00000FD: /* STATUS_STACK_OVERFLOW */
            return 139;  /* SIGSEGV */
        case 0xC000001D: /* STATUS_ILLEGAL_INSTRUCTION */
            return 132;  /* SIGILL */
        case 0xC0000094: /* STATUS_INTEGER_DIVIDE_BY_ZERO */
        case 0xC000008D: /* STATUS_FLOAT_DENORMAL_OPERAND */
        case 0xC000008E: /* STATUS_FLOAT_DIVIDE_BY_ZERO */
        case 0xC000008F: /* STATUS_FLOAT_INEXACT_RESULT */
        case 0xC0000090: /* STATUS_FLOAT_INVALID_OPERATION */
        case 0xC0000091: /* STATUS_FLOAT_OVERFLOW */
        case 0xC0000092: /* STATUS_FLOAT_STACK_CHECK */
        case 0xC0000093: /* STATUS_FLOAT_UNDERFLOW */
            return 136;  /* SIGFPE */
        case 0xC000000D: /* STATUS_INVALID_PARAMETER */
        case 0xC0000409: /* STATUS_STACK_BUFFER_OVERRUN */
            return 134;  /* SIGABRT */
        default:
            return (int)ec;
    }
}

static void Ksh_MapPosixSpecialChars(wchar_t* path) {
    if (!path || Ksh_IsDevicePath(path) || Ksh_IsExtendedPath(path)) return;
    /* Skip drive prefix C:\ or UNC \\server\share\ */
    size_t start = 0;
    if (iswalpha(path[0]) && path[1] == L':') start = 2;
    else if (path[0] == L'\\' && path[1] == L'\\') start = 2;
    for (size_t i = start; path[i]; i++) {
        wchar_t c = path[i];
        if (c == L':' || c == L'*' || c == L'?' || c == L'"' ||
            c == L'<' || c == L'>' || c == L'|') {
            path[i] = (wchar_t)(0xF000 + (unsigned int)c);
        }
    }
}

bool Ksh_IsDevicePath(const wchar_t* path) {
    if (!path || !*path) return false;
    const wchar_t* p = path;
    if (_wcsicmp(p, L"NUL") == 0 || _wcsicmp(p, L"CON") == 0 ||
        _wcsicmp(p, L"PRN") == 0 || _wcsicmp(p, L"AUX") == 0 ||
        _wcsicmp(p, L"/dev/null") == 0 || _wcsicmp(p, L"/dev/tty") == 0 ||
        Ksh_IsVirtualPath(p)) {
        return true;
    }
    if ((_wcsnicmp(p, L"COM", 3) == 0 || _wcsnicmp(p, L"LPT", 3) == 0) &&
        p[3] >= L'1' && p[3] <= L'9' && p[4] == L'\0') {
        return true;
    }
    return false;
}

wchar_t* Ksh_ToExtendedPath(const wchar_t* path, wchar_t* out_buf, size_t out_cap) {
    if (!path || !out_buf || out_cap < 8) return NULL;

    /* Device names and already extended paths should not be modified */
    if (Ksh_IsDevicePath(path) || Ksh_IsExtendedPath(path)) {
        wcsncpy_s(out_buf, out_cap, path, _TRUNCATE);
        return out_buf;
    }

    /* Resolve full path first to normalize relative segments and slashes */
    wchar_t resolved[32768];
    DWORD len = GetFullPathNameW(path, (DWORD)_countof(resolved), resolved, NULL);
    if (len == 0 || len >= _countof(resolved)) {
        wcsncpy_s(out_buf, out_cap, path, _TRUNCATE);
        return out_buf;
    }

    /* Convert all forward slashes to backslashes */
    for (DWORD k = 0; k < len; k++) {
        if (resolved[k] == L'/') resolved[k] = L'\\';
    }

    /* If path length is below MAX_PATH - 12 and does not need \\?\, we can keep it as is */
    if (len < MAX_PATH - 12) {
        wcsncpy_s(out_buf, out_cap, resolved, _TRUNCATE);
        return out_buf;
    }

    /* Format as extended NT path:
       - UNC network path: \\server\share\... -> \\?\UNC\server\share\...
       - Drive-letter path: C:\... -> \\?\C:\...
    */
    if (resolved[0] == L'\\' && resolved[1] == L'\\') {
        if (len + 7 >= out_cap) return NULL;
        swprintf_s(out_buf, out_cap, L"\\\\?\\UNC\\%ls", resolved + 2);
    } else if (iswalpha(resolved[0]) && resolved[1] == L':' && resolved[2] == L'\\') {
        if (len + 5 >= out_cap) return NULL;
        swprintf_s(out_buf, out_cap, L"\\\\?\\%ls", resolved);
    } else {
        if (len >= out_cap) return NULL;
        wcsncpy_s(out_buf, out_cap, resolved, _TRUNCATE);
    }

    return out_buf;
}

HANDLE Ksh_CreateFile(const wchar_t* path, DWORD access, DWORD share,
                      SECURITY_ATTRIBUTES* sa, DWORD creation, DWORD flags, HANDLE templateFile) {
    if (!path) return INVALID_HANDLE_VALUE;
    if (_wcsicmp(path, L"/dev/null") == 0 || _wcsicmp(path, L"nul") == 0) {
        return CreateFileW(L"NUL", access, share, sa, creation, flags, templateFile);
    }
    wchar_t mapped[32768];
    wcsncpy_s(mapped, _countof(mapped), path, _TRUNCATE);
    Ksh_MapPosixSpecialChars(mapped);
    wchar_t extBuf[32768];
    const wchar_t* target = Ksh_ToExtendedPath(mapped, extBuf, _countof(extBuf));
    if (!target) target = mapped;
    DWORD effFlags = flags;
    if (!Ksh_IsDevicePath(path)) {
        effFlags |= FILE_FLAG_POSIX_SEMANTICS;
    }
    return CreateFileW(target, access, share, sa, creation, effFlags, templateFile);
}

DWORD Ksh_GetFileAttributes(const wchar_t* path) {
    if (!path) return INVALID_FILE_ATTRIBUTES;
    wchar_t extBuf[32768];
    const wchar_t* target = Ksh_ToExtendedPath(path, extBuf, _countof(extBuf));
    return GetFileAttributesW(target ? target : path);
}

BOOL Ksh_SetFileAttributes(const wchar_t* path, DWORD attrs) {
    if (!path) return FALSE;
    wchar_t extBuf[32768];
    const wchar_t* target = Ksh_ToExtendedPath(path, extBuf, _countof(extBuf));
    return SetFileAttributesW(target ? target : path, attrs);
}

BOOL Ksh_CreateDirectory(const wchar_t* path, SECURITY_ATTRIBUTES* sa) {
    if (!path) return FALSE;
    wchar_t extBuf[32768];
    const wchar_t* target = Ksh_ToExtendedPath(path, extBuf, _countof(extBuf));
    return CreateDirectoryW(target ? target : path, sa);
}

BOOL Ksh_RemoveDirectory(const wchar_t* path) {
    if (!path) return FALSE;
    wchar_t extBuf[32768];
    const wchar_t* target = Ksh_ToExtendedPath(path, extBuf, _countof(extBuf));
    return RemoveDirectoryW(target ? target : path);
}

static volatile LONG s_unlinkSeq = 0;

BOOL Ksh_DeleteFile(const wchar_t* path) {
    if (!path) return FALSE;
    wchar_t mapped[32768];
    wcsncpy_s(mapped, _countof(mapped), path, _TRUNCATE);
    Ksh_MapPosixSpecialChars(mapped);
    wchar_t extBuf[32768];
    const wchar_t* target = Ksh_ToExtendedPath(mapped, extBuf, _countof(extBuf));
    const wchar_t* effective = target ? target : mapped;
    if (DeleteFileW(effective)) return TRUE;

    DWORD err = GetLastError();
    if (err == ERROR_SHARING_VIOLATION || err == ERROR_ACCESS_DENIED) {
        HANDLE h = CreateFileW(effective, DELETE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_POSIX_SEMANTICS, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            typedef struct { DWORD Flags; } KSH_FILE_DISPOSITION_INFO_EX;
            KSH_FILE_DISPOSITION_INFO_EX dispEx = { 0x1 | 0x2 }; /* DELETE | POSIX_SEMANTICS */
            if (SetFileInformationByHandle(h, (FILE_INFO_BY_HANDLE_CLASS)21, &dispEx, sizeof(dispEx))) {
                CloseHandle(h);
                return TRUE;
            }
            /* Fallback for pre-Win10 1709: rename open file to hidden name, then mark delete-on-close */
            const wchar_t* slash = wcsrchr(effective, L'\\');
            size_t dirLen = slash ? (size_t)(slash - effective + 1) : 0;
            wchar_t newName[MAX_PATH];
            int nlen = swprintf_s(newName, _countof(newName), L"%.*ls.ksh_del_%lu_%ld",
                (int)dirLen, effective, GetCurrentProcessId(), InterlockedIncrement(&s_unlinkSeq));
            if (nlen > 0) {
                size_t riSize = sizeof(FILE_RENAME_INFO) + ((size_t)nlen + 1) * sizeof(wchar_t);
                FILE_RENAME_INFO* ri = (FILE_RENAME_INFO*)calloc(1, riSize);
                if (ri) {
                    ri->ReplaceIfExists = TRUE;
                    ri->FileNameLength = (DWORD)(nlen * sizeof(wchar_t));
                    memcpy(ri->FileName, newName, (size_t)nlen * sizeof(wchar_t));
                    (void)SetFileInformationByHandle(h, FileRenameInfo, ri, (DWORD)riSize);
                    free(ri);
                }
            }
            FILE_DISPOSITION_INFO disp = { TRUE };
            BOOL ok = SetFileInformationByHandle(h, FileDispositionInfo, &disp, sizeof(disp));
            CloseHandle(h);
            if (ok) return TRUE;
        }
        SetLastError(err);
    }
    return FALSE;
}

FILE* Ksh_OpenFile(const wchar_t* path, const wchar_t* mode, int shflag) {
    if (!path || !mode) return NULL;
    size_t plen = wcslen(path);
    /* For standard short paths, _wfsopen works directly */
    if (plen < MAX_PATH - 12 && !Ksh_IsExtendedPath(path)) {
        return _wfsopen(path, mode, shflag);
    }

    /* For extended / long paths, open via CreateFileW with extended prefix, then bridge to FILE* */
    DWORD access = 0;
    DWORD creation = 0;
    if (wcschr(mode, L'r')) {
        access = GENERIC_READ;
        creation = OPEN_EXISTING;
        if (wcschr(mode, L'+')) access |= GENERIC_WRITE;
    } else if (wcschr(mode, L'w')) {
        access = GENERIC_WRITE;
        creation = CREATE_ALWAYS;
        if (wcschr(mode, L'+')) access |= GENERIC_READ;
    } else if (wcschr(mode, L'a')) {
        access = GENERIC_WRITE;
        creation = OPEN_ALWAYS;
        if (wcschr(mode, L'+')) access |= GENERIC_READ;
    } else {
        return _wfsopen(path, mode, shflag);
    }

    DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;
    if (shflag == _SH_DENYRW) share = 0;
    else if (shflag == _SH_DENYWR) share = FILE_SHARE_READ;
    else if (shflag == _SH_DENYRD) share = FILE_SHARE_WRITE;

    HANDLE h = Ksh_CreateFile(path, access, share, NULL, creation, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;

    int flags = (wcschr(mode, L'b') ? _O_BINARY : _O_TEXT);
    if ((access & (GENERIC_READ | GENERIC_WRITE)) == (GENERIC_READ | GENERIC_WRITE)) flags |= _O_RDWR;
    else if (access & GENERIC_WRITE) flags |= _O_WRONLY;
    else flags |= _O_RDONLY;

    int fd = _open_osfhandle((intptr_t)h, flags);
    if (fd < 0) {
        CloseHandle(h);
        return NULL;
    }

    FILE* fp = _wfdopen(fd, mode);
    if (!fp) {
        _close(fd);
        return NULL;
    }

    if (wcschr(mode, L'a')) {
        _fseeki64(fp, 0, SEEK_END);
    }

    return fp;
}

wchar_t* SafeStrDup(const wchar_t* src) {
    if (!src) return NULL;
    size_t len = wcslen(src) + 1;
    wchar_t* dest = (wchar_t*)malloc(len * sizeof(wchar_t));
    if (dest) wcscpy_s(dest, len, src);
    return dest;
}

wchar_t* GetEnvironmentValue(const wchar_t* name) {
    DWORD required = GetEnvironmentVariableW(name, NULL, 0);
    if (!required) return NULL;
    wchar_t* value = (wchar_t*)malloc((size_t)required * sizeof(wchar_t));
    if (!value) return NULL;
    DWORD length = GetEnvironmentVariableW(name, value, required);
    if (!length || length >= required) {
        free(value);
        return NULL;
    }
    return value;
}

wchar_t* GetCurrentDirectoryAlloc(void) {
    DWORD required = GetCurrentDirectoryW(0, NULL);
    if (!required) return NULL;
    wchar_t* path = (wchar_t*)malloc((size_t)required * sizeof(wchar_t));
    if (!path) return NULL;
    DWORD length = GetCurrentDirectoryW(required, path);
    if (!length || length >= required) {
        free(path);
        return NULL;
    }
    return path;
}

bool StrContainsW(const wchar_t* haystack, const wchar_t* needle, bool ignoreCase) {
    if (!haystack || !needle) return false;
    if (!*needle) return true;
    if (ignoreCase) {
        size_t nlen = wcslen(needle);
        for (; *haystack; haystack++) {
            if (_wcsnicmp(haystack, needle, nlen) == 0) return true;
        }
        return false;
    }
    return wcsstr(haystack, needle) != NULL;
}

void FormatBytesHuman(unsigned __int64 bytes, wchar_t* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    const wchar_t* units[] = { L"B", L"K", L"M", L"G", L"T", L"P" };
    double d = (double)bytes;
    int u = 0;
    while (d >= 1024.0 && u < 5) {
        d /= 1024.0;
        u++;
    }
    if (u == 0) {
        swprintf_s(out, out_sz, L"%lluB", (unsigned long long)bytes);
    } else if (d < 10.0) {
        swprintf_s(out, out_sz, L"%.1f%ls", d, units[u]);
    } else {
        swprintf_s(out, out_sz, L"%.0f%ls", d, units[u]);
    }
}

#include <math.h>

typedef struct KshArithParser {
    const wchar_t* cursor;
    IShell* shell;
    bool has_float;
    bool error;
    int depth;
} KshArithParser;

#define KSH_ARITH_MAX_DEPTH 128

static double KshArithExpr(KshArithParser* p);
static double KshArithPrimaryInner(KshArithParser* p);

static void KshArithSkip(KshArithParser* p) {
    while (*p->cursor && iswspace(*p->cursor)) p->cursor++;
}

/* Bounds recursion from nested parentheses and unary operators to avoid stack exhaustion. */
static double KshArithPrimary(KshArithParser* p) {
    double v;
    if (p->depth >= KSH_ARITH_MAX_DEPTH) { p->error = true; return 0.0; }
    p->depth++;
    v = KshArithPrimaryInner(p);
    p->depth--;
    return v;
}

static double KshArithComma(KshArithParser* p);

static double KshArithReadLvalue(KshArithParser* p, const wchar_t* name, const wchar_t* sub, bool hasSub) {
    if (!p->shell || !p->shell->env) return 0.0;
    const wchar_t* valStr = NULL;
    if (hasSub) {
        ShellArray* arr = Env_FindArray(p->shell->env, name);
        if (arr) {
            valStr = Env_ArrayGet(arr, sub);
        } else {
            wchar_t fullKey[256];
            swprintf_s(fullKey, _countof(fullKey), L"%ls[%ls]", name, sub);
            valStr = p->shell->env->Get(p->shell->env, fullKey);
        }
    } else {
        valStr = p->shell->env->Get(p->shell->env, name);
    }
    if (valStr && *valStr) {
        wchar_t* endp = NULL;
        double v = wcstod(valStr, &endp);
        if (endp != valStr) {
            while (*endp && iswspace(*endp)) endp++;
            if (*endp == L'\0' && (wcschr(valStr, L'.') || wcschr(valStr, L'e') || wcschr(valStr, L'E'))) {
                p->has_float = true;
            }
        }
        return v;
    }
    return 0.0;
}

static void KshArithWriteLvalue(KshArithParser* p, const wchar_t* name, const wchar_t* sub, bool hasSub, double val, bool isFloat) {
    if (!p->shell || !p->shell->env) return;
    wchar_t buf[64];
    if (isFloat) swprintf_s(buf, _countof(buf), L"%.15g", val);
    else swprintf_s(buf, _countof(buf), L"%lld", (long long)val);
    if (hasSub) {
        ShellArray* arr = Env_FindArray(p->shell->env, name);
        if (!arr) arr = Env_CreateArray(p->shell->env, name, false);
        if (arr) Env_ArraySet(arr, sub, buf);
        wchar_t fullKey[256];
        swprintf_s(fullKey, _countof(fullKey), L"%ls[%ls]", name, sub);
        p->shell->env->Set(p->shell->env, fullKey, buf);
    } else {
        p->shell->env->Set(p->shell->env, name, buf);
    }
}

static bool KshArithParseSubscript(KshArithParser* p, const wchar_t* name, wchar_t* outSub, size_t cap) {
    if (*p->cursor != L'[') return false;
    p->cursor++;
    ShellArray* arr = (p->shell && p->shell->env) ? Env_FindArray(p->shell->env, name) : NULL;
    if (arr && arr->associative) {
        const wchar_t* start = p->cursor;
        while (*p->cursor && *p->cursor != L']') p->cursor++;
        size_t slen = (size_t)(p->cursor - start);
        if (*p->cursor == L']') p->cursor++;
        else p->error = true;
        if (slen >= cap) slen = cap - 1;
        wcsncpy_s(outSub, cap, start, slen);
        outSub[slen] = L'\0';
        return true;
    }
    bool savedFloat = p->has_float;
    p->has_float = false;
    double idxVal = KshArithComma(p);
    p->has_float = savedFloat;
    KshArithSkip(p);
    if (*p->cursor == L']') p->cursor++;
    else p->error = true;
    swprintf_s(outSub, cap, L"%lld", (long long)idxVal);
    return true;
}

static double KshArithPrimaryInner(KshArithParser* p) {
    KshArithSkip(p);
    if (!*p->cursor) { p->error = true; return 0.0; }

    /* Prefix ++ / -- */
    if ((p->cursor[0] == L'+' && p->cursor[1] == L'+') ||
        (p->cursor[0] == L'-' && p->cursor[1] == L'-')) {
        bool isInc = (p->cursor[0] == L'+');
        p->cursor += 2;
        KshArithSkip(p);
        if (iswalpha(*p->cursor) || *p->cursor == L'_' ||
            (*p->cursor == L'.' && (iswalpha(p->cursor[1]) || p->cursor[1] == L'_'))) {
            const wchar_t* start = p->cursor;
            p->cursor++;
            while (iswalnum(*p->cursor) || *p->cursor == L'_' || *p->cursor == L'.') p->cursor++;
            size_t len = (size_t)(p->cursor - start);
            wchar_t name[128];
            if (len < _countof(name)) {
                wcsncpy_s(name, _countof(name), start, len);
                wchar_t sub[128] = {0};
                bool hasSub = false;
                KshArithSkip(p);
                if (*p->cursor == L'[') hasSub = KshArithParseSubscript(p, name, sub, _countof(sub));
                double v = KshArithReadLvalue(p, name, sub, hasSub);
                v = isInc ? (v + 1.0) : (v - 1.0);
                KshArithWriteLvalue(p, name, sub, hasSub, v, p->has_float);
                return v;
            }
        }
        p->error = true;
        return 0.0;
    }

    if (*p->cursor == L'+') {
        p->cursor++;
        return KshArithPrimary(p);
    }
    if (*p->cursor == L'-') {
        p->cursor++;
        return -KshArithPrimary(p);
    }
    if (*p->cursor == L'!') {
        p->cursor++;
        return KshArithPrimary(p) == 0.0 ? 1.0 : 0.0;
    }
    if (*p->cursor == L'~') {
        p->cursor++;
        return (double)(~((long long)KshArithPrimary(p)));
    }
    if (*p->cursor == L'(') {
        p->cursor++;
        double val = KshArithComma(p);
        KshArithSkip(p);
        if (*p->cursor == L')') p->cursor++;
        else p->error = true;
        return val;
    }

    /* Number literal */
    if (iswdigit(*p->cursor) || (*p->cursor == L'.' && iswdigit(p->cursor[1]))) {
        const wchar_t* start = p->cursor;
        /* Check for ksh93 base#number syntax (e.g. 16#ff, 2#1010) */
        if (iswdigit(*start)) {
            const wchar_t* d = start;
            while (iswdigit(*d)) d++;
            if (*d == L'#' && d > start && (iswalnum(d[1]) || d[1] == L'_')) {
                unsigned long base = wcstoul(start, NULL, 10);
                if (base >= 2 && base <= 36) {
                    wchar_t* endp = NULL;
                    unsigned long long bval = wcstoull(d + 1, &endp, (int)base);
                    if (endp != d + 1) {
                        p->cursor = endp;
                        return (double)bval;
                    }
                }
                p->error = true;
                return 0.0;
            }
            if (start[0] == L'0' && (start[1] == L'x' || start[1] == L'X')) {
                wchar_t* endp = NULL;
                unsigned long long hval = wcstoull(start, &endp, 16);
                if (endp != start && *endp != L'.' && *endp != L'p' && *endp != L'P') {
                    p->cursor = endp;
                    return (double)hval;
                }
            }
        }
        wchar_t* endp = NULL;
        double val = wcstod(start, &endp);
        if (endp == start) { p->error = true; return 0.0; }
        for (const wchar_t* ch = start; ch < endp; ch++) {
            if (*ch == L'.' || *ch == L'e' || *ch == L'E') p->has_float = true;
        }
        p->cursor = endp;
        return val;
    }

    /* Identifier or function */
    if (iswalpha(*p->cursor) || *p->cursor == L'_' ||
        (*p->cursor == L'.' && (iswalpha(p->cursor[1]) || p->cursor[1] == L'_'))) {
        const wchar_t* start = p->cursor;
        while (iswalnum(*p->cursor) || *p->cursor == L'_' || *p->cursor == L'.') p->cursor++;
        size_t len = (size_t)(p->cursor - start);
        wchar_t name[128];
        if (len < _countof(name)) {
            wcsncpy_s(name, _countof(name), start, len);
            KshArithSkip(p);
            if (*p->cursor == L'(') {
                p->cursor++;
                double arg = KshArithExpr(p);
                double arg2 = 0.0;
                KshArithSkip(p);
                if (*p->cursor == L',') {
                    p->cursor++;
                    arg2 = KshArithExpr(p);
                    KshArithSkip(p);
                }
                if (*p->cursor == L')') p->cursor++;
                else { p->error = true; return 0.0; }
                p->has_float = true;
                if (_wcsicmp(name, L"sqrt") == 0) return sqrt(arg);
                if (_wcsicmp(name, L"sin") == 0) return sin(arg);
                if (_wcsicmp(name, L"cos") == 0) return cos(arg);
                if (_wcsicmp(name, L"tan") == 0) return tan(arg);
                if (_wcsicmp(name, L"asin") == 0) return asin(arg);
                if (_wcsicmp(name, L"acos") == 0) return acos(arg);
                if (_wcsicmp(name, L"atan") == 0) return atan(arg);
                if (_wcsicmp(name, L"atan2") == 0) return atan2(arg, arg2);
                if (_wcsicmp(name, L"pow") == 0) return pow(arg, arg2);
                if (_wcsicmp(name, L"hypot") == 0) return hypot(arg, arg2);
                if (_wcsicmp(name, L"fmod") == 0) return fmod(arg, arg2);
                if (_wcsicmp(name, L"exp") == 0) return exp(arg);
                if (_wcsicmp(name, L"log") == 0) return log(arg);
                if (_wcsicmp(name, L"log10") == 0) return log10(arg);
                if (_wcsicmp(name, L"log2") == 0) return log2(arg);
                if (_wcsicmp(name, L"floor") == 0) return floor(arg);
                if (_wcsicmp(name, L"ceil") == 0) return ceil(arg);
                if (_wcsicmp(name, L"round") == 0) return round(arg);
                if (_wcsicmp(name, L"trunc") == 0) return trunc(arg);
                if (_wcsicmp(name, L"cbrt") == 0) return cbrt(arg);
                if (_wcsicmp(name, L"sinh") == 0) return sinh(arg);
                if (_wcsicmp(name, L"cosh") == 0) return cosh(arg);
                if (_wcsicmp(name, L"tanh") == 0) return tanh(arg);
                if (_wcsicmp(name, L"abs") == 0 || _wcsicmp(name, L"fabs") == 0) return fabs(arg);
                if (_wcsicmp(name, L"int") == 0) { p->has_float = false; return (double)((long long)arg); }
                p->error = true;
                return 0.0;
            }
            if (p->shell && p->shell->env) {
                wchar_t sub[128] = {0};
                bool hasSub = false;
                if (*p->cursor == L'[') {
                    hasSub = KshArithParseSubscript(p, name, sub, _countof(sub));
                    KshArithSkip(p);
                }
                double v = KshArithReadLvalue(p, name, sub, hasSub);
                if ((p->cursor[0] == L'+' && p->cursor[1] == L'+') ||
                    (p->cursor[0] == L'-' && p->cursor[1] == L'-')) {
                    bool isInc = (p->cursor[0] == L'+');
                    p->cursor += 2;
                    double nv = isInc ? (v + 1.0) : (v - 1.0);
                    KshArithWriteLvalue(p, name, sub, hasSub, nv, p->has_float);
                    return v;
                }
                return v;
            }
            return 0.0;
        }
    }

    p->error = true;
    return 0.0;
}

/* Parses one operand and reports whether it is floating-point typed (ksh93 keeps integer
   and float arithmetic distinct: 7/2 is 3, 7.0/2 is 3.5). The global has_float flag is
   preserved as the OR of everything parsed so far. */
static double KshArithPowerTyped(KshArithParser* p, bool* isFloat);

static double KshArithPowerTyped(KshArithParser* p, bool* isFloat) {
    bool outer = p->has_float;
    p->has_float = false;
    double left = KshArithPrimary(p);
    bool leftFloat = p->has_float;
    KshArithSkip(p);
    if (*p->cursor == L'*' && p->cursor[1] == L'*') {
        double right;
        bool rightFloat;
        p->cursor += 2;
        if (p->depth >= KSH_ARITH_MAX_DEPTH) { p->error = true; return 0.0; }
        p->depth++;
        right = KshArithPowerTyped(p, &rightFloat);
        p->depth--;
        leftFloat = leftFloat || rightFloat || right < 0.0;
        left = pow(left, right);
        if (!leftFloat) left = (double)(long long)left;
    }
    *isFloat = leftFloat;
    p->has_float = outer || leftFloat;
    return left;
}

static double KshArithMul(KshArithParser* p) {
    bool leftFloat;
    double left = KshArithPowerTyped(p, &leftFloat);
    for (;;) {
        KshArithSkip(p);
        wchar_t op = *p->cursor;
        if (op != L'*' && op != L'/' && op != L'%') break;
        if (op == L'*' && p->cursor[1] == L'*') break;
        p->cursor++;
        bool rightFloat;
        double right = KshArithPowerTyped(p, &rightFloat);
        if (op == L'*') {
            left *= right;
            leftFloat = leftFloat || rightFloat;
        } else if (op == L'/') {
            if (right == 0.0) { p->error = true; return 0.0; }
            if (leftFloat || rightFloat) {
                left = left / right;
                leftFloat = true;
            } else if (right == -1.0) {
                /* LLONG_MIN / -1 traps on x86. */
                left = -left;
            } else {
                left = (double)((long long)left / (long long)right);
            }
        } else {
            if (leftFloat || rightFloat) {
                if (right == 0.0) { p->error = true; return 0.0; }
                left = fmod(left, right);
                leftFloat = true;
            } else {
                if ((long long)right == 0) { p->error = true; return 0.0; }
                if ((long long)right == -1) left = 0.0;
                else left = (double)((long long)left % (long long)right);
            }
        }
    }
    return left;
}

static double KshArithAdd(KshArithParser* p) {
    double left = KshArithMul(p);
    for (;;) {
        KshArithSkip(p);
        wchar_t op = *p->cursor;
        if (op != L'+' && op != L'-') break;
        p->cursor++;
        double right = KshArithMul(p);
        if (op == L'+') left += right;
        else left -= right;
    }
    return left;
}

static double KshArithShift(KshArithParser* p) {
    double left = KshArithAdd(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'<' && p->cursor[1] == L'<' && p->cursor[2] != L'=') {
            p->cursor += 2;
            long long r = (long long)KshArithAdd(p);
            left = (double)((long long)left << (r & 63));
        } else if (p->cursor[0] == L'>' && p->cursor[1] == L'>' && p->cursor[2] != L'=') {
            p->cursor += 2;
            long long r = (long long)KshArithAdd(p);
            left = (double)((long long)left >> (r & 63));
        } else break;
    }
    return left;
}

static double KshArithRelational(KshArithParser* p) {
    double left = KshArithShift(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'<' && p->cursor[1] == L'=') {
            p->cursor += 2;
            left = (left <= KshArithShift(p)) ? 1.0 : 0.0;
        } else if (p->cursor[0] == L'>' && p->cursor[1] == L'=') {
            p->cursor += 2;
            left = (left >= KshArithShift(p)) ? 1.0 : 0.0;
        } else if (p->cursor[0] == L'<' && p->cursor[1] != L'<') {
            p->cursor++;
            left = (left < KshArithShift(p)) ? 1.0 : 0.0;
        } else if (p->cursor[0] == L'>' && p->cursor[1] != L'>') {
            p->cursor++;
            left = (left > KshArithShift(p)) ? 1.0 : 0.0;
        } else break;
    }
    return left;
}

static double KshArithEquality(KshArithParser* p) {
    double left = KshArithRelational(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'=' && p->cursor[1] == L'=') {
            p->cursor += 2;
            left = (left == KshArithRelational(p)) ? 1.0 : 0.0;
        } else if (p->cursor[0] == L'!' && p->cursor[1] == L'=') {
            p->cursor += 2;
            left = (left != KshArithRelational(p)) ? 1.0 : 0.0;
        } else break;
    }
    return left;
}

static double KshArithBitAnd(KshArithParser* p) {
    double left = KshArithEquality(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'&' && p->cursor[1] != L'&' && p->cursor[1] != L'=') {
            p->cursor++;
            left = (double)((long long)left & (long long)KshArithEquality(p));
        } else break;
    }
    return left;
}

static double KshArithBitXor(KshArithParser* p) {
    double left = KshArithBitAnd(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'^' && p->cursor[1] != L'=') {
            p->cursor++;
            left = (double)((long long)left ^ (long long)KshArithBitAnd(p));
        } else break;
    }
    return left;
}

static double KshArithBitOr(KshArithParser* p) {
    double left = KshArithBitXor(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'|' && p->cursor[1] != L'|' && p->cursor[1] != L'=') {
            p->cursor++;
            left = (double)((long long)left | (long long)KshArithBitXor(p));
        } else break;
    }
    return left;
}

static double KshArithLogicAnd(KshArithParser* p) {
    double left = KshArithBitOr(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'&' && p->cursor[1] == L'&') {
            p->cursor += 2;
            double right = KshArithBitOr(p);
            left = (left != 0.0 && right != 0.0) ? 1.0 : 0.0;
        } else break;
    }
    return left;
}

static double KshArithLogicOr(KshArithParser* p) {
    double left = KshArithLogicAnd(p);
    for (;;) {
        KshArithSkip(p);
        if (p->cursor[0] == L'|' && p->cursor[1] == L'|') {
            p->cursor += 2;
            double right = KshArithLogicAnd(p);
            left = (left != 0.0 || right != 0.0) ? 1.0 : 0.0;
        } else break;
    }
    return left;
}

static double KshArithAssign(KshArithParser* p);

static double KshArithExpr(KshArithParser* p) {
    double cond = KshArithLogicOr(p);
    KshArithSkip(p);
    if (*p->cursor == L'?') {
        double trueVal, falseVal;
        p->cursor++;
        if (p->depth >= KSH_ARITH_MAX_DEPTH) { p->error = true; return 0.0; }
        p->depth++;
        trueVal = KshArithComma(p);
        KshArithSkip(p);
        if (*p->cursor == L':') p->cursor++;
        else p->error = true;
        falseVal = KshArithAssign(p);
        p->depth--;
        return (cond != 0.0) ? trueVal : falseVal;
    }
    return cond;
}

static double KshArithAssign(KshArithParser* p) {
    KshArithSkip(p);
    const wchar_t* savedCursor = p->cursor;
    if (iswalpha(*p->cursor) || *p->cursor == L'_' ||
        (*p->cursor == L'.' && (iswalpha(p->cursor[1]) || p->cursor[1] == L'_'))) {
        const wchar_t* start = p->cursor;
        p->cursor++;
        while (iswalnum(*p->cursor) || *p->cursor == L'_' || *p->cursor == L'.') p->cursor++;
        size_t len = (size_t)(p->cursor - start);
        if (len < 128) {
            wchar_t name[128];
            wcsncpy_s(name, _countof(name), start, len);
            wchar_t sub[128] = {0};
            bool hasSub = false;
            KshArithSkip(p);
            if (*p->cursor == L'[') {
                hasSub = KshArithParseSubscript(p, name, sub, _countof(sub));
                KshArithSkip(p);
            }
            int opLen = 0;
            wchar_t op = L'\0';
            if (p->cursor[0] == L'=' && p->cursor[1] != L'=') {
                op = L'='; opLen = 1;
            } else if (wcschr(L"+-*/%&^|", p->cursor[0]) && p->cursor[1] == L'=') {
                op = p->cursor[0]; opLen = 2;
            } else if ((p->cursor[0] == L'<' && p->cursor[1] == L'<' && p->cursor[2] == L'=') ||
                       (p->cursor[0] == L'>' && p->cursor[1] == L'>' && p->cursor[2] == L'=')) {
                op = p->cursor[0]; opLen = 3;
            }
            if (opLen > 0) {
                p->cursor += opLen;
                if (p->depth >= KSH_ARITH_MAX_DEPTH) { p->error = true; return 0.0; }
                p->depth++;
                double rhs = KshArithAssign(p);
                p->depth--;
                double cur = (op == L'=') ? 0.0 : KshArithReadLvalue(p, name, sub, hasSub);
                double res = rhs;
                switch (op) {
                case L'=': res = rhs; break;
                case L'+': res = cur + rhs; break;
                case L'-': res = cur - rhs; break;
                case L'*': res = cur * rhs; break;
                case L'/':
                    if (rhs == 0.0) { p->error = true; return 0.0; }
                    res = p->has_float ? (cur / rhs) : (double)((long long)cur / (long long)rhs);
                    break;
                case L'%':
                    if ((long long)rhs == 0) { p->error = true; return 0.0; }
                    res = p->has_float ? fmod(cur, rhs) : (double)((long long)cur % (long long)rhs);
                    break;
                case L'<': res = (double)((long long)cur << ((long long)rhs & 63)); break;
                case L'>': res = (double)((long long)cur >> ((long long)rhs & 63)); break;
                case L'&': res = (double)((long long)cur & (long long)rhs); break;
                case L'^': res = (double)((long long)cur ^ (long long)rhs); break;
                case L'|': res = (double)((long long)cur | (long long)rhs); break;
                }
                KshArithWriteLvalue(p, name, sub, hasSub, res, p->has_float);
                return res;
            }
        }
        p->cursor = savedCursor;
    }
    return KshArithExpr(p);
}

static double KshArithComma(KshArithParser* p) {
    double val = KshArithAssign(p);
    for (;;) {
        KshArithSkip(p);
        if (*p->cursor == L',') {
            p->cursor++;
            val = KshArithAssign(p);
        } else break;
    }
    return val;
}

bool Ksh_EvaluateArithmetic(IShell* shell, const wchar_t* expr, long long* out_int, double* out_float, bool* is_float) {
    if (!expr) return false;
    KshArithParser parser = { expr, shell, false, false, 0 };
    double val = KshArithComma(&parser);
    KshArithSkip(&parser);
    if (parser.error || *parser.cursor) {
        /* Fallback to integer batch arithmetic evaluator */
        long long bval = 0;
        if (Batch_EvaluateArithmetic(shell, NULL, expr, &bval)) {
            *out_int = bval;
            *out_float = (double)bval;
            *is_float = false;
            return true;
        }
        return false;
    }
    *is_float = parser.has_float;
    *out_float = val;
    *out_int = (long long)val;
    return true;
}

bool Ksh_AppendShellWord(wchar_t* buf, size_t cap, const wchar_t* word) {
    if (!buf || !word || cap == 0) return false;
    size_t origUsed = wcslen(buf);
    size_t used = origUsed;
    bool plain = *word != L'\0';
    for (const wchar_t* p = word; *p && plain; p++) {
        if (!(iswalnum(*p) || wcschr(L"_-./:=+,@%", *p))) plain = false;
    }
    if (used && used + 1 < cap) buf[used++] = L' ';
    else if (used) return false;
    if (plain) {
        size_t wl = wcslen(word);
        if (used + wl >= cap) { buf[origUsed] = L'\0'; return false; }
        memcpy(buf + used, word, (wl + 1) * sizeof(wchar_t));
        return true;
    }
    /* Single quotes suppress all expansion; embedded ' becomes '\'' */
    if (used + 1 >= cap) { buf[origUsed] = L'\0'; return false; }
    buf[used++] = L'\'';
    for (const wchar_t* p = word; *p; p++) {
        if (*p == L'\'') {
            if (used + 4 >= cap) { buf[origUsed] = L'\0'; return false; }
            memcpy(buf + used, L"'\\''", 4 * sizeof(wchar_t));
            used += 4;
        } else {
            if (used + 1 >= cap) { buf[origUsed] = L'\0'; return false; }
            buf[used++] = *p;
        }
    }
    if (used + 2 > cap) { buf[origUsed] = L'\0'; return false; }
    buf[used++] = L'\'';
    buf[used] = L'\0';
    return true;
}

bool Ksh_CreateTempFile(const wchar_t* prefix, wchar_t* out, size_t cap) {
    static volatile LONG counter;
    wchar_t dir[MAX_PATH];
    DWORD dl = GetTempPathW(MAX_PATH, dir);
    if (!dl || dl >= MAX_PATH) return false;
    for (int attempt = 0; attempt < 100; attempt++) {
        LONG n = InterlockedIncrement(&counter);
        if (swprintf_s(out, cap, L"%ls%ls%lu_%ld.tmp", dir, prefix, (unsigned long)GetCurrentProcessId(), (long)n) < 0)
            return false;
        HANDLE h = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, NULL);
        if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return true; }
        if (GetLastError() != ERROR_FILE_EXISTS) return false;
    }
    return false;
}

/* Deletes heredoc temp files whose owning shell process no longer exists. */
void Ksh_SweepStaleTempFiles(void) {
    static const wchar_t* prefixes[] = { L"khd", L"khx" };
    wchar_t dir[MAX_PATH], pattern[MAX_PATH], path[MAX_PATH];
    DWORD dl = GetTempPathW(MAX_PATH, dir);
    DWORD self = GetCurrentProcessId();
    if (!dl || dl >= MAX_PATH) return;
    for (size_t k = 0; k < _countof(prefixes); k++) {
        WIN32_FIND_DATAW fd;
        if (swprintf_s(pattern, MAX_PATH, L"%ls%ls*_*.tmp", dir, prefixes[k]) < 0) continue;
        HANDLE hf = FindFirstFileW(pattern, &fd);
        if (hf == INVALID_HANDLE_VALUE) continue;
        do {
            const wchar_t* p = fd.cFileName + 3;
            wchar_t* end = NULL;
            if (!iswdigit(*p)) continue;
            unsigned long pid = wcstoul(p, &end, 10);
            if (!end || *end != L'_' || pid == self) continue;
            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
            if (proc) {
                DWORD exitCode = 0;
                bool alive = GetExitCodeProcess(proc, &exitCode) && exitCode == STILL_ACTIVE;
                CloseHandle(proc);
                if (alive) continue;
            } else if (GetLastError() != ERROR_INVALID_PARAMETER) {
                continue; /* exists but inaccessible: assume alive */
            }
            if (swprintf_s(path, MAX_PATH, L"%ls%ls", dir, fd.cFileName) >= 0) DeleteFileW(path);
        } while (FindNextFileW(hf, &fd));
        FindClose(hf);
    }
}

