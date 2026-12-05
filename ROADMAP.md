# cstd roadmap

## The target: busybox, built from source against cstd, running on keel

keel already runs Alpine's busybox unmodified: a static binary with musl inside it, talking to keel
through Linux's system-call ABI. The target is to build the same busybox from source with cstd as its
C library, in place of musl, and run it on keel. That makes every layer, from the kernel up through the
C library, sysl.

It is the measure of the OS-facing half of cstd: stdio's `FILE` layer, `unistd.h`, `fcntl.h`,
`sys/stat.h`, `time.h`, `signal.h`, and the headers busybox reaches beyond them (`dirent.h`, `pwd.h`,
`grp.h`, `termios.h`, `poll.h`, `glob.h`, `regex.h`, the socket headers, `getopt`). Each header cstd
offers keeps the rule in `POSIX.md`: once offered, it carries every in-scope POSIX.1-2024 function.

How it is checked:

- **Busybox as the oracle.** Each applet built against cstd runs on keel beside the same applet linked
  against musl, and their output must agree.
- **What busybox needs that is out of scope.** busybox uses some optional ([XSI]) and obsolescent
  functions, which cstd leaves out. A build against cstd lists exactly which. Each is then decided case
  by case: added, or its applet configured out.

## The way there: C99, then OS-free POSIX, then the OS-facing calls

The library is completed in three stages, each a queue of items, and each item one piece of work:
C99's library first (it is owed on a board and on keel alike, and most of it is tested on the host
alone), then the POSIX functions that need no operating system, then the calls that do, through the
hook (`POSIX.md` § The hook: a weak `ENOSYS` default in `stubs.sysl`, a strong definition in `linux/`).
The busybox build comes last.

Rules every item keeps:

- **Own code only.** No adaptation of musl, PDCLib, newlib or any other C library, and nothing under
  the GPL, not even as a test oracle. Where `POSIX.md` names another library's file as "the port to
  follow", read that as the algorithm's name, not as a source.
- **Every function is tested with literal expected values**, the standard's own worked examples first
  where it gives them (C99's `EXAMPLE` paragraphs, POSIX's EXAMPLES sections). A floating-point family
  is judged against MPFR, as `<math.h>` is. A call that reaches the kernel is tested in the `cstd-test`
  colima VM (COVERAGE.md), and its weak default by `stubs_tests.sysl`.
- **What an item leaves out is listed with the reason**, in the README's *What is deliberately
  absent*, and `POSIX.md` and `COVERAGE.md` move with the item.
- Sizes: **S** is a few hours, **M** a day or two, **L** several days or more than one item.

Where cstd stands (from the `@export`s and `include/`; `POSIX.md` § Summary has the POSIX count):

