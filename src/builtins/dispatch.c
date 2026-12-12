#include <ksh/common.h>
#include <ksh/ast.h>
#include <ksh/ksh.h>
#include <ksh/builtins.h>
#include <ksh/help.h>

typedef bool (*BuiltinCmdFn)(CommandAST* cmd, int* out_code);
typedef bool (*BuiltinShellCmdFn)(IShell* shell, CommandAST* cmd, int* out_code);

typedef struct BuiltinEntry {
    const wchar_t* name;
    bool caseSensitive;
    bool needsShell;
    union {
        BuiltinCmdFn cmdFn;
        BuiltinShellCmdFn shellCmdFn;
    } fn;
} BuiltinEntry;

static bool Builtin_Dos2UnixWrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Dos2Unix(true, cmd, out_code);
}

static bool Builtin_Unix2DosWrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Dos2Unix(false, cmd, out_code);
}

static bool Builtin_Md5Wrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Checksum(CALG_MD5, L"md5", cmd, out_code);
}

static bool Builtin_Sha1Wrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Checksum(CALG_SHA1, L"sha1", cmd, out_code);
}

static bool Builtin_Sha256Wrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Checksum(CALG_SHA_256, L"sha256", cmd, out_code);
}

static bool Builtin_Sha384Wrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Checksum(CALG_SHA_384, L"sha384", cmd, out_code);
}

static bool Builtin_Sha512Wrapper(CommandAST* cmd, int* out_code) {
    return Builtin_Checksum(CALG_SHA_512, L"sha512", cmd, out_code);
}

static bool Builtin_HelpWrapper(CommandAST* cmd, int* out_code) {
    DisplayComprehensiveHelp(cmd->argc > 1 ? cmd->argv[1] : NULL);
    *out_code = 0;
    return true;
}

#define BI_CMD(name, cs, func)   { (name), (cs), false, { .cmdFn = (func) } }
#define BI_SHELL(name, cs, func) { (name), (cs), true,  { .shellCmdFn = (func) } }

