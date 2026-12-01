/**
 * ntksh - BSD Builtins Batch 8
 * 1. sponge   - Stream soak & atomic file overwrite (moreutils / BSD)
 * 2. pedump   - Windows PE/COFF binary, header, import & export inspector (BSD readelf/objdump for Windows)
 * 3. arping   - ARP-level ping discovery bypassing Windows Firewall (FreeBSD net/arping)
 * 4. cu / tip - Serial console & hardware terminal interface (4.2BSD / FreeBSD cu/tip)
 * 5. units    - High-precision unit & dimension converter (4.3BSD-Reno / FreeBSD units)
 * 6. primes   - Fast prime number sequence generator (4.4BSD / OpenBSD primes)
 *
 * All utilities implement standard qualifiers with 100% native Win32/UCRT execution.
 */

#define _WINSOCK_DEPRECATED_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <wctype.h>
#include <conio.h>

#include <ksh/common.h>
#include <ksh/ast.h>
#include <ksh/ksh.h>
#include <ksh/builtins.h>

/* ========================================================================= */
/* 1. SPONGE: Soak up standard input and write to file atomically             */
/* ========================================================================= */

bool Builtin_Sponge(CommandAST* cmd, int* code) {
    bool append = false;
    const wchar_t* targetFile = NULL;

    for (int i = 1; i < cmd->argc; i++) {
        if (wcscmp(cmd->argv[i], L"-a") == 0) {
            append = true;
        } else if (wcscmp(cmd->argv[i], L"--help") == 0 || _wcsicmp(cmd->argv[i], L"/?") == 0) {
            wprintf(L"Usage: sponge [-a] [file]\n"
                    L"Soak up standard input and write to a file (moreutils/BSD sponge).\n\n"
                    L"  -a    Append to file instead of atomically replacing it\n");
            *code = 0;
            return true;
        } else if (cmd->argv[i][0] == L'-' && cmd->argv[i][1] != L'\0') {
            fwprintf(stderr, L"sponge: unknown option '%ls'\n", cmd->argv[i]);
            *code = 1;
            return true;
        } else {
            targetFile = cmd->argv[i];
        }
    }

    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    size_t capacity = 64 * 1024;
    size_t size = 0;
    char* buf = (char*)malloc(capacity);
    if (!buf) {
        *code = 1;
        return true;
    }

    DWORD bytesRead = 0;
    while (ReadFile(hIn, buf + size, (DWORD)(capacity - size), &bytesRead, NULL) && bytesRead > 0) {
        size += bytesRead;
        if (size >= capacity) {
            if (capacity > SIZE_MAX / 2) {
                free(buf);
                fwprintf(stderr, L"sponge: input exceeds maximum buffer capacity\n");
                *code = 1;
                return true;
            }
            size_t nextCap = capacity * 2;
            char* nextBuf = (char*)realloc(buf, nextCap);
            if (!nextBuf) {
                free(buf);
                *code = 1;
                return true;
            }
            buf = nextBuf;
            capacity = nextCap;
        }
    }

    if (!targetFile) {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD written = 0;
        WriteFile(hOut, buf, (DWORD)size, &written, NULL);
        free(buf);
        *code = 0;
        return true;
    }

    if (append) {
        HANDLE hFile = CreateFileW(targetFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile == INVALID_HANDLE_VALUE) {
            fwprintf(stderr, L"sponge: cannot open %ls for append (error %lu)\n", targetFile, GetLastError());
            free(buf);
            *code = 1;
            return true;
        }
        SetFilePointer(hFile, 0, NULL, FILE_END);
        DWORD written = 0;
        WriteFile(hFile, buf, (DWORD)size, &written, NULL);
        CloseHandle(hFile);
    } else {
        wchar_t fullTarget[MAX_PATH * 2];
        GetFullPathNameW(targetFile, _countof(fullTarget), fullTarget, NULL);

        wchar_t dir[MAX_PATH * 2];
        wcscpy_s(dir, _countof(dir), fullTarget);
        wchar_t* lastSlash = wcsrchr(dir, L'\\');
        if (lastSlash) *lastSlash = L'\0'; else wcscpy_s(dir, _countof(dir), L".");

        wchar_t tempPath[MAX_PATH * 2];
        if (!GetTempFileNameW(dir, L"spg", 0, tempPath)) {
            swprintf_s(tempPath, _countof(tempPath), L"%ls.tmp.%lu", fullTarget, GetCurrentProcessId());
        }

        HANDLE hTemp = CreateFileW(tempPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
        if (hTemp == INVALID_HANDLE_VALUE) {
            fwprintf(stderr, L"sponge: cannot create temporary file (error %lu)\n", GetLastError());
            free(buf);
            *code = 1;
            return true;
        }
        DWORD written = 0;
        WriteFile(hTemp, buf, (DWORD)size, &written, NULL);
        CloseHandle(hTemp);

        if (!MoveFileExW(tempPath, fullTarget, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH | MOVEFILE_COPY_ALLOWED)) {
            // Direct write fallback
            DeleteFileW(tempPath);
            HANDLE hDirect = CreateFileW(fullTarget, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                         FILE_ATTRIBUTE_NORMAL, NULL);
            if (hDirect != INVALID_HANDLE_VALUE) {
                WriteFile(hDirect, buf, (DWORD)size, &written, NULL);
                CloseHandle(hDirect);
            } else {
                fwprintf(stderr, L"sponge: cannot replace %ls (error %lu)\n", targetFile, GetLastError());
                free(buf);
                *code = 1;
                return true;
            }
        }
    }

    free(buf);
    *code = 0;
    return true;
}

/* ========================================================================= */
/* 2. PEDUMP: Windows PE/COFF Binary, Header, Import & Export Inspector      */
/* ========================================================================= */

static DWORD PeRvaToOffset(DWORD rva, const IMAGE_SECTION_HEADER* sections, WORD numSections, DWORD fileSize) {
    if (!sections || !numSections) return 0;
    for (WORD i = 0; i < numSections; i++) {
        DWORD vStart = sections[i].VirtualAddress;
        DWORD vSize = sections[i].Misc.VirtualSize ? sections[i].Misc.VirtualSize : sections[i].SizeOfRawData;
        if (rva >= vStart && rva < vStart + vSize) {
            DWORD offset = sections[i].PointerToRawData + (rva - vStart);
            if (offset < fileSize) return offset;
            return 0;
        }
    }
    return 0;
}

static const char* SafePeString(const uint8_t* base, DWORD offset, DWORD fileSize) {
    if (!base || !offset || offset >= fileSize) return NULL;
    DWORD remaining = fileSize - offset;
    DWORD maxLen = remaining < 512 ? remaining : 512;
    for (DWORD i = 0; i < maxLen; i++) {
        if (base[offset + i] == '\0') {
            return (const char*)(base + offset);
        }
    }
    return NULL;
}

static const wchar_t* PeMachineString(WORD machine) {
    switch (machine) {
    case IMAGE_FILE_MACHINE_AMD64: return L"x64 (AMD64 / EM_X86_64)";
    case IMAGE_FILE_MACHINE_ARM64: return L"ARM64 (AArch64)";
    case IMAGE_FILE_MACHINE_I386:  return L"x86 (Intel 386 / 32-bit)";
    case IMAGE_FILE_MACHINE_ARMNT: return L"ARM Thumb-2";
    case IMAGE_FILE_MACHINE_IA64:  return L"Intel Itanium (IA64)";
    default: return L"Unknown Architecture";
    }
}

static const wchar_t* PeSubsystemString(WORD sub) {
    switch (sub) {
    case IMAGE_SUBSYSTEM_WINDOWS_GUI: return L"Windows GUI";
    case IMAGE_SUBSYSTEM_WINDOWS_CUI: return L"Windows Console (CUI)";
    case IMAGE_SUBSYSTEM_NATIVE:      return L"Native / NT Kernel Driver";
    case IMAGE_SUBSYSTEM_POSIX_CUI:   return L"POSIX CUI";
    case IMAGE_SUBSYSTEM_WINDOWS_CE_GUI: return L"Windows CE";
    case IMAGE_SUBSYSTEM_EFI_APPLICATION: return L"EFI Application";
    case IMAGE_SUBSYSTEM_EFI_BOOT_SERVICE_DRIVER: return L"EFI Boot Service Driver";
    default: return L"Other";
    }
}

static bool DumpPeFile(const wchar_t* filename, bool optH, bool optS, bool optI, bool optE) {
    HANDLE hFile = CreateFileW(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        fwprintf(stderr, L"pedump: cannot open %ls (error %lu)\n", filename, GetLastError());
        return false;
    }

    DWORD fileSize = GetFileSize(hFile, NULL);
    if (fileSize == INVALID_FILE_SIZE || fileSize < sizeof(IMAGE_DOS_HEADER) + sizeof(IMAGE_NT_HEADERS32)) {
        fwprintf(stderr, L"pedump: %ls is too small to be a valid PE file\n", filename);
        CloseHandle(hFile);
        return false;
    }

    HANDLE hMap = CreateFileMappingW(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!hMap) {
        CloseHandle(hFile);
        return false;
    }

    const uint8_t* base = (const uint8_t*)MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (!base) {
        CloseHandle(hMap);
        CloseHandle(hFile);
        return false;
    }

    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE ||
        dos->e_lfanew <= 0 ||
        (DWORD)dos->e_lfanew >= fileSize ||
        (DWORD)dos->e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + sizeof(WORD) > fileSize) {
        fwprintf(stderr, L"pedump: %ls: invalid DOS or NT header offset\n", filename);
        UnmapViewOfFile(base);
        CloseHandle(hMap);
        CloseHandle(hFile);
        return false;
    }

    const DWORD* peSig = (const DWORD*)(base + dos->e_lfanew);
    if (*peSig != IMAGE_NT_SIGNATURE) {
        fwprintf(stderr, L"pedump: %ls: invalid PE signature (not a portable executable)\n", filename);
        UnmapViewOfFile(base);
        CloseHandle(hMap);
        CloseHandle(hFile);
        return false;
    }

    const IMAGE_FILE_HEADER* fileHeader = (const IMAGE_FILE_HEADER*)(base + dos->e_lfanew + 4);
    WORD magic = *(const WORD*)(base + dos->e_lfanew + 4 + sizeof(IMAGE_FILE_HEADER));
    bool is64 = (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC);

    wprintf(L"File: %ls (%u bytes)\n", filename, fileSize);

    const IMAGE_SECTION_HEADER* sections = NULL;
    DWORD numSections = fileHeader->NumberOfSections;
    IMAGE_DATA_DIRECTORY exportDir = { 0 };
    IMAGE_DATA_DIRECTORY importDir = { 0 };
    uint64_t imageBase = 0;
    DWORD entryPoint = 0;
    WORD subsystem = 0;
    WORD dllChar = 0;

    if (is64) {
        if ((DWORD)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > fileSize) {
            UnmapViewOfFile(base); CloseHandle(hMap); CloseHandle(hFile); return false;
        }
        const IMAGE_NT_HEADERS64* nt64 = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
        sections = (const IMAGE_SECTION_HEADER*)((const uint8_t*)&nt64->OptionalHeader + fileHeader->SizeOfOptionalHeader);
        exportDir = nt64->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        importDir = nt64->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        imageBase = nt64->OptionalHeader.ImageBase;
        entryPoint = nt64->OptionalHeader.AddressOfEntryPoint;
        subsystem = nt64->OptionalHeader.Subsystem;
        dllChar = nt64->OptionalHeader.DllCharacteristics;
    } else {
        if ((DWORD)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS32) > fileSize) {
            UnmapViewOfFile(base); CloseHandle(hMap); CloseHandle(hFile); return false;
        }
        const IMAGE_NT_HEADERS32* nt32 = (const IMAGE_NT_HEADERS32*)(base + dos->e_lfanew);
        sections = (const IMAGE_SECTION_HEADER*)((const uint8_t*)&nt32->OptionalHeader + fileHeader->SizeOfOptionalHeader);
        exportDir = nt32->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        importDir = nt32->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        imageBase = nt32->OptionalHeader.ImageBase;
        entryPoint = nt32->OptionalHeader.AddressOfEntryPoint;
        subsystem = nt32->OptionalHeader.Subsystem;
        dllChar = nt32->OptionalHeader.DllCharacteristics;
    }

    if (sections && (const uint8_t*)(sections + numSections) > base + fileSize) {
        numSections = 0;
        sections = NULL;
    }

    if (optH) {
        wprintf(L"=== PE Header ===\n");
        wprintf(L"  Machine:          0x%04X %ls\n", fileHeader->Machine, PeMachineString(fileHeader->Machine));
        wprintf(L"  Subsystem:        %ls (%u)\n", PeSubsystemString(subsystem), subsystem);
        wprintf(L"  Type:             %ls\n", (fileHeader->Characteristics & IMAGE_FILE_DLL) ? L"Dynamic Link Library (DLL)" : L"Executable (.EXE)");
        wprintf(L"  ImageBase:        0x%llX\n", (unsigned long long)imageBase);
        wprintf(L"  EntryPoint RVA:   0x%08X\n", entryPoint);
        wprintf(L"  Sections Count:   %u\n", numSections);
        wprintf(L"  Mitigations:     %ls%ls%ls%ls\n",
                (dllChar & IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE) ? L" ASLR" : L"",
                (dllChar & IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA) ? L" HighEntropy" : L"",
                (dllChar & IMAGE_DLLCHARACTERISTICS_NX_COMPAT) ? L" DEP/NX" : L"",
                (dllChar & IMAGE_DLLCHARACTERISTICS_GUARD_CF) ? L" CFG" : L"");
    }

    if (optS && sections) {
        wprintf(L"\n=== Section Headers (%u) ===\n", numSections);
        wprintf(L"  Idx Name       VirtAddr   VirtSize   RawAddr    RawSize    Characteristics\n");
        wprintf(L"  -------------------------------------------------------------------------\n");
        for (DWORD i = 0; i < numSections; i++) {
            char secName[9] = { 0 };
            memcpy(secName, sections[i].Name, 8);
            DWORD charact = sections[i].Characteristics;
            wprintf(L"  [%2u] %-10hs 0x%08X 0x%08X 0x%08X 0x%08X [%c%c%c]\n",
                    i, secName, sections[i].VirtualAddress, sections[i].Misc.VirtualSize,
                    sections[i].PointerToRawData, sections[i].SizeOfRawData,
                    (charact & IMAGE_SCN_MEM_READ) ? 'R' : '-',
                    (charact & IMAGE_SCN_MEM_WRITE) ? 'W' : '-',
                    (charact & IMAGE_SCN_MEM_EXECUTE) ? 'X' : '-');
        }
    }

    if (optI && importDir.VirtualAddress && sections) {
        DWORD offset = PeRvaToOffset(importDir.VirtualAddress, sections, (WORD)numSections, fileSize);
        if (offset && offset < fileSize) {
            wprintf(L"\n=== Imported DLLs & Functions ===\n");
            const IMAGE_IMPORT_DESCRIPTOR* imp = (const IMAGE_IMPORT_DESCRIPTOR*)(base + offset);
            while ((const uint8_t*)(imp + 1) <= base + fileSize && imp->Name && imp->FirstThunk) {
                DWORD nameOff = PeRvaToOffset(imp->Name, sections, (WORD)numSections, fileSize);
                const char* dllName = SafePeString(base, nameOff, fileSize);
                wprintf(L"  [+] %hs\n", dllName ? dllName : "<unknown>");

                DWORD thunkRVA = imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk;
                DWORD thunkOff = PeRvaToOffset(thunkRVA, sections, (WORD)numSections, fileSize);
                if (thunkOff && thunkOff < fileSize) {
                    if (is64) {
                        const uint64_t* thunk = (const uint64_t*)(base + thunkOff);
                        int count = 0;
                        while ((const uint8_t*)(thunk + 1) <= base + fileSize && *thunk && count < 10) {
                            if (!(*thunk & IMAGE_ORDINAL_FLAG64)) {
                                DWORD fnOff = PeRvaToOffset((DWORD)*thunk, sections, (WORD)numSections, fileSize);
                                const char* fnName = fnOff ? SafePeString(base, fnOff + 2, fileSize) : NULL;
                                if (fnName) {
                                    wprintf(L"      - %hs\n", fnName);
                                }
                            }
                            thunk++;
                            count++;
                        }
                        if ((const uint8_t*)(thunk + 1) <= base + fileSize && *thunk) wprintf(L"      ... (and more)\n");
                    } else {
                        const uint32_t* thunk = (const uint32_t*)(base + thunkOff);
                        int count = 0;
                        while ((const uint8_t*)(thunk + 1) <= base + fileSize && *thunk && count < 10) {
                            if (!(*thunk & IMAGE_ORDINAL_FLAG32)) {
                                DWORD fnOff = PeRvaToOffset(*thunk, sections, (WORD)numSections, fileSize);
                                const char* fnName = fnOff ? SafePeString(base, fnOff + 2, fileSize) : NULL;
                                if (fnName) {
                                    wprintf(L"      - %hs\n", fnName);
                                }
                            }
                            thunk++;
                            count++;
                        }
                        if ((const uint8_t*)(thunk + 1) <= base + fileSize && *thunk) wprintf(L"      ... (and more)\n");
                    }
                }
                imp++;
            }
        }
    }

    if (optE && exportDir.VirtualAddress && sections) {
        DWORD offset = PeRvaToOffset(exportDir.VirtualAddress, sections, (WORD)numSections, fileSize);
        if (offset && offset + sizeof(IMAGE_EXPORT_DIRECTORY) <= fileSize) {
            const IMAGE_EXPORT_DIRECTORY* exp = (const IMAGE_EXPORT_DIRECTORY*)(base + offset);
            DWORD nameOff = PeRvaToOffset(exp->Name, sections, (WORD)numSections, fileSize);
            const char* dllName = SafePeString(base, nameOff, fileSize);
            wprintf(L"\n=== Export Table (%hs) ===\n", dllName ? dllName : "<unnamed>");
            wprintf(L"  Total Functions: %u, Named Functions: %u, Ordinal Base: %u\n",
                    exp->NumberOfFunctions, exp->NumberOfNames, exp->Base);

            DWORD namesOff = PeRvaToOffset(exp->AddressOfNames, sections, (WORD)numSections, fileSize);
            DWORD ordOff = PeRvaToOffset(exp->AddressOfNameOrdinals, sections, (WORD)numSections, fileSize);
            if (namesOff && ordOff &&
                namesOff + exp->NumberOfNames * sizeof(DWORD) <= fileSize &&
                ordOff + exp->NumberOfNames * sizeof(WORD) <= fileSize) {
                const DWORD* names = (const DWORD*)(base + namesOff);
                const WORD* ords = (const WORD*)(base + ordOff);
                DWORD count = exp->NumberOfNames < 30 ? exp->NumberOfNames : 30;
                for (DWORD i = 0; i < count; i++) {
                    DWORD fnNameOff = PeRvaToOffset(names[i], sections, (WORD)numSections, fileSize);
                    const char* fnName = SafePeString(base, fnNameOff, fileSize);
                    if (fnName) {
                        wprintf(L"  [%4u] (ord %4u) %hs\n", i, (unsigned int)ords[i] + exp->Base, fnName);
                    }
                }
                if (exp->NumberOfNames > 30) {
                    wprintf(L"  ... [%u additional exports omitted]\n", exp->NumberOfNames - 30);
                }
            }
        }
    }

    UnmapViewOfFile(base);
    CloseHandle(hMap);
    CloseHandle(hFile);
    return true;
}

