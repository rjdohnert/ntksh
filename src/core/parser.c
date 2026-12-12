#include <ksh/common.h>
#include <ksh/ast.h>
#include <ksh/ksh.h>
#include <ksh/builtins.h>
#include <ksh/help.h>

bool CommandAST_PushArg(CommandAST* cmd, wchar_t* arg) {
    if (!cmd) return false;
    if (cmd->argc + 1 >= cmd->arg_cap) {
        int newCap = cmd->arg_cap > 0 ? cmd->arg_cap * 2 : 32;
        wchar_t** newArgv = (wchar_t**)realloc(
            cmd->argv_owned ? cmd->argv : NULL,
            (size_t)newCap * sizeof(wchar_t*));
        if (!newArgv) return false;
        if (!cmd->argv_owned && cmd->argv && cmd->argc > 0) {
            memcpy(newArgv, cmd->argv, (size_t)cmd->argc * sizeof(wchar_t*));
        }
        cmd->argv = newArgv;
        cmd->arg_cap = newCap;
        cmd->argv_owned = true;
    }
    cmd->argv[cmd->argc++] = arg;
    cmd->argv[cmd->argc] = NULL;
    return true;
}

void FreeAST(CommandAST* cmd) {
    if (!cmd) return;
    KshArena* arena = cmd->arena;
    CommandAST* curr = cmd;
    while (curr) {
        CommandAST* next = curr->next_in_pipeline;
        if (curr->in_redirect && curr->is_temp_in_redirect) {
            Ksh_DeleteFile(curr->in_redirect);
        }
        if (curr->argv_owned) {
            free(curr->argv);
            curr->argv = NULL;
        }
        if (!arena) {
            for (int i = 0; i < curr->argc; i++) {
                if (curr->argv) free(curr->argv[i]);
            }
            if (curr->in_redirect) free(curr->in_redirect);
            if (curr->out_redirect) free(curr->out_redirect);
            if (curr->err_redirect) free(curr->err_redirect);
            for (int fd = 0; fd < KSH_FD_COUNT; fd++) {
                free(curr->fds[fd].path);
            }
            free(curr);
        }
        curr = next;
    }
    if (arena) {
        KshArena_Destroy(arena);
    }
}

static bool AppendWideChar(wchar_t** buf, size_t* cap, size_t* len, wchar_t c) {
    if (*len + 2 > *cap) {
        size_t nextCap = *cap ? (*cap * 2) : 256;
        while (nextCap < *len + 2) nextCap *= 2;
        wchar_t* next = (wchar_t*)realloc(*buf, nextCap * sizeof(wchar_t));
        if (!next) return false;
        *buf = next;
        *cap = nextCap;
    }
    (*buf)[(*len)++] = c;
    (*buf)[*len] = L'\0';
    return true;
}

static wchar_t* ParseRawRedirectionWord(const wchar_t* line, size_t* position) {
    wchar_t* path = NULL;
    size_t cap = 0;
    size_t used = 0;
    wchar_t quote = L'\0';
    size_t i = *position;
    while (line[i] == L' ' || line[i] == L'\t') i++;
    while (line[i]) {
        wchar_t current = line[i];
        if (!quote && (iswspace(current) || current == L'|' ||
                current == L'<' || current == L'>'))
            break;
        if (current == L'\\' && quote != L'\'') {
            if (!line[i + 1]) { free(path); return NULL; }
            if (!AppendWideChar(&path, &cap, &used, current)) { free(path); return NULL; }
            if (!AppendWideChar(&path, &cap, &used, line[i + 1])) { free(path); return NULL; }
            i += 2;
            continue;
        }
        if (current == L'\'' && quote != L'"') {
            quote = quote == L'\'' ? L'\0' : L'\'';
            if (!AppendWideChar(&path, &cap, &used, current)) { free(path); return NULL; }
            i++;
            continue;
        }
        if (current == L'"' && quote != L'\'') {
            quote = quote == L'"' ? L'\0' : L'"';
            if (!AppendWideChar(&path, &cap, &used, current)) { free(path); return NULL; }
            i++;
            continue;
        }
        if (!AppendWideChar(&path, &cap, &used, current)) { free(path); return NULL; }
        i++;
    }
    if (quote || !used || !path) { free(path); return NULL; }
    *position = i;
    return path;
}

static wchar_t* ExpandRedirectionFilename(IParser* self, const wchar_t* rawFile) {
    if (!rawFile) return NULL;
    self->env->escapeExpansions = true;
    wchar_t* expanded = self->env->Expand(self->env, rawFile);
    self->env->escapeExpansions = false;
    if (!expanded || self->env->expansionError) {
        free(expanded);
        return NULL;
    }
    wchar_t* path = NULL;
    size_t cap = 0;
    size_t used = 0;
    wchar_t quote = L'\0';
    for (size_t i = 0; expanded[i]; i++) {
        wchar_t c = expanded[i];
        if (c == L'\\' && quote != L'\'' && expanded[i + 1]) {
            wchar_t next = expanded[i + 1];
            if (quote == L'"' && next != L'"' && next != L'\\' && next != L'$' && next != L'`') {
                if (!AppendWideChar(&path, &cap, &used, c)) { free(path); free(expanded); return NULL; }
                continue;
            }
            if (!AppendWideChar(&path, &cap, &used, next)) { free(path); free(expanded); return NULL; }
            i++;
            continue;
        }
        if (c == L'\'' && quote != L'"') { quote = (quote == L'\'') ? L'\0' : L'\''; continue; }
        if (c == L'"' && quote != L'\'') { quote = (quote == L'"') ? L'\0' : L'"'; continue; }
        if (!AppendWideChar(&path, &cap, &used, c)) { free(path); free(expanded); return NULL; }
    }
    free(expanded);
    if (!path || !used) { free(path); return NULL; }
    if (path[0] == L'/' && iswalpha(path[1]) && (path[2] == L'/' || path[2] == L'\\')) {
        wchar_t drive = (wchar_t)towupper(path[1]);
        path[0] = drive;
        path[1] = L':';
        path[2] = L'\\';
        for (wchar_t* p = path + 3; *p; ++p) {
            if (*p == L'/') *p = L'\\';
        }
    }
    return path;
}

