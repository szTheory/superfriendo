/*
 * win32_compat.h - the small POSIX compatibility surface the headless runner needs on Windows
 * (MSVC-ABI clang). Included by consumer/replay.c only under `#if defined(_WIN32)`; macOS and
 * Linux keep their native <dirent.h>, <unistd.h>, <sys/stat.h>, <sys/types.h> and <fcntl.h>
 * includes and are untouched by this file.
 *
 * Scope: this is a build-enablement layer for the Windows compile probe, not a Windows port of
 * the package/output verification semantics. Where Windows cannot express a POSIX guarantee the
 * mapping is documented:
 *
 *   - O_NOFOLLOW has no equivalent on _open. It is defined as 0; the existing lstat + S_ISLNK
 *     refusal checks still reject a reparse-point entry, so the runner's symlink refusal stays
 *     meaningful even though the open itself cannot refuse one atomically.
 *   - Directory-relative calls (openat/renameat/unlinkat) resolve against a directory handle
 *     that superfriendo_open() records when the caller opens a directory. The runner only ever
 *     passes the output-directory descriptor it opened this way.
 *   - realpath maps to _fullpath (absolute, normalized) rather than a symlink-resolving
 *     canonical path. Package path-identity comparisons are not exercised on the Windows probe.
 *   - lstat reports S_IFLNK for FILE_ATTRIBUTE_REPARSE_POINT so S_ISLNK checks fire.
 *
 * Everything here is `#if defined(_WIN32)`; no non-Windows translation unit sees it.
 */
#ifndef SUPERFRIENDO_WIN32_COMPAT_H
#define SUPERFRIENDO_WIN32_COMPAT_H

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <direct.h>
#include <process.h>
#include <windows.h>

/* ---- types the MSVC CRT does not expose under the POSIX names ---- */

#ifndef _MODE_T_DEFINED
typedef unsigned short mode_t;
#define _MODE_T_DEFINED
#endif

#ifndef _SSIZE_T_DEFINED
typedef intptr_t ssize_t;
#define _SSIZE_T_DEFINED
#endif

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* ---- open(2) flags ---- */

#ifndef O_RDONLY
#define O_RDONLY _O_RDONLY
#endif
#ifndef O_WRONLY
#define O_WRONLY _O_WRONLY
#endif
#ifndef O_RDWR
#define O_RDWR _O_RDWR
#endif
#ifndef O_CREAT
#define O_CREAT _O_CREAT
#endif
#ifndef O_EXCL
#define O_EXCL _O_EXCL
#endif
/* Windows has no open-time "do not follow a symlink"; the lstat/S_ISLNK checks remain. */
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

/* ---- stat mode predicates ---- */

#ifndef _S_IFLNK
#define _S_IFLNK 0xA000
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#endif
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif
#ifndef S_ISLNK
#define S_ISLNK(m) (((m) & _S_IFMT) == _S_IFLNK)
#endif

/* ---- monotonic clock ---- */

#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 0
#endif

/* ---- directory stream ---- */

#ifndef SUPERFRIENDO_DIRENT_DEFINED
struct dirent {
  char d_name[260]; /* a single Win32 file name component (MAX_PATH) */
};
#define SUPERFRIENDO_DIRENT_DEFINED
#endif

typedef struct superfriendo_dir {
  HANDLE handle; /* INVALID_HANDLE_VALUE once exhausted or closed */
  WIN32_FIND_DATAA data;
  int first; /* the first entry came from FindFirstFileA */
  int done;
  struct dirent entry;
} DIR;

/* ---- the mapped surface (implemented in win32_compat.c) ---- */

int superfriendo_open(const char *path, int flags, mode_t mode);
int superfriendo_close(int fd);
int superfriendo_fstat(int fd, struct stat *st);
int superfriendo_lstat(const char *path, struct stat *st);
char *superfriendo_realpath(const char *path, char *resolved);
int superfriendo_openat(int dirfd, const char *name, int flags, mode_t mode);
int superfriendo_renameat(int from_dir, const char *from, int to_dir, const char *to);
int superfriendo_unlinkat(int dirfd, const char *name, int flags);
int superfriendo_mkdir(const char *path, mode_t mode);
int superfriendo_rmdir(const char *path);
int superfriendo_clock_gettime(int clock_id, struct timespec *ts);
DIR *superfriendo_opendir(const char *path);
struct dirent *superfriendo_readdir(DIR *directory);
int superfriendo_closedir(DIR *directory);

/* ---- POSIX spellings used by the runner ---- */

#define open superfriendo_open
#define close superfriendo_close
#define read _read
#define write _write
#define unlink _unlink
#define fstat(fd, st) superfriendo_fstat((fd), (st))
#define lstat(path, st) superfriendo_lstat((path), (st))
#define realpath(path, resolved) superfriendo_realpath((path), (resolved))
#define openat(dirfd, name, flags, mode) superfriendo_openat((dirfd), (name), (flags), (mode))
#define renameat(from_dir, from, to_dir, to) superfriendo_renameat((from_dir), (from), (to_dir), (to))
#define unlinkat(dirfd, name, flags) superfriendo_unlinkat((dirfd), (name), (flags))
#define mkdir(path, mode) superfriendo_mkdir((path), (mode))
#define rmdir(path) superfriendo_rmdir((path))
#define fdopen(fd, mode) _fdopen((fd), (mode))
#define opendir(path) superfriendo_opendir((path))
#define readdir(directory) superfriendo_readdir((directory))
#define closedir(directory) superfriendo_closedir((directory))
#define clock_gettime(clock_id, ts) superfriendo_clock_gettime((clock_id), (ts))
#define pause() (Sleep(INFINITE), 0)

#endif /* _WIN32 */

#endif /* SUPERFRIENDO_WIN32_COMPAT_H */