| C99 header | present | missing |
|---|---|---|
| `assert.h` `ctype.h` `inttypes.h` `locale.h` `setjmp.h` `string.h` | all (1, 14, 6, 2, 2, 22) | 0 |
| `math.h` | 183 (`l` forms only where `long double` is binary64) | the 57 `l` forms where it is binary128 |
| `stdlib.h` | 35 | `system` |
| `time.h` | 7 | `asctime` `ctime` |
| `stdio.h` | 8 (the printf family over `write`, `puts`, `putchar`) | 37, and `gets` absent by design |
| `signal.h` | 0 | `signal` `raise` |
| `wchar.h` | 0 | 59 |
| `wctype.h` | 0 | 18 |
| `fenv.h` | 0 | 11 |
| `complex.h` | 0 | 66 |
| `tgmath.h` | — | the header (clang's needs `complex.h`) |

C11 adds `aligned_alloc`, `quick_exit`, `at_quick_exit`, `<uchar.h>` (4), `CMPLX` (3) and
`<threads.h>` (25), all missing; C23's `<stdbit.h>` is whole. `gets` stays out: C11 removed it and
POSIX.1-2024 dropped it.

### Stage 1: C99 complete

1. **`<signal.h>`'s C half and the small C gaps** (S). *Shipped.* `signal`, `raise`, `sig_atomic_t`, `SIG_DFL`,
   `SIG_IGN`, `SIG_ERR` in the core (a table of handlers; `raise` calls one, or for `SIG_DFL` aborts on
   `SIGABRT` and `_Exit`s otherwise); the six missing base signal numbers; `asctime`, `ctime`;
   `aligned_alloc`, `quick_exit`, `at_quick_exit`; the thirty missing `errno` codes with their
   `strerror` lines. Depends on nothing. Oracle: C99 7.23.3.1's `asctime` algorithm and its fixed
   output form, literal vectors for the rest. The Linux definitions of `signal`/`raise` come with
   `sigaction` in stage 3.
2. **The printf disagreements** (M). `%n$` numbered conversions (a first pass reading the types, then
   a walk with `va_copy`) and `L` where `long double` is a `double`. Depends on nothing. Oracle: POSIX
   `fprintf`'s numbered-argument examples; literal vectors.
3. **stdio's `FILE` layer** (L). `FILE`, `fpos_t`, `stdin`/`stdout`/`stderr` (exported storage holding
   three static streams), `BUFSIZ`, `EOF`, `FOPEN_MAX`, `FILENAME_MAX`, `L_tmpnam`, `TMP_MAX`, `_IO*BF`,
   `SEEK_*`; `fopen` `freopen` `fdopen` `fclose` `fflush` `setvbuf` `setbuf`, `fgetc` `getc` `getchar`
   `fgets` `ungetc`, `fputc` `putc` `fputs`, `puts` and `putchar` through `stdout`, `fread` `fwrite`,
   `fseek` `ftell` `rewind` `fgetpos` `fsetpos` `fseeko` `ftello`, `feof` `ferror` `clearerr`
   `fileno`, `perror`, `remove`, `tmpfile`, `tmpnam`, the `_unlocked` forms and `flockfile`
   `ftrylockfile` `funlockfile` (no threads: each trivially succeeds), `ctermid`; `exit` flushing.
   A stream is a buffer over a small set of operations, so the memory streams of stage 2 are a second
   backend. `rename` gets its weak default here and its Linux definition in stage 3. Depends on the
   existing `read`/`write`/`lseek`/`open`/`close` hooks, and on `POSIX.md`'s design question 2
   (buffering; whether `printf` becomes `vfprintf(stdout, …)`). Oracle: literal transcripts through
   a pipe and a file in the colima VM; buffering modes told apart by what a `read` of the other end
   sees before `fflush`.
4. **printf to a `FILE` and the scanf family** (L). `fprintf` `vfprintf`, `printf`/`vprintf` over
   `stdout`; `scanf` `fscanf` `sscanf` `vscanf` `vfscanf` `vsscanf`, every conversion and length
   C99 lists, `%n$` as stage 1's printf has it, reusing `strtod` and `strtol`'s scanners. Depends on 3
   (`sscanf` alone on nothing). Oracle: C99 7.19.6.2's five `EXAMPLE`s, whose stored values are
   literal; the `SCN` macros of `<inttypes.h>` round-tripped.