static wchar_t* ParseRedirectionFilename(IParser* self, const wchar_t* line, size_t* position) {
    wchar_t* raw = ParseRawRedirectionWord(line, position);
    if (!raw) return NULL;
    wchar_t* res = ExpandRedirectionFilename(self, raw);
    free(raw);
    return res;
}

static void TranslateDrivePathInPlace(wchar_t* token, size_t cap) {
    (void)cap;
    if (!token) return;
    if (token[0] == L'/' && iswalpha(token[1]) &&
        (token[2] == L'/' || token[2] == L'\\')) {
        token[0] = (wchar_t)towupper(token[1]);
        token[1] = L':';
        token[2] = L'\\';
        for (wchar_t* p = token + 3; *p; ++p) {
            if (*p == L'/') *p = L'\\';
        }
    }
}

static bool HasWildcardPattern(const wchar_t* str) {
    if (!str) return false;
    for (const wchar_t* p = str; *p; p++) {
        if (*p == L'*' || *p == L'?') return true;
        if (*p == L'[' && wcschr(p + 1, L']')) return true;
        if ((*p == L'@' || *p == L'!' || *p == L'+' || *p == L'?' || *p == L'*') && p[1] == L'(') return true;
    }
    return false;
}

static int GlobSortCompare(const void* a, const void* b) {
    return _wcsicmp(*(const wchar_t**)a, *(const wchar_t**)b);
}

static bool PushTokenWithGlob(IParser* self, KshArena* arena, CommandAST* curr,
    const wchar_t* rawTok, bool token_was_quoted, bool in_test) {
    wchar_t* token = SafeStrDup(rawTok ? rawTok : L"");
    if (!token) return false;
    TranslateDrivePathInPlace(token, wcslen(token) + 1);
    bool globbingOff = in_test || (self->env->shell && self->env->shell->noglob);
    bool hasWildcard = (!globbingOff && !token_was_quoted && HasWildcardPattern(token));
    bool expandedGlob = false;
    if (hasWildcard) {
        wchar_t dirPrefix[KSH_PATH_MAX] = {0};
        const wchar_t* lastSlash = wcsrchr(token, L'\\');
        if (!lastSlash) lastSlash = wcsrchr(token, L'/');
        const wchar_t* patternLeaf = token;
        if (lastSlash) {
            size_t dlen = (size_t)(lastSlash - token + 1);
            if (dlen < _countof(dirPrefix)) {
                wcsncpy_s(dirPrefix, _countof(dirPrefix), token, dlen);
                patternLeaf = lastSlash + 1;
            }
        }
        wchar_t searchQuery[KSH_PATH_MAX];
        if (swprintf_s(searchQuery, _countof(searchQuery), L"%ls*", dirPrefix[0] ? dirPrefix : L"") >= 0) {
            WIN32_FIND_DATAW wfd;
            HANDLE hF = FindFirstFileW(searchQuery, &wfd);
            if (hF != INVALID_HANDLE_VALUE) {
                wchar_t** matches = NULL;
                int matchCount = 0;
                int matchCap = 0;
                do {
                    if (wcscmp(wfd.cFileName, L".") == 0 || wcscmp(wfd.cFileName, L"..") == 0) continue;
                    if (wfd.cFileName[0] == L'.' && patternLeaf[0] != L'.') continue;
                    if (CasePatternMatch(patternLeaf, wfd.cFileName)) {
                        wchar_t full[KSH_PATH_MAX];
                        if (swprintf_s(full, _countof(full), L"%ls%ls", dirPrefix, wfd.cFileName) >= 0) {
                            if (matchCount >= matchCap) {
                                int nextCap = matchCap ? matchCap * 2 : 32;
                                wchar_t** grown = (wchar_t**)realloc(matches, (size_t)nextCap * sizeof(wchar_t*));
                                if (!grown) break;
                                matches = grown;
                                matchCap = nextCap;
                            }
                            wchar_t* dupMatch = KshArena_StrDup(arena, full);
                            if (dupMatch) matches[matchCount++] = dupMatch;
                        }
                    }
                } while (FindNextFileW(hF, &wfd));
                FindClose(hF);
                if (matchCount > 0) {
                    qsort(matches, matchCount, sizeof(wchar_t*), GlobSortCompare);
                    for (int m = 0; m < matchCount; m++) {
                        if (!CommandAST_PushArg(curr, matches[m])) {
                            free(matches);
                            free(token);
                            return false;
                        }
                        expandedGlob = true;
                    }
                }
                free(matches);
            }
        }
    }
    if (!expandedGlob) {
        wchar_t* dupTok = KshArena_StrDup(arena, token);
        free(token);
        if (!dupTok || !CommandAST_PushArg(curr, dupTok))
            return false;
        return true;
    }
    free(token);
    return true;
}