static BuiltinEntry g_builtins[] = {
    BI_CMD(L"--version", true, Builtin_Version),
    BI_SHELL(L".", true, Builtin_Source),
    BI_CMD(L":", true, Builtin_Colon),
    BI_SHELL(L"[", true, Builtin_Test),
    BI_SHELL(L"[[", true, Builtin_Test),
    BI_SHELL(L"alias", true, Builtin_Alias),
    BI_SHELL(L"apply", false, Builtin_Apply),
    BI_CMD(L"arp", false, Builtin_Arp),
    BI_CMD(L"arping", false, Builtin_Arping),
    BI_CMD(L"assoc", false, Builtin_Assoc),
    BI_CMD(L"attrib", false, Builtin_Attrib),
    BI_SHELL(L"autoload", true, Builtin_Autoload),
    BI_CMD(L"awk", false, Builtin_Awk),
    BI_CMD(L"banner", false, Builtin_Banner),
    BI_CMD(L"base64", false, Builtin_Base64),
    BI_CMD(L"basename", false, Builtin_Basename),
    BI_SHELL(L"bg", true, Builtin_Bg),
    BI_SHELL(L"break", false, Builtin_Break),
    BI_SHELL(L"builtin", true, Builtin_Builtin),
    BI_CMD(L"caesar", false, Builtin_Caesar),
    BI_CMD(L"cal", false, Builtin_Cal),
    BI_CMD(L"cat", false, Builtin_Cat),
    BI_SHELL(L"cd", false, Builtin_CD),
    BI_CMD(L"chcp", false, Builtin_Chcp),
    BI_SHELL(L"chdir", false, Builtin_CD),
    BI_CMD(L"chflags", false, Builtin_Chflags),
    BI_CMD(L"chmod", false, Builtin_Chmod),
    BI_CMD(L"choice", false, Builtin_Choice),
    BI_CMD(L"chown", false, Builtin_Chown),
    BI_CMD(L"cksum", false, Builtin_Cksum),
    BI_CMD(L"clear", false, Builtin_Cls),
    BI_CMD(L"clip", false, Builtin_Clip),
    BI_CMD(L"cls", false, Builtin_Cls),
    BI_CMD(L"cmp", false, Builtin_Cmp),
    BI_CMD(L"col", false, Builtin_Col),
    BI_SHELL(L"color", false, Builtin_Color),
    BI_CMD(L"colrm", false, Builtin_Colrm),
    BI_CMD(L"column", false, Builtin_Column),
    BI_CMD(L"comm", false, Builtin_Comm),
    BI_SHELL(L"command", true, Builtin_Command),
    BI_SHELL(L"continue", true, Builtin_Continue),
    BI_SHELL(L"copy", false, Builtin_Copy),
    BI_SHELL(L"cp", false, Builtin_Cp),
    BI_CMD(L"csplit", false, Builtin_Csplit),
    BI_CMD(L"cu", false, Builtin_Cu),
    BI_CMD(L"curl", false, Builtin_Curl),
    BI_CMD(L"cut", false, Builtin_Cut),
    BI_SHELL(L"daemon", false, Builtin_Daemon),
    BI_CMD(L"date", false, Builtin_Date),
    BI_CMD(L"dd", false, Builtin_Dd),
    BI_CMD(L"del", false, Builtin_Del),
    BI_CMD(L"devinfo", false, Builtin_Devinfo),
    BI_CMD(L"df", false, Builtin_Df),
    BI_CMD(L"diff", false, Builtin_Diff),
    BI_CMD(L"dig", false, Builtin_Drill),
    BI_CMD(L"dir", false, Builtin_Dir),
    BI_CMD(L"dirname", false, Builtin_Dirname),
    BI_SHELL(L"dirs", true, Builtin_Dirs),
    BI_SHELL(L"disown", true, Builtin_Disown),
    BI_CMD(L"dos2unix", false, Builtin_Dos2UnixWrapper),
    BI_SHELL(L"doskey", false, Builtin_Doskey),
    BI_CMD(L"drill", false, Builtin_Drill),
    BI_CMD(L"du", false, Builtin_Du),
    BI_CMD(L"echo", false, Builtin_Echo),
    BI_CMD(L"egrep", false, Builtin_Grep),
    BI_SHELL(L"env", false, Builtin_Env),
    BI_SHELL(L"envsubst", false, Builtin_Envsubst),
    BI_CMD(L"erase", false, Builtin_Del),
    BI_SHELL(L"eval", true, Builtin_Eval),
    BI_SHELL(L"exec", true, Builtin_Exec),
    BI_SHELL(L"exit", false, Builtin_Exit),
    BI_CMD(L"expand", false, Builtin_Expand),
    BI_SHELL(L"export", false, Builtin_Export),
    BI_CMD(L"expr", false, Builtin_Expr),
    BI_CMD(L"factor", false, Builtin_Factor),
    BI_CMD(L"false", true, Builtin_False),
    BI_SHELL(L"fc", false, Builtin_FC),
    BI_SHELL(L"fg", true, Builtin_Fg),
    BI_CMD(L"fgrep", false, Builtin_Grep),
    BI_CMD(L"file", false, Builtin_File),
    BI_CMD(L"find", false, Builtin_Find),
    BI_CMD(L"findstr", false, Builtin_Findstr),
    BI_SHELL(L"float", true, Builtin_Float),
    BI_CMD(L"fmt", false, Builtin_Fmt),
    BI_CMD(L"fold", false, Builtin_Fold),
    BI_SHELL(L"fork", true, Builtin_Fork),
    BI_CMD(L"free", false, Builtin_Free),
    BI_CMD(L"fstat", false, Builtin_Fstat),
    BI_CMD(L"ftype", false, Builtin_Ftype),
    BI_SHELL(L"functions", true, Builtin_Functions),
    BI_CMD(L"fuser", false, Builtin_Fuser),
    BI_CMD(L"getent", false, Builtin_Getent),
    BI_SHELL(L"getopts", true, Builtin_Getopts),
    BI_CMD(L"grep", false, Builtin_Grep),
    BI_CMD(L"gunzip", false, Builtin_Gzip),
    BI_CMD(L"gzip", false, Builtin_Gzip),
    BI_CMD(L"hash", true, Builtin_Hash),
    BI_CMD(L"hd", false, Builtin_Hexdump),
    BI_CMD(L"head", false, Builtin_Head),
    BI_CMD(L"help", false, Builtin_HelpWrapper),
    BI_CMD(L"hexdump", false, Builtin_Hexdump),
    BI_SHELL(L"hist", true, Builtin_Hist),
    BI_SHELL(L"history", true, Builtin_History),
    BI_CMD(L"host", false, Builtin_Host),
    BI_CMD(L"hostname", false, Builtin_Hostname),
    BI_CMD(L"id", false, Builtin_Id),
    BI_CMD(L"ifconfig", false, Builtin_Ifconfig),
    BI_CMD(L"install", false, Builtin_Install),
    BI_SHELL(L"integer", true, Builtin_Integer),
    BI_CMD(L"iostat", false, Builtin_Iostat),
    BI_SHELL(L"jobs", true, Builtin_Jobs),
    BI_CMD(L"join", false, Builtin_Join),
    BI_CMD(L"jot", false, Builtin_Jot),
    BI_CMD(L"kill", true, Builtin_Kill),
    BI_CMD(L"lam", false, Builtin_Lam),
    BI_CMD(L"leave", false, Builtin_Leave),
    BI_SHELL(L"let", true, Builtin_Let),
    BI_CMD(L"link", false, Builtin_Link),
    BI_CMD(L"ln", false, Builtin_Ln),
    BI_SHELL(L"local", true, Builtin_Local),
    BI_SHELL(L"lockf", false, Builtin_Lockf),
    BI_CMD(L"logger", false, Builtin_Logger),
    BI_CMD(L"logname", false, Builtin_Logname),
    BI_CMD(L"look", false, Builtin_Look),
    BI_CMD(L"ls", false, Builtin_Ls),
    BI_CMD(L"man", false, Builtin_HelpWrapper),
    BI_CMD(L"md", false, Builtin_Md),
    BI_CMD(L"md5", false, Builtin_Md5Wrapper),
    BI_CMD(L"md5sum", false, Builtin_Md5Wrapper),
    BI_CMD(L"mkdir", false, Builtin_Md),
    BI_CMD(L"mkfifo", false, Builtin_Mkfifo),
    BI_CMD(L"mklink", false, Builtin_Mklink),
    BI_CMD(L"mktemp", false, Builtin_Mktemp),
    BI_CMD(L"mode", false, Builtin_Mode),
    BI_SHELL(L"module", false, Builtin_Module),
    BI_CMD(L"more", false, Builtin_More),
    BI_SHELL(L"move", false, Builtin_Move),
    BI_CMD(L"mtree", false, Builtin_Mtree),
    BI_SHELL(L"mv", false, Builtin_Mv),
    BI_SHELL(L"nameref", true, Builtin_Nameref),
    BI_CMD(L"nc", false, Builtin_Nc),
    BI_CMD(L"netcat", false, Builtin_Nc),
    BI_CMD(L"netstat", false, Builtin_Netstat),
    BI_SHELL(L"nice", false, Builtin_Nice),
    BI_CMD(L"nl", false, Builtin_Nl),
    BI_SHELL(L"nohup", false, Builtin_Nohup),
    BI_CMD(L"nproc", false, Builtin_Nproc),
    BI_CMD(L"od", false, Builtin_Od),
    BI_CMD(L"paste", false, Builtin_Paste),
    BI_CMD(L"patch", false, Builtin_Patch),
    BI_SHELL(L"path", false, Builtin_Path),
    BI_CMD(L"pause", false, Builtin_Pause),
    BI_SHELL(L"pax", false, Builtin_Pax),
    BI_CMD(L"pbcopy", false, Builtin_Pbcopy),
    BI_CMD(L"pbpaste", false, Builtin_Pbpaste),
    BI_CMD(L"pedump", false, Builtin_Pedump),
    BI_CMD(L"pgrep", false, Builtin_Pgrep),
    BI_CMD(L"ping", false, Builtin_Ping),
    BI_CMD(L"pkill", false, Builtin_Pkill),
    BI_SHELL(L"popd", false, Builtin_Popd),
    BI_CMD(L"pr", false, Builtin_Pr),
    BI_CMD(L"primes", false, Builtin_Primes),
    BI_SHELL(L"print", true, Builtin_Print),
    BI_SHELL(L"printenv", false, Builtin_Printenv),
    BI_CMD(L"printf", true, Builtin_Printf),
    BI_SHELL(L"prompt", false, Builtin_Prompt),
    BI_CMD(L"ps", false, Builtin_Ps),
    BI_SHELL(L"pushd", false, Builtin_Pushd),
    BI_SHELL(L"pwd", false, Builtin_PWD),
    BI_SHELL(L"r", true, Builtin_R),
    BI_CMD(L"rd", false, Builtin_Rd),
    BI_SHELL(L"read", true, Builtin_Read),
    BI_CMD(L"readlink", false, Builtin_Readlink),
    BI_SHELL(L"readonly", true, Builtin_Readonly),
    BI_CMD(L"readpe", false, Builtin_Pedump),
    BI_CMD(L"realpath", false, Builtin_Realpath),
    BI_CMD(L"ren", false, Builtin_Ren),
    BI_CMD(L"rename", false, Builtin_Ren),
    BI_CMD(L"renice", false, Builtin_Renice),
    BI_CMD(L"replace", false, Builtin_Replace),
    BI_SHELL(L"return", true, Builtin_Return),
    BI_CMD(L"rev", false, Builtin_Rev),
    BI_CMD(L"rm", false, Builtin_Rm),
    BI_CMD(L"rmdir", false, Builtin_Rd),
    BI_CMD(L"rot13", false, Builtin_Caesar),
    BI_CMD(L"rs", false, Builtin_Rs),
    BI_SHELL(L"script", false, Builtin_Script),
    BI_CMD(L"sed", false, Builtin_Sed),
    BI_CMD(L"seq", false, Builtin_Seq),
    BI_SHELL(L"set", true, Builtin_Set),
    BI_SHELL(L"setenv", false, Builtin_Setenv),
    BI_SHELL(L"setvar", true, Builtin_Setvar),
    BI_CMD(L"sha1", false, Builtin_Sha1Wrapper),
    BI_CMD(L"sha1sum", false, Builtin_Sha1Wrapper),
    BI_CMD(L"sha256", false, Builtin_Sha256Wrapper),
    BI_CMD(L"sha256sum", false, Builtin_Sha256Wrapper),
    BI_CMD(L"sha384", false, Builtin_Sha384Wrapper),
    BI_CMD(L"sha384sum", false, Builtin_Sha384Wrapper),
    BI_CMD(L"sha512", false, Builtin_Sha512Wrapper),
    BI_CMD(L"sha512sum", false, Builtin_Sha512Wrapper),
    BI_SHELL(L"shift", true, Builtin_Shift),
    BI_CMD(L"shred", false, Builtin_Srm),
    BI_CMD(L"shuf", false, Builtin_Shuf),
    BI_CMD(L"shutdown", false, Builtin_Shutdown),
    BI_CMD(L"sleep", true, Builtin_Sleep),
    BI_CMD(L"sockstat", false, Builtin_Sockstat),
    BI_CMD(L"sort", false, Builtin_Sort),
    BI_SHELL(L"source", true, Builtin_Source),
    BI_CMD(L"split", false, Builtin_Split),
    BI_CMD(L"sponge", false, Builtin_Sponge),
    BI_CMD(L"srm", false, Builtin_Srm),
    BI_SHELL(L"start", false, Builtin_Start),
    BI_CMD(L"stat", false, Builtin_Stat),
    BI_CMD(L"strings", false, Builtin_Strings),
    BI_CMD(L"stty", false, Builtin_Stty),
    BI_CMD(L"subst", false, Builtin_Subst),
    BI_CMD(L"sum", false, Builtin_Sum),
    BI_CMD(L"suspend", true, Builtin_Suspend),
    BI_CMD(L"sync", false, Builtin_Sync),
    BI_CMD(L"sysctl", false, Builtin_Sysctl),
    BI_CMD(L"systeminfo", false, Builtin_Systeminfo),
    BI_CMD(L"tac", false, Builtin_Tac),
    BI_CMD(L"tail", false, Builtin_Tail),
    BI_SHELL(L"tar", false, Builtin_Tar),
    BI_CMD(L"taskkill", false, Builtin_Taskkill),
    BI_CMD(L"tasklist", false, Builtin_Tasklist),
    BI_CMD(L"tee", false, Builtin_Tee),
    BI_SHELL(L"test", true, Builtin_Test),
    BI_SHELL(L"time", false, Builtin_Time),
    BI_CMD(L"timeout", false, Builtin_Timeout),
    BI_CMD(L"times", true, Builtin_Times),
    BI_CMD(L"tip", false, Builtin_Cu),
    BI_CMD(L"title", false, Builtin_Title),
    BI_CMD(L"top", false, Builtin_Top),
    BI_CMD(L"touch", false, Builtin_Touch),
    BI_CMD(L"tput", false, Builtin_Tput),
    BI_CMD(L"tr", false, Builtin_Tr),
    BI_CMD(L"traceroute", false, Builtin_Traceroute),
    BI_CMD(L"tracert", false, Builtin_Traceroute),
    BI_SHELL(L"trap", true, Builtin_Trap),
    BI_CMD(L"tree", false, Builtin_Tree),
    BI_CMD(L"true", true, Builtin_True),
    BI_CMD(L"truncate", false, Builtin_Truncate),
    BI_CMD(L"tsort", false, Builtin_Tsort),
    BI_CMD(L"tty", false, Builtin_Tty),
    BI_SHELL(L"type", true, Builtin_TypeLike),
    BI_SHELL(L"typeset", true, Builtin_Typeset),
    BI_CMD(L"ul", false, Builtin_Ul),
    BI_SHELL(L"ulimit", true, Builtin_Ulimit),
    BI_SHELL(L"umask", true, Builtin_Umask),
    BI_SHELL(L"unalias", true, Builtin_Unalias),
    BI_CMD(L"uname", false, Builtin_Uname),
    BI_CMD(L"unexpand", false, Builtin_Unexpand),
    BI_CMD(L"uniq", false, Builtin_Uniq),
    BI_CMD(L"units", false, Builtin_Units),
    BI_CMD(L"unix2dos", false, Builtin_Unix2DosWrapper),
    BI_CMD(L"unlink", false, Builtin_Unlink),
    BI_SHELL(L"unset", false, Builtin_Unset),
    BI_CMD(L"unvis", false, Builtin_Unvis),
    BI_CMD(L"uptime", false, Builtin_Uptime),
    BI_CMD(L"uuidgen", false, Builtin_Uuidgen),
    BI_CMD(L"ver", false, Builtin_Ver),
    BI_SHELL(L"verify", false, Builtin_Verify),
    BI_CMD(L"version", false, Builtin_Version),
    BI_CMD(L"vis", false, Builtin_Vis),
    BI_CMD(L"vmstat", false, Builtin_Vmstat),
    BI_CMD(L"vol", false, Builtin_Vol),
    BI_SHELL(L"wait", true, Builtin_Wait),
    BI_SHELL(L"watch", false, Builtin_Watch),
    BI_CMD(L"wc", false, Builtin_Wc),
    BI_CMD(L"wget", false, Builtin_Wget),
    BI_CMD(L"what", false, Builtin_What),
    BI_SHELL(L"whence", true, Builtin_TypeLike),
    BI_SHELL(L"where", false, Builtin_Where),
    BI_SHELL(L"which", false, Builtin_Which),
    BI_CMD(L"whoami", false, Builtin_Whoami),
    BI_CMD(L"whois", false, Builtin_Whois),
    BI_SHELL(L"xargs", false, Builtin_Xargs),
    BI_CMD(L"yes", false, Builtin_Yes),
    BI_CMD(L"zcat", false, Builtin_Gzip),
};