5. **`<wctype.h>`, `<uchar.h>` and the restartable conversions** (S). The 18 `wctype.h` functions,
   `wctype_t`, `wctrans_t`, `wint_t`, `WEOF`; `mbrtoc16` `c16rtomb` `mbrtoc32` `c32rtomb` (and C23's
   `mbrtoc8` `c8rtomb`); `<wchar.h>`'s `mbstate_t`, `btowc` `wctob` `mbsinit` `mbrlen` `mbrtowc`
   `wcrtomb` `mbsrtowcs` `wcsrtombs` and POSIX's `mbsnrtowcs` `wcsnrtombs`. Depends on `POSIX.md`'s
   design question 3 (the C locale's codeset; today ASCII, `MB_CUR_MAX` 1). Oracle: every code point
   0..0x7F classified as `<ctype.h>` does, 0x80 and up in no class and `EILSEQ` where the encoding
   refuses it.
6. **`<wchar.h>`'s memory half** (M). `wcs*` and `wmem*` (C99's 21 and POSIX's `wcpcpy` `wcpncpy`
   `wcsdup` `wcsnlen` `wcslcat` `wcslcpy` `wcscasecmp` `wcsncasecmp` and the `_l` forms), `wcstod`
   `wcstof` `wcstold` `wcstol` `wcstoll` `wcstoul` `wcstoull`, `wcsftime`, `swprintf` `vswprintf`
   `swscanf` `vswscanf`. Depends on 5, and on 4 for the formatted pair. Oracle: each against its
   `<string.h>`/`<stdlib.h>` twin on the same text widened.
7. **`<wchar.h>`'s streams** (M). `fwide`, `fgetwc` `getwc` `getwchar` `fgetws` `ungetwc`, `fputwc`
   `putwc` `putwchar` `fputws`, `fwprintf` `wprintf` `vfwprintf` `vwprintf`, `fwscanf` `wscanf`
   `vfwscanf` `vwscanf`. Depends on 3, 4 and 6. Oracle: a stream's orientation rules (C99 7.19.2) as
   literal cases; output bytes compared with the narrow functions'.
8. **`<math.h>` finished** (L). The 57 `l` forms, `strtold` and `%Lf` where `long double` is binary128
   (AArch64 Linux, keel's target, and RISC-V): quad-precision reduction, polynomials and tables. With
   them, the constants still written in decimal (fdlibm's `erf`, `lgamma`/`tgamma`, the trigonometric
   tables) as hex floats, and a fused `fma` in `math_dd.sysl` and `math_log.sysl` where `#if fma_dp`.
   Depends on nothing (an `f128` crosses `...` and the C boundary today). Oracle: MPFR at 113 bits.
9. **`<fenv.h>`** (M). The 11 functions, `fenv_t`, `fexcept_t`, the `FE_` macros: `FPCR`/`FPSR` on
   AArch64, `FPSCR` on a Cortex-M with an FPU, `fcsr` on RISC-V with F, and on a soft-float target
   `FE_TONEAREST` only with every `fe*except` succeeding for an empty mask. Cost: a few instructions per
   function per processor, about 40 short functions in all. Depends on `POSIX.md`'s design question 7
   (`<math.h>` under a rounding mode other than nearest). Oracle: `0.1 + 0.2` and `1.0 / 3.0` under
   each mode against their literal bit patterns; flags raised by `1.0 / 0.0` and `DBL_MAX * 2`.
10. **`<complex.h>` and `<tgmath.h>`** (L, the last C99 item). The 66 C99 functions and C11's
    `CMPLX`, `CMPLXF`, `CMPLXL`, over `<math.h>`, with Annex G's special cases; then `<tgmath.h>`,
    which clang ships and which works once `<complex.h>` exists (S). Cost: about 70 exports; `cabs`,
    `carg`, `conj`, `cproj`, `creal`, `cimag` are a line each, and the work is in `clog`, `cpow`,
    `csqrt` and the inverse and hyperbolic functions (cancellation near the branch cuts). The `l`
    forms where `long double` is binary128 follow 8. A `double _Complex` is passed and answered as a
    struct of two `double`s on every cstd target. Depends on 8 for the binary128 `l` forms. Oracle:
    Annex G's special-value tables, literally; MPFR (through MPC's definitions, computed in MPFR) for
    the rest.

### Stage 2: POSIX without an operating system