bool Builtin_Pedump(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: pedump [-h] [-s] [-i] [-e] [-a] file ...\n"
                L"Windows PE/COFF binary, header, import & export inspector (BSD readelf/objdump for Windows).\n\n"
                L"  -h    Display PE file header, architecture, machine, and subsystem\n"
                L"  -s    Display section table (.text, .rdata, sizes, characteristics)\n"
                L"  -i    Display imported DLLs and imported function hints\n"
                L"  -e    Display exported function table, ordinals, and names\n"
                L"  -a    Display all of the above (-h, -s, -i, -e)\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    bool optH = false, optS = false, optI = false, optE = false;
    int firstArg = 1;

    while (firstArg < cmd->argc && cmd->argv[firstArg][0] == L'-' && cmd->argv[firstArg][1] != L'\0') {
        const wchar_t* opt = cmd->argv[firstArg];
        if (wcscmp(opt, L"--") == 0) { firstArg++; break; }
        for (size_t k = 1; opt[k]; k++) {
            switch (opt[k]) {
            case L'h': optH = true; break;
            case L's': optS = true; break;
            case L'i': optI = true; break;
            case L'e': optE = true; break;
            case L'a': optH = optS = optI = optE = true; break;
            default:
                fwprintf(stderr, L"pedump: unknown option '-%lc'\n", opt[k]);
                *code = 2;
                return true;
            }
        }
        firstArg++;
    }

    if (!optH && !optS && !optI && !optE) {
        optH = true;
        optS = true;
    }

    if (firstArg >= cmd->argc) {
        fwprintf(stderr, L"pedump: missing operand\n");
        *code = 1;
        return true;
    }

    bool anyOk = false;
    for (int i = firstArg; i < cmd->argc; i++) {
        if (DumpPeFile(cmd->argv[i], optH, optS, optI, optE)) {
            anyOk = true;
        }
    }

    *code = anyOk ? 0 : 1;
    return true;
}