static bool PushExpandedToken(IParser* self, KshArena* arena, CommandAST* curr,
    const wchar_t* tok, bool token_was_quoted, bool in_test, int depth) {
    if (depth < 8 && !token_was_quoted && !in_test) {
        /* Find first valid brace group {...} with top-level ',' or '..' sequence */
        size_t len = wcslen(tok);
        for (size_t start = 0; start < len; start++) {
            if (tok[start] != L'{') continue;
            int bdepth = 0;
            bool hasComma = false;
            size_t end = start;
            for (; end < len; end++) {
                if (tok[end] == L'{') bdepth++;
                else if (tok[end] == L'}') {
                    bdepth--;
                    if (bdepth == 0) break;
                } else if (bdepth == 1 && tok[end] == L',') {
                    hasComma = true;
                }
            }
            if (bdepth != 0 || end >= len) continue;
            size_t innerLen = end - start - 1;
            if (hasComma) {
                size_t pfxLen = start;
                const wchar_t* suffix = tok + end + 1;
                size_t segStart = start + 1;
                bdepth = 0;
                for (size_t k = start + 1; k <= end; k++) {
                    if (k < end && tok[k] == L'{') bdepth++;
                    else if (k < end && tok[k] == L'}') bdepth--;
                    else if ((k == end) || (bdepth == 0 && tok[k] == L',')) {
                        size_t itemLen = k - segStart;
                        size_t sfxLen = wcslen(suffix);
                        wchar_t* combined = (wchar_t*)malloc((pfxLen + itemLen + sfxLen + 1) * sizeof(wchar_t));
                        if (!combined) return false;
                        if (pfxLen) memcpy(combined, tok, pfxLen * sizeof(wchar_t));
                        if (itemLen) memcpy(combined + pfxLen, tok + segStart, itemLen * sizeof(wchar_t));
                        memcpy(combined + pfxLen + itemLen, suffix, (sfxLen + 1) * sizeof(wchar_t));
                        bool ok = PushExpandedToken(self, arena, curr, combined, false, in_test, depth + 1);
                        free(combined);
                        if (!ok) return false;
                        segStart = k + 1;
                    }
                }
                return true;
            }
            /* Check for sequence {A..B} or {A..B..S} */
            if (innerLen >= 4) {
                wchar_t inner[256];
                if (innerLen < _countof(inner)) {
                    memcpy(inner, tok + start + 1, innerLen * sizeof(wchar_t));
                    inner[innerLen] = L'\0';
                    wchar_t* dot1 = wcsstr(inner, L"..");
                    if (dot1 && dot1 > inner) {
                        *dot1 = L'\0';
                        wchar_t* second = dot1 + 2;
                        wchar_t* dot2 = wcsstr(second, L"..");
                        wchar_t* third = NULL;
                        if (dot2) {
                            *dot2 = L'\0';
                            third = dot2 + 2;
                        }
                        if (*second && (!third || *third)) {
                            wchar_t* e1 = NULL;
                            wchar_t* e2 = NULL;
                            wchar_t* e3 = NULL;
                            long long v1 = wcstoll(inner, &e1, 10);
                            long long v2 = wcstoll(second, &e2, 10);
                            long long step = third ? wcstoll(third, &e3, 10) : 0;
                            if (*e1 == L'\0' && *e2 == L'\0' && (!third || (*e3 == L'\0' && step != 0))) {
                                if (!third) step = (v1 <= v2) ? 1 : -1;
                                if ((v1 <= v2 && step > 0) || (v1 >= v2 && step < 0)) {
                                    int padWidth = 0;
                                    size_t l1 = wcslen(inner), l2 = wcslen(second);
                                    if ((l1 > 1 && (inner[0] == L'0' || (inner[0] == L'-' && inner[1] == L'0'))) ||
                                        (l2 > 1 && (second[0] == L'0' || (second[0] == L'-' && second[1] == L'0')))) {
                                        padWidth = (int)(l1 > l2 ? l1 : l2);
                                    }
                                    size_t pfxLen = start;
                                    const wchar_t* suffix = tok + end + 1;
                                    size_t sfxLen = wcslen(suffix);
                                    int emitted = 0;
                                    for (long long cur = v1;
                                         (step > 0 ? cur <= v2 : cur >= v2) && emitted < 65536;
                                         cur += step, emitted++) {
                                        wchar_t nbuf[64];
                                        if (padWidth > 0) swprintf_s(nbuf, _countof(nbuf), L"%0*lld", padWidth, cur);
                                        else swprintf_s(nbuf, _countof(nbuf), L"%lld", cur);
                                        size_t nlen = wcslen(nbuf);
                                        wchar_t* combined = (wchar_t*)malloc((pfxLen + nlen + sfxLen + 1) * sizeof(wchar_t));
                                        if (!combined) return false;
                                        if (pfxLen) memcpy(combined, tok, pfxLen * sizeof(wchar_t));
                                        memcpy(combined + pfxLen, nbuf, nlen * sizeof(wchar_t));
                                        memcpy(combined + pfxLen + nlen, suffix, (sfxLen + 1) * sizeof(wchar_t));
                                        bool ok = PushExpandedToken(self, arena, curr, combined, false, in_test, depth + 1);
                                        free(combined);
                                        if (!ok) return false;
                                    }
                                    return true;
                                }
                            } else if (wcslen(inner) == 1 && wcslen(second) == 1 &&
                                       iswalpha(inner[0]) && iswalpha(second[0]) &&
                                       (!third || (*e3 == L'\0' && step != 0))) {
                                wchar_t c1 = inner[0], c2 = second[0];
                                if (!third) step = (c1 <= c2) ? 1 : -1;
                                if ((c1 <= c2 && step > 0) || (c1 >= c2 && step < 0)) {
                                    size_t pfxLen = start;
                                    const wchar_t* suffix = tok + end + 1;
                                    size_t sfxLen = wcslen(suffix);
                                    int emitted = 0;
                                    for (int cur = (int)c1;
                                         (step > 0 ? cur <= (int)c2 : cur >= (int)c2) && emitted < 65536;
                                         cur += (int)step, emitted++) {
                                        wchar_t cbuf[2] = { (wchar_t)cur, L'\0' };
                                        wchar_t* combined = (wchar_t*)malloc((pfxLen + 1 + sfxLen + 1) * sizeof(wchar_t));
                                        if (!combined) return false;
                                        if (pfxLen) memcpy(combined, tok, pfxLen * sizeof(wchar_t));
                                        combined[pfxLen] = cbuf[0];
                                        memcpy(combined + pfxLen + 1, suffix, (sfxLen + 1) * sizeof(wchar_t));
                                        bool ok = PushExpandedToken(self, arena, curr, combined, false, in_test, depth + 1);
                                        free(combined);
                                        if (!ok) return false;
                                    }
                                    return true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return PushTokenWithGlob(self, arena, curr, tok, token_was_quoted, in_test);
}

static wchar_t** s_heredocPaths;
static size_t s_heredocCount;

void Ksh_HeredocRegister(const wchar_t* path) {
    wchar_t** grown = (wchar_t**)realloc(s_heredocPaths, (s_heredocCount + 1) * sizeof(wchar_t*));
    if (!grown) return;
    s_heredocPaths = grown;
    if ((s_heredocPaths[s_heredocCount] = SafeStrDup(path)) != NULL) s_heredocCount++;
}

void Ksh_HeredocUnregister(const wchar_t* path) {
    for (size_t k = 0; k < s_heredocCount; k++) {
        if (_wcsicmp(s_heredocPaths[k], path) == 0) {
            free(s_heredocPaths[k]);
            s_heredocPaths[k] = s_heredocPaths[--s_heredocCount];
            return;
        }
    }
}

static bool HeredocIsRegistered(const wchar_t* path) {
    for (size_t k = 0; k < s_heredocCount; k++)
        if (_wcsicmp(s_heredocPaths[k], path) == 0) return true;
    return false;
}

/* Expands a registered here-document body into a new temp file; returns its path or NULL. */
static wchar_t* HeredocExpandToTemp(IEnvironment* env, const wchar_t* path) {
    FILE* in = NULL;
    char* raw = NULL;
    wchar_t* text = NULL;
    wchar_t* expanded = NULL;
    wchar_t* result = NULL;
    long size;
    if (_wfopen_s(&in, path, L"rb") != 0 || !in) return NULL;
    if (fseek(in, 0, SEEK_END) == 0 && (size = ftell(in)) >= 0 && fseek(in, 0, SEEK_SET) == 0 &&
        (raw = (char*)malloc((size_t)size + 1)) != NULL && fread(raw, 1, (size_t)size, in) == (size_t)size) {
        int wlen = MultiByteToWideChar(CP_UTF8, 0, raw, (int)size, NULL, 0);
        text = (wchar_t*)malloc(((size_t)wlen + 1) * sizeof(wchar_t));
        if (text) {
            MultiByteToWideChar(CP_UTF8, 0, raw, (int)size, text, wlen);
            text[wlen] = L'\0';
            env->heredocMode = true;
            expanded = env->Expand(env, text);
            env->heredocMode = false;
        }
    }
    fclose(in);
    if (expanded) {
        wchar_t tempFile[MAX_PATH];
        FILE* out = NULL;
        int u8len = WideCharToMultiByte(CP_UTF8, 0, expanded, -1, NULL, 0, NULL, NULL);
        char* u8 = u8len > 0 ? (char*)malloc((size_t)u8len) : NULL;
        if (u8 && Ksh_CreateTempFile(L"khx", tempFile, MAX_PATH)) {
            if (_wfopen_s(&out, tempFile, L"wb") == 0 && out) {
                WideCharToMultiByte(CP_UTF8, 0, expanded, -1, u8, u8len, NULL, NULL);
                fwrite(u8, 1, (size_t)u8len - 1, out);
                fclose(out);
                result = SafeStrDup(tempFile);
                if (!result) _wremove(tempFile);
            } else {
                _wremove(tempFile);
            }
        }
        free(u8);
    }
    free(expanded);
    free(text);
    free(raw);
    return result;
}

static bool CommandHasRedirect(const CommandAST* cmd) {
    if (cmd->out_redirect || cmd->err_redirect || cmd->in_redirect) return true;
    for (int fd = 0; fd < KSH_FD_COUNT; fd++) {
        if (cmd->fds[fd].kind != FD_REDIRECT_NONE) return true;
    }
    return false;
}

static void SetFdRedirect(CommandAST* cmd, int fd, FdRedirectKind kind,
    wchar_t* path, int dupFrom) {
    if (fd < 0 || fd >= KSH_FD_COUNT) {
        if (!cmd->arena) free(path);
        return;
    }
    if (!cmd->arena) free(cmd->fds[fd].path);
    cmd->fds[fd].kind = kind;
    cmd->fds[fd].path = path;
    cmd->fds[fd].dupFrom = dupFrom;
}

static bool CopyBalancedSubst(const wchar_t* line, size_t len, size_t* idx,
    wchar_t** tok, size_t* cap, size_t* tk_len, wchar_t openCh, wchar_t closeCh) {
    int depth = 1;
    wchar_t subQuote = L'\0';
    if (!AppendWideChar(tok, cap, tk_len, openCh)) return false;
    (*idx)++;
    while (*idx < len && depth > 0) {
        wchar_t ch = line[*idx];
        if (ch == L'\\' && subQuote != L'\'' && *idx + 1 < len) {
            if (!AppendWideChar(tok, cap, tk_len, ch)) return false;
            if (!AppendWideChar(tok, cap, tk_len, line[*idx + 1])) return false;
            (*idx) += 2;
            continue;
        }
        if (subQuote) {
            if (ch == subQuote) subQuote = L'\0';
        } else {
            if (ch == L'\'' || ch == L'"') subQuote = ch;
            else if (ch == openCh) depth++;
            else if (ch == closeCh) depth--;
        }
        if (!AppendWideChar(tok, cap, tk_len, ch)) return false;
        (*idx)++;
    }
    if (depth != 0) return false;
    (*idx)--; /* Caller's loop will i++ */
    return true;
}

static bool ExpandRawWordAndPush(IParser* self, KshArena* arena, CommandAST* curr,
    const wchar_t* rawWord, bool in_test) {
    self->env->escapeExpansions = true;
    wchar_t* expanded = self->env->Expand(self->env, rawWord);
    self->env->escapeExpansions = false;
    if (!expanded || self->env->expansionError) {
        free(expanded);
        return false;
    }

    wchar_t* field = NULL;
    size_t f_cap = 0;
    size_t f_len = 0;
    bool field_started = false;
    bool field_was_quoted = false;
    bool in_sq = false;
    bool in_dq = false;
    size_t elen = wcslen(expanded);

    for (size_t i = 0; i <= elen; i++) {
        wchar_t c = expanded[i];
        if (c == L'\'' && !in_dq) {
            in_sq = !in_sq;
            field_started = true;
            field_was_quoted = true;
            continue;
        }
        if (c == L'"' && !in_sq) {
            in_dq = !in_dq;
            field_started = true;
            field_was_quoted = true;
            continue;
        }
        if (!in_sq && !in_dq && (c == L'\0' || (!in_test && (c == L' ' || c == L'\t' || c == L'\n' || c == L'\r')))) {
            if (field_started) {
                if (!PushExpandedToken(self, arena, curr, field ? field : L"", field_was_quoted, in_test, 0)) {
                    free(field);
                    free(expanded);
                    return false;
                }
                f_len = 0;
                if (field) field[0] = L'\0';
                field_started = false;
                field_was_quoted = false;
            }
            continue;
        }
        if (c == L'\\' && !in_sq && expanded[i + 1]) {
            wchar_t next = expanded[i + 1];
            if (in_dq) {
                if (next == L'"' || next == L'\\' || next == L'$' || next == L'`') {
                    c = next;
                    i++;
                }
            } else {
                if (iswspace(next) || next == L'"' || next == L'\'' ||
                    next == L'\\' || next == L'$' || next == L'`' ||
                    next == L'|' || next == L'&' || next == L';' ||
                    next == L'<' || next == L'>' || next == L'(' || next == L')' ||
                    next == L'*' || next == L'?' || next == L'#') {
                    c = next;
                    i++;
                }
            }
        }
        if (c == L'\0') break;
        if (!AppendWideChar(&field, &f_cap, &f_len, c)) {
            free(field);
            free(expanded);
            return false;
        }
        field_started = true;
    }

    free(field);
    free(expanded);
    return true;
}

static CommandAST* Parser_Parse(IParser* self, const wchar_t* raw_line) {
    if (!raw_line) return NULL;

    /* Batch / Ksh comment checks */
    const wchar_t* p = raw_line;
    while (*p == L' ' || *p == L'\t') p++;
    if (*p == L'#' || *p == L'\0' || wcsncmp(p, L"::", 2) == 0 || _wcsnicmp(p, L"REM ", 4) == 0) {
        return NULL; /* Comments / Blank lines */
    }

    KshArena* arena = KshArena_Create(65536);
    if (!arena) return NULL;

    CommandAST* head = (CommandAST*)KshArena_Calloc(arena, 1, sizeof(CommandAST));
    if (!head) {
        KshArena_Destroy(arena);
        return NULL;
    }
    head->arena = arena;
    CommandAST* curr = head;

    wchar_t* token = NULL;
    size_t tk_cap = 0;
    size_t tk_idx = 0;
    bool token_started = false;
    bool token_was_quoted = false;
    bool in_single_quote = false;
    bool in_double_quote = false;
    int paren_depth = 0;

    size_t len = wcslen(raw_line);
    for (size_t i = 0; i <= len; i++) {
        wchar_t c = raw_line[i];

        if (c == L'\'' && !in_double_quote) {
            in_single_quote = !in_single_quote;
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
            token_started = true;
            token_was_quoted = true;
            continue;
        }
        if (c == L'\"' && !in_single_quote) {
            in_double_quote = !in_double_quote;
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
            token_started = true;
            token_was_quoted = true;
            continue;
        }

        if (!in_single_quote && c == L'$') {
            wchar_t next = raw_line[i + 1];
            if (next == L'(' || next == L'{') {
                if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
                i++;
                if (!CopyBalancedSubst(raw_line, len, &i, &token, &tk_cap, &tk_idx,
                        next, next == L'(' ? L')' : L'}'))
                    goto parse_error;
                token_started = true;
                continue;
            }
            if (next == L'\'' && !in_double_quote) {
                if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
                if (!AppendWideChar(&token, &tk_cap, &tk_idx, next)) goto parse_error;
                i += 2;
                while (i < len && raw_line[i] != L'\'') {
                    if (raw_line[i] == L'\\' && i + 1 < len) {
                        if (!AppendWideChar(&token, &tk_cap, &tk_idx, raw_line[i])) goto parse_error;
                        if (!AppendWideChar(&token, &tk_cap, &tk_idx, raw_line[i + 1])) goto parse_error;
                        i += 2;
                        continue;
                    }
                    if (!AppendWideChar(&token, &tk_cap, &tk_idx, raw_line[i])) goto parse_error;
                    i++;
                }
                if (i >= len) goto parse_error;
                if (!AppendWideChar(&token, &tk_cap, &tk_idx, L'\'')) goto parse_error;
                token_started = true;
                token_was_quoted = true;
                continue;
            }
        }
        if (!in_single_quote && c == L'`') {
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
            i++;
            wchar_t subQ = L'\0';
            while (i < len) {
                wchar_t ch = raw_line[i];
                if (ch == L'\\' && subQ != L'\'' && i + 1 < len) {
                    if (!AppendWideChar(&token, &tk_cap, &tk_idx, ch)) goto parse_error;
                    if (!AppendWideChar(&token, &tk_cap, &tk_idx, raw_line[i + 1])) goto parse_error;
                    i += 2;
                    continue;
                }
                if (subQ) {
                    if (ch == subQ) subQ = L'\0';
                } else {
                    if (ch == L'`') break;
                    if (ch == L'\'' || ch == L'"') subQ = ch;
                }
                if (!AppendWideChar(&token, &tk_cap, &tk_idx, ch)) goto parse_error;
                i++;
            }
            if (i >= len || raw_line[i] != L'`') goto parse_error;
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, L'`')) goto parse_error;
            token_started = true;
            continue;
        }
        if (!in_single_quote && !in_double_quote && (c == L'<' || c == L'>') && raw_line[i + 1] == L'(') {
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
            i++;
            if (!CopyBalancedSubst(raw_line, len, &i, &token, &tk_cap, &tk_idx, L'(', L')'))
                goto parse_error;
            token_started = true;
            continue;
        }

        if (!in_single_quote && !in_double_quote) {
            bool in_test = (curr->argc > 0 && wcscmp(curr->argv[0], L"[[") == 0 &&
                           (curr->argc == 1 || wcscmp(curr->argv[curr->argc - 1], L"]]") != 0));
            if (c == L'(') paren_depth++;
            else if (c == L')' && paren_depth > 0) paren_depth--;

            if (in_test) {
                if (c == L'|' && raw_line[i + 1] == L'|') {
                    if (token_started) {
                        if (!ExpandRawWordAndPush(self, arena, curr, token ? token : L"", in_test)) goto parse_error;
                        tk_idx = 0; if (token) token[0] = L'\0';
                        token_started = false; token_was_quoted = false;
                    }
                    if (!CommandAST_PushArg(curr, KshArena_StrDup(arena, L"||"))) goto parse_error;
                    i++;
                    continue;
                }
                if (c == L'&' && raw_line[i + 1] == L'&') {
                    if (token_started) {
                        if (!ExpandRawWordAndPush(self, arena, curr, token ? token : L"", in_test)) goto parse_error;
                        tk_idx = 0; if (token) token[0] = L'\0';
                        token_started = false; token_was_quoted = false;
                    }
                    if (!CommandAST_PushArg(curr, KshArena_StrDup(arena, L"&&"))) goto parse_error;
                    i++;
                    continue;
                }
                if (c == L'<' || c == L'>') {
                    if (token_started) {
                        if (!ExpandRawWordAndPush(self, arena, curr, token ? token : L"", in_test)) goto parse_error;
                        tk_idx = 0; if (token) token[0] = L'\0';
                        token_started = false; token_was_quoted = false;
                    }
                    wchar_t opStr[2] = { c, L'\0' };
                    wchar_t* dupOp = KshArena_StrDup(arena, opStr);
                    if (!dupOp || !CommandAST_PushArg(curr, dupOp)) goto parse_error;
                    continue;
                }
                if (c == L'|') {
                    if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
                    token_started = true;
                    continue;
                }
            } else {
                if (c == L'|' && paren_depth > 0) {
                    if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
                    token_started = true;
                    continue;
                }
            }

            if (c == L'|' || c == L'>' || c == L'<' || c == L' ' || c == L'\t' || c == L'\0') {
                /* A lone unquoted digit directly before < or > names the descriptor. */
                int fdPrefix = -1;
                bool bothStreams = false;
                if ((c == L'<' || c == L'>') && token_started && !token_was_quoted &&
                    tk_idx == 1 && token && token[0] >= L'0' && token[0] <= L'9') {
                    fdPrefix = token[0] - L'0';
                    token_started = false;
                    tk_idx = 0;
                    token[0] = L'\0';
                }
                if (c == L'>' && token_started && token) {
                    token[tk_idx] = L'\0';
                    if (wcscmp(token, L"&") == 0) {
                        bothStreams = true;
                        token_started = false;
                        tk_idx = 0;
                        token[0] = L'\0';
                    }
                }

                if (token_started) {
                    if (token) token[tk_idx] = L'\0';
                    if (!ExpandRawWordAndPush(self, arena, curr, token ? token : L"", in_test))
                        goto parse_error;
                    tk_idx = 0;
                    if (token) token[0] = L'\0';
                    token_started = false;
                    token_was_quoted = false;
                }

                if (c == L'>') {
                    int fd = fdPrefix >= 0 ? fdPrefix : 1;
                    bool is_append = false;
                    if (raw_line[i + 1] == L'>') {
                        is_append = true;
                        i++;
                    } else if (!bothStreams && raw_line[i + 1] == L'&' &&
                        ((raw_line[i + 2] >= L'0' && raw_line[i + 2] <= L'9') || raw_line[i + 2] == L'-' || raw_line[i + 2] == L'p')) {
                        wchar_t target = raw_line[i + 2];
                        if (target == L'-') {
                            SetFdRedirect(curr, fd, FD_REDIRECT_CLOSE, NULL, -1);
                        } else if (target == L'p') {
                            SetFdRedirect(curr, fd, FD_REDIRECT_DUP, NULL, -2);
                        } else if ((fd == 1 || fd == 2) && (target == L'1' || target == L'2')) {
                            if (target == L'1') {
                                curr->err_to_out = true;
                                curr->err_to_out_before_out = (curr->out_redirect == NULL);
                            } else {
                                curr->out_to_err = true;
                                curr->out_to_err_before_err = (curr->err_redirect == NULL);
                            }
                        } else {
                            SetFdRedirect(curr, fd, FD_REDIRECT_DUP, NULL, target - L'0');
                        }
                        i += 2;
                        continue;
                    } else if (raw_line[i + 1] == L'&') {
                        bothStreams = true;
                        i++;
                    }
                    size_t filenamePosition = i + 1;
                    wchar_t* fbuf = ParseRedirectionFilename(self, raw_line, &filenamePosition);
                    if (!fbuf) goto parse_error;

                    if (wcscmp(fbuf, L"&1") == 0) {
                        curr->err_to_out = true;
                        curr->err_to_out_before_out = (curr->out_redirect == NULL);
                        free(fbuf);
                    } else if (wcscmp(fbuf, L"&2") == 0) {
                        curr->out_to_err = true;
                        curr->out_to_err_before_err = (curr->err_redirect == NULL);
                        free(fbuf);
                    } else {
                        wchar_t* redirect = KshArena_StrDup(arena, fbuf);
                        if (!redirect) { free(fbuf); goto parse_error; }
                        if (!bothStreams && (fd == 0 || fd >= 3)) {
                            SetFdRedirect(curr, fd,
                                is_append ? FD_REDIRECT_APPEND : FD_REDIRECT_WRITE,
                                redirect, -1);
                        } else if (bothStreams) {
                            if (!curr->arena) free(curr->out_redirect);
                            curr->out_redirect = redirect;
                            curr->append_out = is_append;
                            if (!curr->arena) free(curr->err_redirect);
                            curr->err_redirect = KshArena_StrDup(arena, fbuf);
                            curr->append_err = is_append;
                        } else if (fd == 2) {
                            if (!curr->arena) free(curr->err_redirect);
                            curr->err_redirect = redirect;
                            curr->append_err = is_append;
                        } else {
                            if (!curr->arena) free(curr->out_redirect);
                            curr->out_redirect = redirect;
                            curr->append_out = is_append;
                        }
                        free(fbuf);
                    }
                    i = filenamePosition - 1;
                    continue;
                } else if (c == L'<') {
                    int fd = fdPrefix >= 0 ? fdPrefix : 0;
                    if (raw_line[i + 1] == L'&' &&
                        ((raw_line[i + 2] >= L'0' && raw_line[i + 2] <= L'9') || raw_line[i + 2] == L'-' || raw_line[i + 2] == L'p')) {
                        if (raw_line[i + 2] == L'-') {
                            SetFdRedirect(curr, fd, FD_REDIRECT_CLOSE, NULL, -1);
                        } else if (raw_line[i + 2] == L'p') {
                            SetFdRedirect(curr, fd, FD_REDIRECT_DUP, NULL, -2);
                        } else {
                            SetFdRedirect(curr, fd, FD_REDIRECT_DUP, NULL, raw_line[i + 2] - L'0');
                        }
                        i += 2;
                        continue;
                    }
                    if (raw_line[i + 1] == L'>') {
                        i += 1;
                    }
                    if (fdPrefix > 0) {
                        if (raw_line[i + 1] == L'<') goto parse_error;
                        size_t filenamePosition = i + 1;
                        wchar_t* fbuf = ParseRedirectionFilename(self, raw_line, &filenamePosition);
                        if (!fbuf) goto parse_error;
                        wchar_t* redirect = KshArena_StrDup(arena, fbuf);
                        free(fbuf);
                        if (!redirect) goto parse_error;
                        SetFdRedirect(curr, fd, FD_REDIRECT_READ, redirect, -1);
                        i = filenamePosition - 1;
                        continue;
                    }
                    if (raw_line[i + 1] == L'<' && raw_line[i + 2] == L'<') {
                        i += 2;
                        size_t filenamePosition = i + 1;
                        wchar_t* fbuf = ParseRedirectionFilename(self, raw_line, &filenamePosition);
                        if (!fbuf) goto parse_error;
                        wchar_t tempPath[MAX_PATH], tempFile[MAX_PATH];
                        GetTempPathW(MAX_PATH, tempPath);
                        if (GetTempFileNameW(tempPath, L"ksh", 0, tempFile) == 0) { free(fbuf); goto parse_error; }
                        FILE* tf = NULL;
                        bool written = false;
                        if (_wfopen_s(&tf, tempFile, L"wb") == 0 && tf) {
                            int u8len = WideCharToMultiByte(CP_UTF8, 0, fbuf, -1, NULL, 0, NULL, NULL);
                            char* u8 = u8len > 0 ? (char*)malloc((size_t)u8len) : NULL;
                            if (u8) {
                                WideCharToMultiByte(CP_UTF8, 0, fbuf, -1, u8, u8len, NULL, NULL);
                                if (u8len > 1) fwrite(u8, 1, (size_t)u8len - 1, tf);
                                free(u8);
                            }
                            fwrite("\n", 1, 1, tf);
                            fclose(tf);
                            written = true;
                        }
                        free(fbuf);
                        if (written) {
                            wchar_t* dupTemp = KshArena_StrDup(arena, tempFile);
                            if (dupTemp) {
                                if (!curr->arena) free(curr->in_redirect);
                                curr->in_redirect = dupTemp;
                                curr->is_temp_in_redirect = true;
                            } else {
                                Ksh_DeleteFile(tempFile);
                                goto parse_error;
                            }
                        } else {
                            Ksh_DeleteFile(tempFile);
                            goto parse_error;
                        }
                        i = filenamePosition - 1;
                        continue;
                    } else if (raw_line[i + 1] == L'<') {
                        i += 1;
                        size_t filenamePosition = i + 1;
                        wchar_t* fbuf = ParseRedirectionFilename(self, raw_line, &filenamePosition);
                        if (!fbuf) goto parse_error;
                        free(fbuf);
                        wchar_t tempPath[MAX_PATH], tempFile[MAX_PATH];
                        GetTempPathW(MAX_PATH, tempPath);
                        if (GetTempFileNameW(tempPath, L"ksh", 0, tempFile) == 0) goto parse_error;
                        FILE* tf = NULL;
                        bool opened = false;
                        if (_wfopen_s(&tf, tempFile, L"w, ccs=UTF-8") == 0 && tf) {
                            fclose(tf);
                            opened = true;
                        }
                        if (opened) {
                            wchar_t* dupTemp = KshArena_StrDup(arena, tempFile);
                            if (dupTemp) {
                                if (!curr->arena) free(curr->in_redirect);
                                curr->in_redirect = dupTemp;
                                curr->is_temp_in_redirect = true;
                            } else {
                                Ksh_DeleteFile(tempFile);
                                goto parse_error;
                            }
                        } else {
                            Ksh_DeleteFile(tempFile);
                            goto parse_error;
                        }
                        i = filenamePosition - 1;
                        continue;
                    }
                    size_t filenamePosition = i + 1;
                    wchar_t* fbuf = ParseRedirectionFilename(self, raw_line, &filenamePosition);
                    if (!fbuf) goto parse_error;
                    wchar_t* redirect = NULL;
                    bool redirectIsTemp = false;
                    if (HeredocIsRegistered(fbuf)) {
                        wchar_t* htemp = HeredocExpandToTemp(self->env, fbuf);
                        if (htemp) {
                            redirect = KshArena_StrDup(arena, htemp);
                            free(htemp);
                            redirectIsTemp = true;
                        }
                    }
                    if (!redirect) redirect = KshArena_StrDup(arena, fbuf);
                    free(fbuf);
                    if (!redirect) goto parse_error;
                    if (!curr->arena) free(curr->in_redirect);
                    curr->in_redirect = redirect;
                    curr->is_temp_in_redirect = redirectIsTemp;
                    i = filenamePosition - 1;
                    continue;
                } else if (c == L'|') {
                    CommandAST* next_cmd = (CommandAST*)KshArena_Calloc(arena, 1, sizeof(CommandAST));
                    if (!next_cmd) goto parse_error;
                    next_cmd->arena = arena;
                    curr->next_in_pipeline = next_cmd;
                    curr = next_cmd;
                    continue;
                }
                continue;
            }
        }
        if (c == L'\\' && !in_single_quote && raw_line[i + 1]) {
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, c)) goto parse_error;
            if (!AppendWideChar(&token, &tk_cap, &tk_idx, raw_line[i + 1])) goto parse_error;
            i++;
            token_started = true;
            continue;
        }
        if (c == L'\0') break;
        if (!AppendWideChar(&token, &tk_cap, &tk_idx, c))
            goto parse_error;
        token_started = true;
    }

    if (in_single_quote || in_double_quote) goto parse_error;
    free(token);
    token = NULL;
    for (CommandAST* command = head; command;
        command = command->next_in_pipeline) {
        if (command->argc == 0 && !CommandHasRedirect(command)) {
            fwprintf(stderr, L"ksh: empty command in pipeline\n");
            FreeAST(head);
            return NULL;
        }
    }
    if (head->argc == 0 && !CommandHasRedirect(head)) {
        FreeAST(head);
        return NULL;
    }
    return head;

parse_error:
    fwprintf(stderr, L"ksh: invalid or oversized command line\n");
    free(token);
    FreeAST(head);
    return NULL;
}

void Ksh_HeredocCleanupAll(void) {
    if (s_heredocPaths) {
        for (size_t k = 0; k < s_heredocCount; k++) {
            if (s_heredocPaths[k]) {
                _wremove(s_heredocPaths[k]);
                free(s_heredocPaths[k]);
            }
        }
        free(s_heredocPaths);
        s_heredocPaths = NULL;
        s_heredocCount = 0;
    }
}

static void Parser_Destroy(IParser* self) {
    free(self);
}

IParser* CreateParser(IEnvironment* env) {
    IParser* p = (IParser*)malloc(sizeof(IParser));
    if (!p) return NULL;
    p->env = env;
    p->Parse = Parser_Parse;
    p->Destroy = Parser_Destroy;
    return p;
}