1. **`<string.h>` and `<stdlib.h>` extras** (S). `memccpy`, C23's `memset_explicit`, `strfromd`
   `strfromf`, `free_sized` `free_aligned_sized`; `qsort_r`, `reallocarray`, `posix_memalign`,
   `getsubopt`, `secure_getenv`, `setenv` `unsetenv` (`environ` edited with `malloc`); [XSI]'s
   `drand48` family, `random` `srandom` `initstate` `setstate`, `a64l` `l64a`. Depends on nothing.
   Oracle: POSIX's `drand48` recurrence constants give literal sequences; literal vectors elsewhere.
2. **Memory streams and allocating output** (M). `fmemopen`, `open_memstream`, `open_wmemstream`,
   `getline`, `getdelim`, `asprintf`, `vasprintf`. Depends on stage 1's 3 and 4 (7 for
   `open_wmemstream`). Oracle: POSIX's `fmemopen` and `getline` examples.
3. **Text over paths and arguments** (S). `<libgen.h>` (`basename`, `dirname`), `<fnmatch.h>`,
   `getopt` with `optarg` `opterr` `optind` `optopt`, `sysconf` `pathconf` `fpathconf` `confstr`
   (constants), the `F_OK` family, `_POSIX_VERSION` and the option macros, a `<limits.h>` of cstd's own
   with POSIX's constants (`POSIX.md`'s design question 8), `<cpio.h>`, `<tar.h>`. Depends on nothing.
   Oracle: the `basename`/`dirname` tables of their POSIX pages; `getopt`'s example program.
4. **Byte order and addresses** (S). `<arpa/inet.h>` (`htonl` `htons` `ntohl` `ntohs` `inet_pton`
   `inet_ntop`), the types and constants of `<netinet/in.h>` and `<netinet/tcp.h>`, `<sys/select.h>`'s
   `fd_set` and `FD_` macros. Depends on nothing. Oracle: RFC 5952's canonical IPv6 text forms.
5. **`<search.h>`** (M). `hcreate` `hsearch` `hdestroy`, `tsearch` `tfind` `tdelete` `twalk` (a
   balanced tree), `lsearch` `lfind`, `insque` `remque`. Depends on nothing. Oracle: the `tsearch` page's
   example; the tree's balance checked after each step.
6. **Time beyond C** (S, and one breaking change). `strptime` [XSI], C23's `timespec_getres`, and
   `time_t` widened to 64 bits on the 32-bit targets (`POSIX.md`'s design question 6: its cost is the
   chain of packages passing a `time_t`, minmea first). Depends on nothing. Oracle: `strptime` of
   `strftime`'s own output for every conversion.
7. **`<regex.h>`** (L). `regcomp` `regexec` `regerror` `regfree`, basic and extended, with
   subexpression matching by POSIX's leftmost-longest rule, written from the standard's grammar.
   Depends on nothing. Oracle: the grammar's productions as literal cases, each with its `regmatch_t`
   offsets.
8. **The C locale's text services** (M). `<langinfo.h>`, `<libintl.h>` (every lookup answering its
   `msgid`), `<monetary.h>` (`strfmon`, over printf's digit generator), `<iconv.h>` (UTF-8, UTF-16,
   UTF-32, ASCII, Latin-1), `<fmtmsg.h>`. Depends on design question 3, and on stage 1's 5. Oracle:
   `strfmon`'s page examples; literal byte sequences for each conversion pair.

### Stage 3: the calls an operating system answers

Each new call gets its weak `ENOSYS` default in `stubs.sysl` and its Linux definition in `linux/`, as
today's do.

1. **`<unistd.h>` and `<fcntl.h>` completed** (M). The ids (`getuid` … `setsid`, `getgroups`),
   `access` `faccessat`, `chown` `fchown` `fchownat` `lchown`, `link` `linkat` `symlink` `symlinkat`
   `readlink` `readlinkat` `unlinkat`, `fchdir`, `truncate` `ftruncate`, `pread` `pwrite`, `dup3`
   `pipe2`, `isatty` `ttyname` `ttyname_r`, `tcgetpgrp` `tcsetpgrp`, `getlogin` `getlogin_r`,
   `gethostname`, `getentropy`, `alarm` `pause` `sleep`, `posix_close`, `fsync` `fdatasync`;
   `rename` `renameat`; `mkstemp` `mkostemp` `mkdtemp`; `<fcntl.h>`'s missing macros; `intptr_t` made
   visible; `brk` and `sbrk` moved out of `unistd.h` into a header of cstd's own.