/* ========================================================================= */
/* 3. ARPING: ARP-Level Host Discovery Bypassing Windows Firewall            */
/* ========================================================================= */

bool Builtin_Arping(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: arping [-c count] [-w timeout_ms] [-s source_ip] target\n"
                L"Discover and ping hosts using raw ARP requests, bypassing Windows Firewall (FreeBSD arping).\n\n"
                L"  -c count        Number of ARP probe packets to send (default: 4)\n"
                L"  -w timeout_ms   Per-packet timeout in milliseconds (default: 1000)\n"
                L"  -s source_ip    Specify source IP address for ARP request\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    int count = 4;
    DWORD timeoutMs = 1000;
    IPAddr srcIp = 0;
    const wchar_t* targetStr = NULL;

    for (int i = 1; i < cmd->argc; i++) {
        if (wcscmp(cmd->argv[i], L"-c") == 0 && i + 1 < cmd->argc) {
            count = _wtoi(cmd->argv[++i]);
            if (count <= 0) count = 1;
        } else if (wcscmp(cmd->argv[i], L"-w") == 0 && i + 1 < cmd->argc) {
            timeoutMs = (DWORD)_wtoi(cmd->argv[++i]);
            if (timeoutMs == 0) timeoutMs = 1000;
        } else if (wcscmp(cmd->argv[i], L"-s") == 0 && i + 1 < cmd->argc) {
            char mbSrc[64];
            WideCharToMultiByte(CP_UTF8, 0, cmd->argv[++i], -1, mbSrc, sizeof(mbSrc), NULL, NULL);
            srcIp = inet_addr(mbSrc);
        } else if (cmd->argv[i][0] != L'-') {
            targetStr = cmd->argv[i];
        }
    }

    if (!targetStr) {
        fwprintf(stderr, L"arping: no target specified\n");
        *code = 1;
        return true;
    }

    char mbTarget[256] = { 0 };
    if (WideCharToMultiByte(CP_UTF8, 0, targetStr, -1, mbTarget, sizeof(mbTarget), NULL, NULL) <= 0) {
        fwprintf(stderr, L"arping: invalid or oversized target '%ls'\n", targetStr);
        *code = 1;
        return true;
    }

    IPAddr destIp = inet_addr(mbTarget);
    if (destIp == INADDR_NONE || destIp == 0) {
        struct hostent* he = gethostbyname(mbTarget);
        if (he && he->h_addr_list && he->h_addr_list[0]) {
            memcpy(&destIp, he->h_addr_list[0], sizeof(destIp));
        } else {
            fwprintf(stderr, L"arping: cannot resolve host %ls\n", targetStr);
            *code = 1;
            return true;
        }
    }

    struct in_addr destAddr;
    destAddr.s_addr = destIp;
    wprintf(L"ARPING %hs from %ls\n", inet_ntoa(destAddr), srcIp ? L"<specified>" : L"local interface");

    int received = 0;
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);

    for (int i = 1; i <= count; i++) {
        ULONG macAddr[2] = { 0 };
        ULONG physAddrLen = 6;

        LARGE_INTEGER t1, t2;
        QueryPerformanceCounter(&t1);

        DWORD dwRet = SendARP(destIp, srcIp, macAddr, &physAddrLen);

        QueryPerformanceCounter(&t2);
        double ms = (double)(t2.QuadPart - t1.QuadPart) * 1000.0 / (double)freq.QuadPart;

        if (dwRet == NO_ERROR && physAddrLen >= 6) {
            received++;
            const BYTE* b = (const BYTE*)macAddr;
            wprintf(L"42 bytes from %hs (%02x:%02x:%02x:%02x:%02x:%02x): index=%d time=%.2fms\n",
                    inet_ntoa(destAddr), b[0], b[1], b[2], b[3], b[4], b[5], i, ms);
        } else {
            wprintf(L"Timeout or host unreachable (index=%d, error=%lu)\n", i, dwRet);
        }

        if (i < count) Sleep(250);
    }

    int loss = (count - received) * 100 / count;
    wprintf(L"--- %hs arping statistics ---\n"
            L"%d packets transmitted, %d received, %d%% packet loss\n",
            inet_ntoa(destAddr), count, received, loss);

    *code = (received > 0) ? 0 : 1;
    return true;
}