static INIT_ONCE g_builtins_sort_once = INIT_ONCE_STATIC_INIT;

static int BuiltinEntrySortCmp(const void* a, const void* b) {
    const BuiltinEntry* left = (const BuiltinEntry*)a;
    const BuiltinEntry* right = (const BuiltinEntry*)b;
    return _wcsicmp(left->name, right->name);
}

static int BuiltinEntrySearchCmp(const void* key, const void* elem) {
    const wchar_t* name = (const wchar_t*)key;
    const BuiltinEntry* entry = (const BuiltinEntry*)elem;
    return _wcsicmp(name, entry->name);
}

static BOOL CALLBACK SortBuiltinsOnce(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    qsort(g_builtins, _countof(g_builtins), sizeof(BuiltinEntry), BuiltinEntrySortCmp);
    return TRUE;
}

static const BuiltinEntry* FindBuiltinEntry(const wchar_t* name) {
    if (!name || !*name) return NULL;
    InitOnceExecuteOnce(&g_builtins_sort_once, SortBuiltinsOnce, NULL, NULL);
    const BuiltinEntry* entry = (const BuiltinEntry*)bsearch(
        name, g_builtins, _countof(g_builtins), sizeof(BuiltinEntry), BuiltinEntrySearchCmp);
    if (!entry) return NULL;
    if (entry->caseSensitive && wcscmp(name, entry->name) != 0) return NULL;
    return entry;
}

bool IsBuiltinCommand(const CommandAST* cmd) {
    if (!cmd || cmd->argc == 0 || !cmd->argv[0]) return false;
    const wchar_t* name = cmd->argv[0];
    if (Module_IsDynamicBuiltin(name)) return true;
    return FindBuiltinEntry(name) != NULL;
}

bool TryExecBuiltin(IShell* shell, CommandAST* cmd, int* out_code) {
    if (!cmd || cmd->argc == 0 || !cmd->argv[0]) return false;
    const wchar_t* name = cmd->argv[0];
    const BuiltinEntry* entry = FindBuiltinEntry(name);
    if (entry) {
        if (entry->needsShell) {
            return entry->fn.shellCmdFn(shell, cmd, out_code);
        }
        return entry->fn.cmdFn(cmd, out_code);
    }
    if (Module_ExecDynamicBuiltin(cmd, out_code)) return true;
    return false;
}