2. **`<sys/stat.h>` and the small system headers** (M). `chmod` `fchmod` `fchmodat` `fstatat` `lstat`
   `mkdirat` `mkfifo` `mkfifoat` `umask` `utimensat` `futimens`, the permission and `UTIME_` macros;
   `<sys/statvfs.h>`, `<sys/uio.h>`, `<sys/utsname.h>`, `<sys/resource.h>`, `<sys/times.h>`,
   `<sys/time.h>`'s `utimes`, `<sys/mman.h>`'s three, `sched_yield`, `realpath`.
3. **Signals through the kernel** (M). `sigaction` (with a restorer in module `asm`), `sigpending`
   `sigsuspend` `sigwait` `sigwaitinfo` `sigtimedwait` `sigqueue`, `killpg` [XSI], the Linux
   definitions of `signal` and `raise`; `psignal` `psiginfo` `sig2str` `str2sig`; the missing types
   (`struct sigaction`, `siginfo_t`, `stack_t`, `ucontext_t`, `union sigval`) and constants.
4. **Directories and walks** (M). `<dirent.h>` (`posix_getdents` as the one hook, the rest over it),
   `<ftw.h>`'s `nftw`, `<glob.h>`. Depends on 2, and on stage 2's 3 for `fnmatch`.
5. **Terminals and waiting** (M). `<termios.h>`'s 13, `<poll.h>`, `select` and `pselect`,
   `posix_devctl`.
6. **The user and group databases** (M). `<pwd.h>` and `<grp.h>` by parsing `/etc/passwd` and
   `/etc/group`, with the [XSI] enumeration functions busybox calls.
7. **Processes** (L). `fork` `_Fork`, the `exec` family and `fexecve`, `wait` `waitpid` `waitid` and
   the `W` macros, `<spawn.h>`, `system`'s Linux definition, `popen` `pclose`.
8. **Sockets and names** (L). `<sys/socket.h>`, `<sys/un.h>`, `<net/if.h>`, `<netdb.h>`
   (`getaddrinfo` over `/etc/hosts` and a DNS query), `<syslog.h>`. Depends on `POSIX.md`'s design
   question 5 (lwIP on a board).
9. **Threads** (L). `<pthread.h>`, `<semaphore.h>`, C11's `<threads.h>`, `errno` per thread and a
   thread-safe heap, over `clone` and `futex`. Depends on design question 4. busybox needs none of it.

`<aio.h>`, `<mqueue.h>`, System V IPC, `<ndbm.h>`, `<dlfcn.h>`, `<utmpx.h>`, `<wordexp.h>` and
`<nl_types.h>` are not queued: `POSIX.md`'s design question 1 decides whether each is offered or
listed as absent by design.

### Then: busybox

1. **busybox from source against musl first.** keel's milestone 18 runs Alpine's prebuilt
   `busybox-static` package, unmodified (pinned by SHA-256 in keel's boot test); nothing builds busybox
   from source yet. So the first step is a reproducible from-source build: busybox 1.37 cross-compiled
   with clang to static aarch64 Linux against musl, which must pass keel's milestone-18 transcript as
   Alpine's binary does. That gives the build recipe and the oracle. It can be done at any time; it
   needs nothing from cstd.
2. **The same build against cstd:** a minimal applet set first (`echo`, `cat`, `ls`, `sh`), then the
   defconfig, each applet's output compared with the musl build's on keel. A trial build after
   stage 1's 4 shows what busybox reaches first, and may move a stage 3 item ahead of its turn.
