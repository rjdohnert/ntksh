# ntksh Command Reference Manual
**Windows NT KornShell (ntksh) Comprehensive Built-in Command Reference**

`ntksh` is a high-performance, native Windows NT implementation of the AT&T KornShell (`ksh93`) language and POSIX.1-2024 shell standard, bundled with a comprehensive built-in catalog of **over 200 Unix, BSD, Coreutils, and Windows CMD commands**. Every built-in command executes directly in-process with 100% native Win32/NT and Universal C Runtime (UCRT) APIs, requiring zero external Unix runtime layers, POSIX emulators, or MSYS/Cygwin DLLs.

---

## Table of Contents
1. [Core POSIX & KornShell Built-ins](#1-core-posix--kornshell-built-ins)
2. [Process Management & Job Control](#2-process-management--job-control)
3. [File System, Path & Directory Operations](#3-file-system-path--directory-operations)
4. [Text Processing, Stream Editors & Formatting](#4-text-processing-stream-editors--formatting)
5. [Checksums, Cryptography & Archives](#5-checksums-cryptography--archives)
6. [Networking, Sockets & DNS Inspection](#6-networking-sockets--dns-inspection)
7. [Terminal Formatting, Console & System Metrics](#7-terminal-formatting-console--system-metrics)
8. [Windows CMD & Batch Compatibility Built-ins](#8-windows-cmd--batch-compatibility-built-ins)
9. [Recently Added BSD Power Tools](#9-recently-added-bsd-power-tools)
10. [Complete A-to-Z Built-in Command Index](#10-complete-a-to-z-built-in-command-index)

---

## 1. Core POSIX & KornShell Built-ins

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `.` / `source` | `. file [args...]` | Execute shell commands from a script within the current process context. | POSIX / ksh |
| `:` / `true` | `: [args...]` | Null command returning exit status 0 (success). | POSIX |
| `[` / `test` | `[ expr ]` / `test expr` | Evaluate conditional, numeric, string, and file expressions. | POSIX |
| `[[` | `[[ expr ]]` | KornShell compound test supporting regex matching (`=~`), wildcards (`==`), and short-circuit logic (`&&`, `\|\|`). | ksh93 |
| `alias` | `alias [-p] [name[=val]...]` | Define, inspect, or list command aliases. | POSIX / ksh |
| `autoload` | `autoload [fn...]` | Mark function names for automatic loading from `FPATH`. | ksh93 |
| `builtin` | `builtin [-d] [name...]` | Invoke, enable, or disable built-in utility overrides. | ksh93 |
| `cd` / `chdir` | `cd [-L\|-P] [dir]` | Change current directory (supports forward slashes `/`, Windows `\\`, `~` expansion, and `CDPATH`). | POSIX |
| `command` | `command [-p] [-v\|-V] cmd` | Execute command bypassing functions or lookup command path. | POSIX |
| `echo` | `echo [-n\|-e\|-E] [args...]` | Print arguments separated by space (XSI-compliant backslash escape expansion enabled by default). | POSIX / XSI |
| `eval` | `eval [args...]` | Concatenate arguments and parse/execute them as shell code. | POSIX |
| `exec` | `exec [-c] [cmd [args...]]` | Replace shell process or apply persistent file descriptor redirections (`exec 3>&1`). | POSIX |
| `exit` | `exit [n]` | Terminate the shell with exit status `n`. | POSIX |
| `export` | `export [-p] [name[=val]...]` | Mark variables for export to child processes via Win32 environment block. | POSIX |
| `false` | `false` | Return exit status 1 (failure). | POSIX |
| `fc` | `fc [-e editor] [-l] [-n] [first [last]]` | Inspect or edit and re-execute command history. | POSIX |
| `float` | `float [name[=val]...]` | Equivalent to `typeset -E`; declares IEEE-754 floating-point variables. | ksh93 |
| `functions` | `functions [name...]` | Equivalent to `typeset -f`; list or display function bodies. | ksh93 |
| `getopts` | `getopts optstring var [args...]` | Parse positional parameters or arguments according to option string. | POSIX |
| `hash` | `hash [-r] [cmd...]` | Inspect or flush the shell command execution location hash table. | POSIX |
| `hist` / `history` | `history [-n] [first [last]]` | Display recent interactive command history. | ksh |
| `integer` | `integer [name[=val]...]` | Equivalent to `typeset -i`; declares integer variables. | ksh93 |
| `let` | `let "expr..."` | Evaluate arithmetic expressions and return status 0 if non-zero, 1 if zero. | ksh93 |
| `local` | `local [name[=val]...]` | Declare variables local to the executing function scope. | ksh / bash |
| `nameref` | `nameref [var=target...]` | Equivalent to `typeset -n`; creates reference alias to another variable. | ksh93 |
| `print` | `print [-n|-r|-s|-u fd|-f fmt] [args]` | AT&T KornShell enhanced output built-in. | ksh93 |
| `printf` | `printf format [args...]` | Format and output strings, numbers, hex floats, and escape sequences. | POSIX |
| `pwd` | `pwd [-L\|-P]` | Print working directory (logical or physical symlink-resolved). | POSIX |
| `r` | `r [old=new] [cmd]` | Re-execute previous history command with optional substitution. | ksh |
| `read` | `read [-r] [-p prompt] [-u fd] [var...]` | Read a line of input from stdin or file descriptor. | POSIX / ksh |
| `readonly` | `readonly [-p] [name[=val]...]` | Mark shell variables as read-only and immutable. | POSIX |
| `return` | `return [n]` | Return from function or sourced script with status `n`. | POSIX |
| `set` | `set [+/-opts] [args...]` | Set/toggle shell options (`-o posix`, `-e`, `-u`, `-x`, `-n`) or positional parameters. | POSIX |
| `setvar` | `setvar name value` | Assign literal value directly to a shell variable without expansion. | FreeBSD sh |
| `shift` | `shift [n]` | Shift positional parameters `$1..$N` by `n` positions. | POSIX |
| `times` | `times` | Print accumulated user and kernel CPU execution times for shell and children. | POSIX |
| `trap` | `trap [-l] [action] [sig...]` | Register or list signal handlers (EXIT, INT, TERM, HUP, PIPE, WINCH). | POSIX |
| `type` / `whence` | `type [-a|-p] name...` | Identify command classification (alias, builtin, function, external binary). | POSIX / ksh |
| `typeset` | `typeset [-aAfbEinrtuxLX] [var[=val]]`| Set attributes: array (`-a`/`-A`), integer (`-i`), float (`-E`/`-F`), hex-float (`-X`), base64 (`-b`), move/rename (`-m`), uppercase (`-u`), lowercase (`-l`), alignment/width (`-L`/`-R`/`-Z`), user types (`-T`). | ksh93 |
| `ulimit` | `ulimit [-a|-n limit]` | Query or adjust Win32 CRT file descriptor limits. | POSIX |
| `umask` | `umask [-S] [-p] [mode]` | Query or set file creation mask (maps to Win32 file security attributes). | POSIX |
| `unalias` | `unalias [-a] name...` | Remove aliases from the shell dictionary. | POSIX |
| `unset` | `unset [-f\|-v] name...` | Unset variables, compound trees, or functions. | POSIX |

---

## 2. Process Management & Job Control

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `bg` | `bg [job_id]` | Resume suspended background jobs. | POSIX |
| `fg` | `fg [job_id]` | Bring background job into foreground interactive console focus. | POSIX |
| `jobs` | `jobs [-l|-p] [job_id...]` | List active background child jobs and Windows Job Object process trees. | POSIX |
| `disown` | `disown [job_id...]` | Remove job from shell tracking so shell exit will not kill it. | ksh93 |
| `fuser` | `fuser [-k] [-s] [-u] file...` | Identify or terminate processes holding open file locks via Restart Manager. | BSD / POSIX |
| `kill` | `kill [-s sig\|-num] pid...` | Send signal or terminate Windows process trees. | POSIX |
| `nice` | `nice [-n priority] cmd [args...]` | Execute command with modified Windows priority class. | BSD / POSIX |
| `nohup` | `nohup cmd [args...]` | Run command immune to console closures or logoffs. | BSD / POSIX |
| `pgrep` | `pgrep [-l|-f|-i] pattern` | Search running process table matching regex pattern. | BSD / Linux |
| `pkill` | `pkill [-sig] [-f|-i] pattern` | Signal processes matching regular expression. | BSD / Linux |
| `ps` | `ps [-a|-e|-f|-l]` | Display snapshot of active system processes using `CreateToolhelp32Snapshot`. | POSIX |
| `renice` | `renice [-n pri] -p pid...` | Adjust priority class of already running processes (`SetPriorityClass`). | BSD |
| `taskkill` | `taskkill [/PID pid \| /IM image] [/F]` | Terminate tasks using Windows TaskKill semantics. | Windows |
| `tasklist` | `tasklist [/M] [/V]` | Display task enumeration with memory metrics. | Windows |
| `wait` | `wait [job_or_pid...]` | Wait for background processes using `WaitForMultipleObjects`. | POSIX |

---

## 3. File System, Path & Directory Operations

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `basename` | `basename string [suffix]` | Strip leading directory components and optional trailing suffix. | POSIX |
| `chflags` | `chflags [-R] flags file...` | Change file system flags (hidden, readonly, archive, system). | BSD |
| `chmod` | `chmod [-R] mode file...` | Modify file access modes and read-only attributes. | POSIX / BSD |
| `chown` | `chown [-R] owner[:group] file...`| Modify file owner/group SID in NT security descriptors. | POSIX / BSD |
| `cp` | `cp [-r|-f|-p|-v] src dst` | Copy files or directories with attribute preservation. | POSIX / BSD |
| `dirname` | `dirname string` | Strip trailing component from file path. | POSIX |
| `dirs` | `dirs [-c|-v]` | Display directory stack. | ksh / csh |
| `du` | `du [-a|-h|-s] [path...]` | Calculate recursive disk space used by directories. | POSIX / BSD |
| `df` | `df [-h] [path...]` | Report free and used disk space on NTFS/FAT drive volumes. | POSIX / BSD |
| `file` | `file file...` | Determine file MIME and binary type inspection. | POSIX / BSD |
| `find` | `find [path...] [criteria...]` | Recursive directory tree search engine supporting full BSD qualifiers. | POSIX / BSD |
| `fstat` | `fstat [-v] [-p pid] [file...]`| Inspect open files and process handles. | BSD |
| `install` | `install [-d] [-m mode] src dst`| Copy binary files and create directories with permissions. | BSD / GNU |
| `link` | `link file1 file2` | Create hard link between files using `CreateHardLinkW`. | POSIX |
| `ln` | `ln [-s|-f|-v] target linkname` | Create symbolic links (`CreateSymbolicLinkW`) or hard links. | POSIX |
| `ls` | `ls [-a|-l|-h|-r|-t|-S|-1|-d]` | List directory contents with colorized formatting and sorting. | POSIX / BSD |
| `mkdir` / `md` | `mkdir [-p] [-m mode] dir...` | Create directories including intermediate parents (`-p`). | POSIX |
| `mkfifo` | `mkfifo [-m mode] path...` | Create Win32 Named Pipes (`\\.\pipe\ntksh_*`) for IPC. | BSD / POSIX |
| `mktemp` | `mktemp [-d|-u] [template]` | Safely create unique temporary files or directories. | BSD |
| `mtree` | `mtree [-c|-f spec] [-p path]` | Validate or produce directory hierarchy specifications with SHA-256 digests. | BSD |
| `mv` | `mv [-f|-n|-v] src dst` | Move or rename files and directories using `MoveFileExW`. | POSIX / BSD |
| `popd` | `popd` | Pop top directory from stack and change working directory. | ksh / csh |
| `pushd` | `pushd dir` | Push current directory onto stack and change to `dir`. | ksh / csh |
| `readlink` | `readlink [-f] linkname` | Resolve and display target path of symlink or junction point. | BSD / GNU |
| `realpath` | `realpath path...` | Canonicalize path resolving symlinks, drive letters, and relative dots. | BSD |
| `rm` | `rm [-r|-f|-v|-d] file...` | Remove files or directories. | POSIX / BSD |
| `rmdir` / `rd` | `rmdir [-p] dir...` | Remove empty directories. | POSIX |
| `srm` / `shred` | `srm [-f] [-z] file...` | Cryptographically overwrite and securely erase file contents. | BSD / GNU |
| `stat` | `stat [-f fmt] file...` | Display file inode, permissions, timestamps, and NT attributes. | BSD / Linux |
| `sync` | `sync` | Flush all filesystem cache buffers to disk via `FlushFileBuffers`. | POSIX |
| `touch` | `touch [-a|-m|-c|-r file] file...`| Update access and modification timestamps (`SetFileTime`). | POSIX |
| `truncate` | `truncate -s size file...` | Shrink or extend file size using `SetEndOfFile`. | BSD / GNU |
| `unlink` | `unlink file` | Remove file entry via `DeleteFileW`. | POSIX |

---

## 4. Text Processing, Stream Editors & Formatting

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `apply` | `apply [-a char] [-n] cmd arg...`| Apply command to consecutive subsets of argument tokens. | BSD |
| `awk` | `awk [-F fs] [-v k=v] 'prog' [file...]`| Pattern scanning, arithmetic, array processing, and text language engine. | POSIX / BSD |
| `caesar` / `rot13` | `caesar [rot] [file...]` | Decrypt/encrypt Caesar rotation ciphers with frequency analysis. | BSD |
| `cat` | `cat [-n|-b|-s|-E|-T] [file...]` | Concatenate files and write to standard output. | POSIX |
| `col` | `col [-b] [-x] [file...]` | Filter reverse line feeds and backspaces for formatting clean text. | BSD |
| `colrm` | `colrm [start [stop]]` | Remove selected character columns from line streams. | BSD |
| `column` | `column [-t] [-s del] [file...]` | Columnate text lists into aligned tabular layouts. | BSD |
| `comm` | `comm [-123] file1 file2` | Select or reject lines common to two sorted files. | POSIX |
| `csplit` | `csplit [-k|-s] [-f pfx] file arg...`| Context-based stream splitting based on regex and line offsets. | POSIX / BSD |
| `cut` | `cut [-b|-c|-f list] [-d del] [file...]`| Print selected column slices or delimited fields. | POSIX |
| `diff` | `diff [-u|-q|-i|-w|-B] file1 file2`| Compare files line by line (outputs Unified, Normal, or Context diffs). | POSIX / BSD |
| `dos2unix` / `unix2dos`| `dos2unix file...` | Convert text files between Windows CRLF and Unix LF line breaks. | BSD / Linux |
| `envsubst` | `envsubst [format] [file...]` | Interpolate environment variables into configuration templates safely. | BSD / GNU |
| `expand` / `unexpand` | `expand [-t n] [file...]` | Convert between tabs and space characters. | POSIX |
| `fmt` | `fmt [-c|-m|-s] [-w width] [file...]`| Wrap paragraphs to standard column width. | BSD |
| `fold` | `fold [-w width] [-s] [file...]` | Wrap input lines at exact column bounds or word breaks. | POSIX / BSD |
| `grep` / `egrep` / `fgrep` | `grep [-i|-v|-c|-l|-n|-E|-F] pat [file...]`| Fast pattern matching with POSIX BRE, ERE, and BSD extensions. | POSIX / BSD |
| `head` | `head [-n n|-c n] [file...]` | Output first $N$ lines or bytes of input files. | POSIX |
| `hexdump` / `hd` / `od` | `hexdump [-C] [file...]` | Canonical hex/ASCII dump of binary files. | BSD |
| `join` | `join [-1 f] [-2 f] [-t c] file1 file2`| Relational database-style join on common field keys. | POSIX |
| `jot` | `jot [reps [begin [end [step]]]]` | Generate random data, sequences, or repeated text strings. | BSD |
| `lam` | `lam [-t term] [-s del] file...` | Laminate lines of multiple files side-by-side horizontally. | BSD |
| `look` | `look [-df] [-t c] string [file]`| Fast dictionary and sorted file prefix search. | BSD |
| `nl` | `nl [-b style] [file...]` | Line numbering filter supporting body/header delimiters. | POSIX / BSD |
| `paste` | `paste [-s] [-d del] file...` | Merge corresponding lines of input files horizontally. | POSIX |
| `patch` | `patch [-R|-s|-b] [-p n] [-i patch]`| Apply unified diff patches to source files. | POSIX / BSD |
| `pr` | `pr [-h hdr] [-l len] [file...]` | Paginate files for printing with headers and line numbers. | POSIX / BSD |
| `rev` | `rev [file...]` | Reverse lines characterwise (`abc` $\rightarrow$ `cba`). | BSD |
| `rs` | `rs [-t|-T] [-c c] [-C c] [rows [cols]]`| Reshape and transpose data arrays between columns and rows. | BSD |
| `sed` | `sed [-n] [-e script] [file...]` | Non-interactive stream editor for line-based substitutions (`s/find/rep/g`).| POSIX / BSD |
| `seq` | `seq [-s sep] [-w] [first [step]] last`| Output sequence of numbers. | GNU / BSD |
| `shuf` | `shuf [-n count] [-e args... \| file]`| Randomly permute input lines or list arguments. | GNU / BSD |
| `sort` | `sort [-r|-n|-f|-u|-k field] [file...]`| Sort lines of text files alphabetically, numerically, or by key. | POSIX |
| `split` | `split [-b n|-l n] [file [prefix]]`| Partition files into fixed-size byte or line pieces. | POSIX |
| `strings` | `strings [-n len] [file...]` | Scan binary files for sequences of printable characters. | POSIX / BSD |
| `tac` | `tac [file...]` | Reverse line order from bottom to top. | GNU / BSD |
| `tail` | `tail [-n n|-c n|-f] [file...]` | Output last $N$ lines or follow growing stream (`-f`). | POSIX |
| `tee` | `tee [-a] file...` | Duplicate pipeline input to stdout and one or more files. | POSIX |
| `tr` | `tr [-c|-d|-s] set1 [set2]` | Translate, squeeze, or delete characters from stdin stream. | POSIX |
| `tsort` | `tsort [file]` | Perform topological sort on directed acyclic graph pairs. | POSIX / BSD |
| `ul` | `ul [-i] [file...]` | Translate underline and overstrike characters into ANSI escape codes. | BSD |
| `uniq` | `uniq [-c|-d|-u|-i] [file...]` | Filter or tally adjacent duplicate lines. | POSIX |
| `vis` / `unvis` | `vis [-bc] [file...]` | Encode/decode non-printable binary bytes into visual string escapes. | BSD |
| `wc` | `wc [-l|-w|-c|-m|-L] [file...]` | Count lines, words, bytes, UTF-8 characters, and max line lengths. | POSIX |
| `what` | `what [-s] file...` | Extract SCCS identifying version strings matching `@(#)`. | BSD |
| `xargs` | `xargs [-n n|-I rep] cmd [args...]`| Construct and execute commands from standard input tokens. | POSIX |
| `yes` | `yes [string]` | Output continuous string (default `y`) until pipe termination. | BSD / POSIX |

---

## 5. Checksums, Cryptography & Archives

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `base64` | `base64 [-d] [file]` | Encode or decode standard RFC 4648 Base64 data. | POSIX / BSD |
| `cksum` | `cksum [file...]` | Calculate standard POSIX 32-bit CRC checksum and byte size. | POSIX |
| `gzip` / `gunzip` / `zcat` | `gzip [-d] [-c] [-k] [file...]`| Compress or decompress streams using native DEFLATE compression. | GNU / BSD |
| `md5` / `md5sum` | `md5 [file...]` | Compute MD5 128-bit cryptographic message digests via Win32 CryptoAPI. | BSD / Linux |
| `pax` | `pax [-r|-w|-v|-k] [-f archive]`| Portable Archive Interchange tool reading/writing tar and cpio formats. | POSIX |
| `sha1` / `sha1sum` | `sha1 [file...]` | Compute SHA-1 160-bit message digests via CryptoAPI. | BSD / Linux |
| `sha256` / `sha256sum`| `sha256 [file...]` | Compute SHA-256 256-bit cryptographic digests via CryptoAPI. | BSD / Linux |
| `sha384` / `sha384sum`| `sha384 [file...]` | Compute SHA-384 message digests. | BSD / Linux |
| `sha512` / `sha512sum`| `sha512 [file...]` | Compute SHA-512 cryptographic digests. | BSD / Linux |
| `sum` | `sum [-r|-s] [file...]` | Compute historical BSD/System V 16-bit checksums and block counts. | BSD |
| `tar` | `tar [-c|-x|-t] [-v] [-f arch] [-z]`| Standard tape archiver creating and unpacking `.tar` and `.tar.gz` archives. | POSIX / BSD |
| `uuidgen` | `uuidgen` | Generate random RFC 4122 v4 UUIDs using Win32 `UuidCreate`. | BSD |

---

## 6. Networking, Sockets & DNS Inspection

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `arp` | `arp [-a] [-n] [ip]` | Inspect and query kernel IPv4 ARP cache via `GetIpNetTable2`. | BSD |
| `curl` | `curl [-s] [-o file] [-H hdr] URL`| Fetch HTTP/HTTPS resources using native WinINet/WinHTTP. | Built-in |
| `devinfo` | `devinfo [-ruv] [-p dev]` | Inspect hardware device tree and resource mappings via SetupAPI. | BSD |
| `drill` / `dig` | `drill [-t type] [-x] [-q] name` | Advanced DNS query engine for `A`, `AAAA`, `MX`, `TXT`, `SRV`, `NS`, `PTR` via `DnsQuery_W`. | BSD / BIND |
| `getent` | `getent database [key...]` | Query administrative databases (`passwd`, `group`, `hosts`, `services`). | BSD / Linux |
| `host` | `host [-t type] name` | Simple DNS lookup utility resolving domain and host addresses. | BSD |
| `hostname` | `hostname [name]` | Query or configure local host workstation name (`GetComputerNameW`). | BSD |
| `ifconfig` | `ifconfig [-a] [interface]` | Display network interface configuration and IP addresses via IP Helper. | BSD |
| `nc` / `netcat` | `nc [-46klnuvz] [-w s] host port`| OpenBSD Netcat: arbitrary TCP/UDP network connections and port listeners. | OpenBSD |
| `netstat` | `netstat [-an] [-p proto] [-r]` | Display network status, routing tables, and active sockets. | BSD |
| `ping` | `ping [-c n] [-w ms] [-s size] host`| Send ICMP ECHO_REQUEST packets using native `IcmpSendEcho`. | BSD |
| `sockstat` | `sockstat [-46clqU] [-p ports]` | List open network sockets and owning process PIDs via `GetExtendedTcpTable`.| BSD |
| `traceroute` / `tracert`| `traceroute [-m hops] host` | Trace route hops to network destinations with TTL increments. | BSD |
| `wget` | `wget [-q] [-O file] URL` | Simple web resource downloader over HTTP/HTTPS. | Built-in |
| `whois` | `whois [-h host] query` | Query RFC 3912 domain registration and IP assignments. | BSD |

---

## 7. Terminal Formatting, Console & System Metrics

| Command | Synopsis | Purpose & Win32 Integration | Origin |
| :--- | :--- | :--- | :--- |
| `banner` | `banner string...` | Render large ASCII art banners in terminal. | BSD |
| `cal` | `cal [month] [year]` | Display formatted calendar layout. | BSD |
| `clip` / `pbcopy` | `clip` / `pbcopy` | Copy standard input text into the Windows Clipboard (`OpenClipboard`). | Win / BSD |
| `cls` / `clear` | `cls` / `clear` | Clear terminal screen buffer. | Win / BSD |
| `factor` | `factor [number...]` | Print prime factorization of integer numbers. | BSD |
| `free` | `free [-m|-g|-h]` | Query free, used, and total physical RAM via `GlobalMemoryStatusEx`. | Linux |
| `iostat` | `iostat [-dx] [interval [count]]`| Real-time disk I/O throughput and transfer monitor via DeviceIoControl. | BSD |
| `leave` | `leave [[+]hhmm]` | Set departure reminder alarm to alert terminal. | BSD |
| `logger` | `logger [-i|-s|-p pri|-t tag] msg`| Log messages to Windows Event Log (`ReportEventW`) or remote syslog. | BSD |
| `mode` | `mode [con:] [cols=c] [lines=l]`| Query or configure console window dimensions. | Windows |
| `nproc` | `nproc` | Query number of available processing units (`GetSystemInfo`). | GNU / BSD |
| `pbpaste` | `pbpaste` | Retrieve and print contents of Windows Clipboard to stdout. | macOS / BSD |
| `stty` / `tty` | `stty` / `tty` | Query console dimensions and terminal characteristics. | POSIX |
| `sysctl` | `sysctl [-a] [-n] [name...]` | Inspect Windows NT system metrics (CPU, page size, memory, NT kernel version).| BSD |
| `systeminfo` | `systeminfo` | Query system OS configuration and hardware summary. | Windows |
| `top` | `top [-bcHiS1] [-d s] [-E scale] [-n N] [-o f] [-p pid] [-u user] [-w cols]` | Real-time flicker-free interactive process, CPU, and memory monitor. | Linux / BSD |
| `tput` | `tput cap [args...]` | Control cursor positioning, colors, text styles, and terminal geometry. | BSD / curses |
| `uname` | `uname [-a|-s|-r|-m|-v]` | Display system operating system, node name, architecture, and kernel build. | POSIX |
| `uptime` | `uptime` | Display system boot time and uptime elapsed via `GetTickCount64`. | BSD |
| `vmstat` | `vmstat [interval [count]]` | Display memory commit, paging, and CPU usage statistics. | BSD |
| `watch` | `watch [-n sec] cmd...` | Periodically run command and refresh terminal display. | Linux |

---

## 8. Windows CMD & Batch Compatibility Built-ins

`ntksh` embeds a native interpreter for Windows CMD commands and `.bat` / `.cmd` scripts.

| Command | Synopsis | Purpose & Win32 Integration |
| :--- | :--- | :--- |
| `assoc` | `assoc [.ext[=fileType]]` | Query or modify file extension associations in `HKEY_CLASSES_ROOT`. |
| `attrib` | `attrib [+/-R|A|S|H] [/S /D] file`| Query or toggle Read-Only, Archive, System, and Hidden attributes. |
| `break` | `break [ON\|OFF]` | Toggle batch break checking. |
| `choice` | `choice [/C choices] [/M text]` | Prompt user for single-key input selection and return ERRORLEVEL index. |
| `color` | `color [attr]` | Set console foreground and background colors using standard 2-hex digit attribute. |
| `copy` | `copy [/Y\|/-Y] [/B] src dst` | Windows CMD file copy semantics with wildcards. |
| `del` / `erase` | `del [/F] [/S] [/Q] file...` | Delete files matching Windows patterns. |
| `dir` | `dir [/W] [/B] [/S] [path]` | Directory listing formatted with Windows attributes, sizes, and file dates. |
| `doskey` | `doskey [macro=text]` | Create or list command-line macros. |
| `ftype` | `ftype [fileType[=openCmd]]` | Query or modify open commands associated with file types in registry. |
| `md` / `mkdir` | `md [path...]` | Create directories using CMD syntax. |
| `mklink` | `mklink [/D \| /H \| /J] link target`| Create symbolic links, hard links, or directory junctions (`/J`). |
| `more` | `more [file...]` | Paginate output screen by screen. |
| `move` | `move [/Y\|/-Y] src dst` | Move files or directories using CMD rules. |
| `path` | `path [dir1;dir2...]` | Display or set the system search `PATH`. |
| `pause` | `pause` | Suspend batch script with `Press any key to continue . . .` prompt. |
| `prompt` | `prompt [text]` | Customize shell prompt using `$P$G` style tokens. |
| `rd` / `rmdir` | `rd [/S] [/Q] dir...` | Remove directories and subdirectories. |
| `ren` / `rename` | `ren oldname newname` | Rename files using standard Windows pattern replacement. |
| `replace` | `replace [/A\|/R\|/U] src dst` | Replace or add files in destination directory. |
| `start` | `start ["title"] [/B\|/MAX\|/MIN] cmd`| Launch program or open document/URL in independent process window. |
| `subst` | `subst [drive: path \| /D]` | Associate virtual drive letter with local path (`DefineDosDeviceW`). |
| `title` | `title [string]` | Set the console window title bar string (`SetConsoleTitleW`). |
| `tree` | `tree [/F] [/A] [path]` | Graphically display directory folder structure using ASCII characters. |
| `ver` / `version` | `ver` / `version` | Display shell version and Windows NT build information. |
| `vol` | `vol [drive:]` | Display disk volume label and serial number via `GetVolumeInformationW`. |

---

## 9. Recently Added BSD Power Tools

The following 6 built-ins were introduced to solve specific developer, administrator, and automation challenges on Windows NT:

### `fuser` — Process & File Lock Detective
* **Usage**: `fuser [-c | -f] [-k] [-s] [-u] [-m] file ...`
* **Description**: Queries the Win32 **Restart Manager API** (`RmGetList`) to pinpoint which process or service holds open locks or handles preventing file deletion, renaming, or compilation.
* **Flags**:
  * `-k`: Kill the locking process (`TerminateProcess`).
  * `-u`: Print process executable name alongside PID (e.g. `1234(devenv.exe)`).
  * `-s`: Silent; suppresses stdout, returns exit code 0 if locked, 1 if free.

### `logger` — Windows Event Log & Syslog Integration
* **Usage**: `logger [-i] [-s] [-p pri] [-t tag] [-h host] [-P port] [message ...]`
* **Description**: Writes system log messages directly to the **Windows Application Event Log** (visible in Event Viewer `eventvwr.msc`), or dispatches RFC 5424 UDP datagrams to centralized syslog daemons.
* **Flags**:
  * `-i`: Log current PID with each message.
  * `-s`: Echo message to `stderr` in addition to logging.
  * `-p pri`: Facility and level (`user.info`, `user.err`, `daemon.crit`).
  * `-t tag`: Prepend custom tag (default `ntksh`).
  * `-h host`: Stream to remote syslog host over UDP port 514 (`-P`).

### `envsubst` — Configuration Template Interpolator
* **Usage**: `envsubst [SHELL-FORMAT] [file ...]`
* **Description**: Safe template expansion engine for `.env`, YAML, and JSON files without executing arbitrary code. Substitutes `$VAR` and `${VAR}` with environment variable values.
* **Flags**:
  * `SHELL-FORMAT`: Restricts substitution strictly to variables mentioned in the format string (e.g. `envsubst '$PORT $HOST' < in.yaml > out.yaml`), leaving all other tokens untouched.

### `tput` — Terminal & Cursor Control
* **Usage**: `tput [-T term] capname [params ...]`
* **Description**: Terminal formatting utility supporting cursor positioning, colorization, attribute reset, and console geometry inspection.
* **Capabilities**:
  * `clear` / `home`: Clear screen or move cursor to top-left.
  * `cup row col`: Position cursor at 0-indexed row and column.
  * `bold`, `dim`, `smso`/`rmso` (standout), `smul`/`rmul` (underline), `rev`, `blink`.
  * `sgr0` / `reset`: Reset all text formatting attributes.
  * `setaf n` / `setab n`: Set ANSI foreground/background color (0-255).
  * `lines` / `cols`: Output terminal window height or width as integer.

### `mkfifo` — Win32 Named Pipe Creator
* **Usage**: `mkfifo [-m mode] path ...`
* **Description**: Creates bidirectional Win32 Named Pipes (`\\.\pipe\ntksh_*` or custom pipe paths) for asynchronous inter-process communication between scripts, background subshells, and external tools.

### `drill` / `dig` — Advanced DNS Record Inspector
* **Usage**: `drill [-p port] [-t type] [-x] [-q] name [type]` (alias: `dig`)
* **Description**: High-speed, in-process DNS inspection engine leveraging Windows `DnsQuery_W` to query arbitrary resource records without launching `nslookup.exe`.
* **Record Types**: `A`, `AAAA`, `MX`, `TXT`, `SRV`, `NS`, `CNAME`, `SOA`, `PTR`, `ANY`.
* **Flags**:
  * `-x`: Perform reverse DNS pointer lookup on IPv4/IPv6 address.
  * `-q`: Quiet mode (outputs only resolved record values).

### `sponge` — Stream Soak & Atomic Pipeline Overwrite
* **Usage**: `sponge [-a] [file]`
* **Description**: Buffers all standard input before opening and writing to the destination file. Solves Windows `ERROR_SHARING_VIOLATION` lock collisions and eliminates accidental file truncation when reading and writing to the same file in a pipeline.
* **Flags**:
  * `-a`: Append to target file rather than atomically replacing it.

### `pedump` / `readpe` — Windows PE/COFF Binary & Header Inspector
* **Usage**: `pedump [-h] [-s] [-i] [-e] [-a] file ...` (alias: `readpe`)
* **Description**: BSD `readelf`/`objdump` equivalent for Windows. Inspects portable executable (`.exe`, `.dll`, `.sys`) headers, machine architectures, sections, and import/export symbol tables directly without Visual Studio's `dumpbin.exe`.
* **Flags**:
  * `-h`: Output PE header, machine architecture (AMD64, ARM64, I386), subsystem (Console, GUI), entry point, and ASLR/DEP mitigations.
  * `-s`: Output section table (`.text`, `.rdata`, `.data`, `.pdata`) with memory bounds and access characteristics.
  * `-i`: List all imported DLLs and imported API functions/hints.
  * `-e`: List exported DLL functions, ordinals, and names.
  * `-a`: Output all headers, sections, imports, and exports.

### `arping` — ARP-Level Host Discovery & Reachability
* **Usage**: `arping [-c count] [-w timeout_ms] [-s source_ip] target`
* **Description**: Sends raw ARP request packets via Win32 `SendARP` to discover and ping LAN hosts. Directly resolves physical MAC addresses and bypasses Windows Defender Firewall rules that drop ICMP echo packets.
* **Flags**:
  * `-c count`: Number of ARP packets to transmit (default: 4).
  * `-w timeout_ms`: Timeout in milliseconds per probe (default: 1000).
  * `-s source_ip`: Specify custom local source IP address.

### `cu` / `tip` — Hardware Serial Console & Terminal Interface
* **Usage**: `cu -l line [-s speed] [-e|-o] [-c command] [-h]` (alias: `tip`)
* **Description**: Connects directly to hardware serial ports (`COM1`, `COM3`, etc.) and microcontrollers (Arduino, ESP32, STM32) without external tools like PuTTY or TeraTerm.
* **Flags**:
  * `-l line`: Serial COM port path (e.g. `COM1`, `COM3`, `\\.\COM3`).
  * `-s speed`: Baud rate (default: 9600; supports 115200, 57600, 38400, etc.).
  * `-e` / `-o`: Even or odd parity (default: None).
  * `-c command`: Non-interactive mode; transmits command string with CRLF, awaits response, outputs to stdout, and exits.

### `units` — High-Precision Interactive & Scripting Unit Converter
* **Usage**: `units [-q] [-v] [from-unit [to-unit]]`
* **Description**: Evaluates and converts between standard units of digital storage (`GB`, `MB`, `KiB`), network bandwidth (`Gbps`, `MB/s`), time, length, mass, and temperature (`degC`, `degF`, `K`).
* **Flags**:
  * `-q`: Quiet mode (prints numeric conversion factor only).
  * `-v`: Verbose output.

### `primes` — Fast 64-Bit Prime Number Sequence Generator
* **Usage**: `primes [start [stop]]`
* **Description**: Generates a continuous sequence of prime numbers between `start` and `stop` using optimized fast 64-bit primality filtering.
* **Arguments**:
  * `start`: Lower bound (default: 2).
  * `stop`: Upper bound (if omitted, generates the next 100 primes).

---

## 10. Complete A-to-Z Built-in Command Index

| Command | Command | Command | Command | Command | Command |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `.` | `[` | `[[` | `:` | `alias` | `apply` |
| `arp` | `arping` | `assoc` | `attrib` | `autoload` | `awk` |
| `banner` | `base64` | `basename` | `bg` | `break` | `builtin` |
| `caesar` | `cal` | `cat` | `cd` | `chcp` | `chdir` |
| `chflags` | `chmod` | `choice` | `chown` | `cksum` | `clear` |
| `clip` | `cls` | `cmp` | `col` | `color` | `colrm` |
| `column` | `comm` | `command` | `continue` | `copy` | `cp` |
| `csplit` | `cu` | `curl` | `cut` | `daemon` | `date` |
| `dd` | `del` | `devinfo` | `df` | `diff` | `dig` |
| `dir` | `dirname` | `dirs` | `disown` | `dos2unix` | `doskey` |
| `drill` | `du` | `echo` | `egrep` | `env` | `envsubst` |
| `erase` | `eval` | `exec` | `exit` | `expand` | `export` |
| `expr` | `factor` | `false` | `fc` | `fg` | `fgrep` |
| `file` | `find` | `findstr` | `float` | `fmt` | `fold` |
| `free` | `fstat` | `ftype` | `functions` | `fuser` | `getent` |
| `getopts` | `grep` | `gunzip` | `gzip` | `hash` | `hd` |
| `head` | `help` | `hexdump` | `hist` | `history` | `host` |
| `hostname` | `id` | `ifconfig` | `install` | `integer` | `iostat` |
| `jobs` | `join` | `jot` | `kill` | `lam` | `leave` |
| `let` | `link` | `ln` | `local` | `lockf` | `logger` |
| `logname` | `look` | `ls` | `man` | `md` | `md5` |
| `md5sum` | `mkdir` | `mkfifo` | `mklink` | `mktemp` | `mode` |
| `module` | `more` | `move` | `mtree` | `mv` | `nameref` |
| `nc` | `netcat` | `netstat` | `nice` | `nl` | `nohup` |
| `nproc` | `od` | `paste` | `patch` | `path` | `pause` |
| `pax` | `pbcopy` | `pbpaste` | `pedump` | `pgrep` | `ping` |
| `pkill` | `popd` | `pr` | `primes` | `print` | `printenv` |
| `printf` | `prompt` | `ps` | `pushd` | `pwd` | `r` |
| `rd` | `read` | `readlink` | `readonly` | `readpe` | `realpath` |
| `ren` | `rename` | `renice` | `replace` | `return` | `rev` |
| `rm` | `rmdir` | `rot13` | `rs` | `script` | `sed` |
| `seq` | `set` | `setenv` | `setvar` | `sha1` | `sha1sum` |
| `sha256` | `sha256sum` | `sha384` | `sha384sum` | `sha512` | `sha512sum` |
| `shift` | `shred` | `shuf` | `shutdown` | `sleep` | `sockstat` |
| `sort` | `source` | `split` | `sponge` | `srm` | `start` |
| `stat` | `strings` | `stty` | `subst` | `sum` | `suspend` |
| `sync` | `sysctl` | `systeminfo`| `tac` | `tail` | `tar` |
| `taskkill` | `tasklist` | `tee` | `test` | `time` | `timeout` |
| `times` | `tip` | `title` | `top` | `touch` | `tput` |
| `tr` | `traceroute` | `tracert` | `trap` | `tree` | `true` |
| `truncate` | `tsort` | `tty` | `type` | `typeset` | `ul` |
| `ulimit` | `umask` | `unalias` | `uname` | `unexpand` | `uniq` |
| `units` | `unix2dos` | `unlink` | `unset` | `unvis` | `uptime` |
| `uuidgen` | `ver` | `verify` | `version` | `vis` | `vmstat` |
| `vol` | `wait` | `watch` | `wc` | `wget` | `what` |
| `whence` | `where` | `which` | `whoami` | `whois` | `xargs` |
| `yes` | `zcat` | | | | |