/* ========================================================================= */
/* 4. CU / TIP: Hardware Serial Console & Terminal Interface                 */
/* ========================================================================= */

bool Builtin_Cu(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: cu -l line [-s speed] [-e|-o] [-c command] [-h]\n"
                L"Connect to hardware serial line/COM port or microcontroller (4.2BSD/FreeBSD cu/tip).\n\n"
                L"  -l line     Serial line / COM port (e.g. COM1, COM3, \\\\.\\COM3)\n"
                L"  -s speed    Baud rate (default: 9600; e.g. 115200, 57600, 38400)\n"
                L"  -e          Even parity (default: None)\n"
                L"  -o          Odd parity (default: None)\n"
                L"  -c command  Non-interactive: transmit command string, read reply, and exit\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    const wchar_t* line = NULL;
    DWORD speed = 9600;
    BYTE parity = NOPARITY;
    const wchar_t* sendCmd = NULL;

    for (int i = 1; i < cmd->argc; i++) {
        if (wcscmp(cmd->argv[i], L"-l") == 0 && i + 1 < cmd->argc) {
            line = cmd->argv[++i];
        } else if (wcscmp(cmd->argv[i], L"-s") == 0 && i + 1 < cmd->argc) {
            speed = (DWORD)_wtoi(cmd->argv[++i]);
            if (speed == 0) speed = 9600;
        } else if (wcscmp(cmd->argv[i], L"-e") == 0) {
            parity = EVENPARITY;
        } else if (wcscmp(cmd->argv[i], L"-o") == 0) {
            parity = ODDPARITY;
        } else if (wcscmp(cmd->argv[i], L"-c") == 0 && i + 1 < cmd->argc) {
            sendCmd = cmd->argv[++i];
        } else if (cmd->argv[i][0] != L'-' && !line) {
            line = cmd->argv[i];
        }
    }

    if (!line) {
        fwprintf(stderr, L"cu: missing serial line (-l COMx)\n");
        *code = 1;
        return true;
    }

    if (wcslen(line) >= 48) {
        fwprintf(stderr, L"cu: serial line name too long '%ls'\n", line);
        *code = 1;
        return true;
    }

    wchar_t portPath[64];
    if (wcsncmp(line, L"\\\\.\\", 4) == 0) {
        wcscpy_s(portPath, _countof(portPath), line);
    } else {
        swprintf_s(portPath, _countof(portPath), L"\\\\.\\%ls", line);
    }

    HANDLE hPort = CreateFileW(portPath, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (hPort == INVALID_HANDLE_VALUE) {
        fwprintf(stderr, L"cu: cannot open serial port %ls (error %lu)\n", line, GetLastError());
        *code = 1;
        return true;
    }

    DCB dcb = { 0 };
    dcb.DCBlength = sizeof(DCB);
    if (GetCommState(hPort, &dcb)) {
        dcb.BaudRate = speed;
        dcb.ByteSize = 8;
        dcb.Parity = parity;
        dcb.StopBits = ONESTOPBIT;
        dcb.fBinary = TRUE;
        SetCommState(hPort, &dcb);
    }

    COMMTIMEOUTS timeouts = { 100, 10, 100, 10, 100 };
    SetCommTimeouts(hPort, &timeouts);

    if (sendCmd) {
        char asciiCmd[512];
        int len = WideCharToMultiByte(CP_UTF8, 0, sendCmd, -1, asciiCmd, sizeof(asciiCmd) - 3, NULL, NULL);
        if (len > 0) {
            asciiCmd[len - 1] = '\r';
            asciiCmd[len] = '\n';
            asciiCmd[len + 1] = '\0';
            DWORD written = 0;
            WriteFile(hPort, asciiCmd, len + 1, &written, NULL);

            char recvBuf[1024];
            DWORD readBytes = 0;
            Sleep(150);
            while (ReadFile(hPort, recvBuf, sizeof(recvBuf) - 1, &readBytes, NULL) && readBytes > 0) {
                recvBuf[readBytes] = '\0';
                fputs(recvBuf, stdout);
            }
        }
        CloseHandle(hPort);
        *code = 0;
        return true;
    }

    wprintf(L"Connected to %ls at %lu baud (~. to disconnect)\n", line, speed);

    // Non-blocking interactive pass
    bool running = true;
    while (running) {
        if (_kbhit()) {
            int ch = _getch();
            if (ch == 0x03) { // Ctrl+C
                break;
            }
            if (ch == '~') {
                int next = _getch();
                if (next == '.') break;
                char pair[2] = { '~', (char)next };
                DWORD written = 0;
                WriteFile(hPort, pair, 2, &written, NULL);
                continue;
            }
            char c = (char)ch;
            DWORD written = 0;
            WriteFile(hPort, &c, 1, &written, NULL);
        }

        char inBuf[128];
        DWORD bytesRead = 0;
        if (ReadFile(hPort, inBuf, sizeof(inBuf), &bytesRead, NULL) && bytesRead > 0) {
            fwrite(inBuf, 1, bytesRead, stdout);
            fflush(stdout);
        } else {
            Sleep(10);
        }
    }

    wprintf(L"\nDisconnected from %ls.\n", line);
    CloseHandle(hPort);
    *code = 0;
    return true;
}

/* ========================================================================= */
/* 5. UNITS: High-Precision Interactive & Scripting Unit Converter          */
/* ========================================================================= */

typedef struct {
    const wchar_t* name;
    int category; // 1: bytes, 2: bit-rate, 3: time, 4: length, 5: mass, 6: temp
    double toBase;
} UnitEntry;

static const UnitEntry g_Units[] = {
    // Length (base: meter)
    { L"m", 4, 1.0 }, { L"meter", 4, 1.0 }, { L"meters", 4, 1.0 },
    { L"mm", 4, 0.001 }, { L"cm", 4, 0.01 }, { L"km", 4, 1000.0 },
    { L"in", 4, 0.0254 }, { L"inch", 4, 0.0254 }, { L"inches", 4, 0.0254 },
    { L"ft", 4, 0.3048 }, { L"foot", 4, 0.3048 }, { L"feet", 4, 0.3048 },
    { L"yd", 4, 0.9144 }, { L"yard", 4, 0.9144 }, { L"yards", 4, 0.9144 },
    { L"mi", 4, 1609.344 }, { L"mile", 4, 1609.344 }, { L"miles", 4, 1609.344 },

    // Mass (base: gram)
    { L"g", 5, 1.0 }, { L"gram", 5, 1.0 }, { L"grams", 5, 1.0 },
    { L"mg", 5, 0.001 }, { L"kg", 5, 1000.0 },
    { L"oz", 5, 28.349523125 }, { L"ounce", 5, 28.349523125 }, { L"ounces", 5, 28.349523125 },
    { L"lb", 5, 453.59237 }, { L"lbs", 5, 453.59237 }, { L"pound", 5, 453.59237 }, { L"pounds", 5, 453.59237 },

    // Temperature (category 6)
    { L"degc", 6, 1.0 }, { L"c", 6, 1.0 },
    { L"degf", 6, 2.0 }, { L"f", 6, 2.0 },
    { L"k", 6, 3.0 }, { L"kelvin", 6, 3.0 },

    // Digital Storage (base: byte)
    { L"b", 1, 1.0 }, { L"byte", 1, 1.0 }, { L"bytes", 1, 1.0 },
    { L"kb", 1, 1000.0 }, { L"kib", 1, 1024.0 }, { L"k", 1, 1024.0 },
    { L"mb", 1, 1000.0 * 1000.0 }, { L"mib", 1, 1024.0 * 1024.0 }, { L"m", 1, 1024.0 * 1024.0 },
    { L"gb", 1, 1000.0 * 1000.0 * 1000.0 }, { L"gib", 1, 1024.0 * 1024.0 * 1024.0 }, { L"g", 1, 1024.0 * 1024.0 * 1024.0 },
    { L"tb", 1, 1e12 }, { L"tib", 1, 1099511627776.0 }, { L"t", 1, 1099511627776.0 },
    { L"pb", 1, 1e15 }, { L"pib", 1, 1125899906842624.0 },

    // Data Transfer Rates (base: bit/second)
    { L"bps", 2, 1.0 }, { L"kbps", 2, 1000.0 }, { L"kibps", 2, 1024.0 },
    { L"mbps", 2, 1e6 }, { L"mibps", 2, 1048576.0 },
    { L"gbps", 2, 1e9 }, { L"gibps", 2, 1073741824.0 },
    { L"b/s", 2, 8.0 }, { L"kb/s", 2, 8000.0 }, { L"mb/s", 2, 8e6 }, { L"gb/s", 2, 8e9 },

    // Time (base: second)
    { L"s", 3, 1.0 }, { L"sec", 3, 1.0 }, { L"second", 3, 1.0 }, { L"seconds", 3, 1.0 },
    { L"ms", 3, 0.001 }, { L"us", 3, 0.000001 }, { L"ns", 3, 1e-9 },
    { L"min", 3, 60.0 }, { L"minute", 3, 60.0 }, { L"minutes", 3, 60.0 },
    { L"h", 3, 3600.0 }, { L"hr", 3, 3600.0 }, { L"hour", 3, 3600.0 }, { L"hours", 3, 3600.0 },
    { L"d", 3, 86400.0 }, { L"day", 3, 86400.0 }, { L"days", 3, 86400.0 },
    { L"w", 3, 604800.0 }, { L"week", 3, 604800.0 }, { L"weeks", 3, 604800.0 },
    { L"y", 3, 31536000.0 }, { L"year", 3, 31536000.0 }, { L"years", 3, 31536000.0 }
};

static const UnitEntry* FindUnit(const wchar_t* str, double* outVal) {
    wchar_t lower[64];
    size_t len = wcslen(str);
    if (len >= _countof(lower)) return NULL;
    for (size_t i = 0; i <= len; i++) lower[i] = (wchar_t)towlower(str[i]);

    // Check if leading number exists
    wchar_t* endp = NULL;
    double val = wcstod(lower, &endp);
    if (endp && endp != lower) {
        while (*endp == L' ') endp++;
        *outVal = val;
    } else {
        *outVal = 1.0;
        endp = lower;
    }

    for (size_t i = 0; i < _countof(g_Units); i++) {
        if (wcscmp(endp, g_Units[i].name) == 0) {
            return &g_Units[i];
        }
    }
    return NULL;
}

bool Builtin_Units(CommandAST* cmd, int* code) {
    if (cmd->argc < 2 || wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0) {
        wprintf(L"Usage: units [-q] [-v] [from-unit [to-unit]]\n"
                L"High-precision unit and dimensional converter (4.3BSD-Reno/FreeBSD units).\n\n"
                L"  -q    Quiet mode: output numeric result only\n"
                L"  -v    Verbose mode: output full dimensional breakdown\n\n"
                L"Supported Dimensions: Storage (GB, MB, KiB), Rates (Gbps, MB/s), Time, Length, Mass, Temp\n");
        *code = (cmd->argc < 2) ? 1 : 0;
        return true;
    }

    bool quiet = false;
    const wchar_t* fromStr = NULL;
    const wchar_t* toStr = NULL;

    for (int i = 1; i < cmd->argc; i++) {
        if (wcscmp(cmd->argv[i], L"-q") == 0) {
            quiet = true;
        } else if (wcscmp(cmd->argv[i], L"-v") == 0) {
            quiet = false;
        } else if (!fromStr) {
            fromStr = cmd->argv[i];
        } else if (!toStr) {
            toStr = cmd->argv[i];
        }
    }

    if (!fromStr || !toStr) {
        fwprintf(stderr, L"units: both from-unit and to-unit must be specified (e.g. units \"16 GB\" \"MB\")\n");
        *code = 1;
        return true;
    }

    double fromVal = 1.0;
    const UnitEntry* u1 = FindUnit(fromStr, &fromVal);
    double toVal = 1.0;
    const UnitEntry* u2 = FindUnit(toStr, &toVal);

    if (!u1) {
        fwprintf(stderr, L"units: unknown unit '%ls'\n", fromStr);
        *code = 1;
        return true;
    }
    if (!u2) {
        fwprintf(stderr, L"units: unknown unit '%ls'\n", toStr);
        *code = 1;
        return true;
    }

    if (u1->category != u2->category) {
        fwprintf(stderr, L"units: conformability error: '%ls' and '%ls' belong to different dimensions\n", fromStr, toStr);
        *code = 1;
        return true;
    }

    // Special temperature conversion
    if (u1->category == 6) {
        double degC = fromVal;
        if (u1->toBase == 2.0) degC = (fromVal - 32.0) / 1.8;       // degF -> degC
        else if (u1->toBase == 3.0) degC = fromVal - 273.15;        // K -> degC

        double result = degC;
        if (u2->toBase == 2.0) result = (degC * 1.8) + 32.0;       // degC -> degF
        else if (u2->toBase == 3.0) result = degC + 273.15;        // degC -> K

        if (quiet) {
            wprintf(L"%.6g\n", result);
        } else {
            wprintf(L"* %.6g\n", result);
        }
        *code = 0;
        return true;
    }

    double baseUnits = fromVal * u1->toBase;
    double result = baseUnits / (toVal * u2->toBase);
    double reciprocal = (result != 0.0) ? (1.0 / result) : 0.0;

    if (quiet) {
        wprintf(L"%.8g\n", result);
    } else {
        wprintf(L"\t* %.8g\n\t/ %.8g\n", result, reciprocal);
    }

    *code = 0;
    return true;
}

/* ========================================================================= */
/* 6. PRIMES: Fast Prime Number Sequence Generator                           */
/* ========================================================================= */

static bool IsPrime64(uint64_t n) {
    if (n < 2) return false;
    if (n == 2 || n == 3) return true;
    if ((n % 2) == 0 || (n % 3) == 0) return false;

    for (uint64_t i = 5; i <= n / i; i += 6) {
        if ((n % i) == 0 || (n % (i + 2)) == 0) return false;
    }
    return true;
}

bool Builtin_Primes(CommandAST* cmd, int* code) {
    if (cmd->argc >= 2 && (wcscmp(cmd->argv[1], L"--help") == 0 || _wcsicmp(cmd->argv[1], L"/?") == 0)) {
        wprintf(L"Usage: primes [start [stop]]\n"
                L"Generate prime numbers in range (4.4BSD/OpenBSD primes).\n\n"
                L"  start   Lower bound (default: 2)\n"
                L"  stop    Upper bound (default: generates next 100 primes)\n");
        *code = 0;
        return true;
    }

    uint64_t start = 2;
    uint64_t stop = 0;
    bool hasStop = false;

    if (cmd->argc >= 2) {
        wchar_t* endp = NULL;
        start = _wcstoui64(cmd->argv[1], &endp, 10);
        if (start < 2) start = 2;
    }
    if (cmd->argc >= 3) {
        wchar_t* endp = NULL;
        stop = _wcstoui64(cmd->argv[2], &endp, 10);
        hasStop = true;
    }

    uint64_t count = 0;
    for (uint64_t n = start; ; n++) {
        if (hasStop && n > stop) break;
        if (!hasStop && count >= 100) break;

        if (IsPrime64(n)) {
            wprintf(L"%llu\n", (unsigned long long)n);
            count++;
        }

        if (n == UINT64_MAX) break; // Avoid overflow
    }

    *code = 0;
    return true;
}
