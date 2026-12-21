/*
 * win32_compat.c - Windows implementation of the POSIX surface in win32_compat.h.
 *
 * Built only into the runner target and only on WIN32 (see the root CMakeLists.txt). The
 * directory-handle table lets the runner keep its openat/renameat/unlinkat staging pattern: a
 * directory opened through superfriendo_open() is recorded by path, and the relative calls
 * resolve against that path. The table is fixed-size because the runner opens at most one output
 * directory at a time.
 */
#include "win32_compat.h"

#if defined(_WIN32)

#include <stdarg.h>
#include <string.h>

#define SUPERFRIENDO_DIR_SLOTS 16
#define SUPERFRIENDO_DIR_FD_BASE 0x40000000

typedef struct superfriendo_dir_slot {
  HANDLE handle;
  char path[PATH_MAX];
  int used;
} superfriendo_dir_slot;

static superfriendo_dir_slot g_dir_slots[SUPERFRIENDO_DIR_SLOTS];

static int dir_slot_index(int fd) {
  if (fd >= SUPERFRIENDO_DIR_FD_BASE && fd < SUPERFRIENDO_DIR_FD_BASE + SUPERFRIENDO_DIR_SLOTS) {
    return fd - SUPERFRIENDO_DIR_FD_BASE;
  }
  return -1;
}

/* Join `dir` and `name` with a backslash, which every Win32 path API accepts. */
static int join_path(char *out, size_t cap, const char *dir, const char *name) {
  size_t used = strlen(dir);
  size_t i;
  if (used + 1u + strlen(name) + 1u > cap) return 0;
  memcpy(out, dir, used);
  if (used > 0u && out[used - 1u] != '\\' && out[used - 1u] != '/') out[used++] = '\\';
  for (i = 0u; name[i] != '\0'; i++) out[used + i] = name[i];
  out[used + i] = '\0';
  return 1;
}

static int allocate_dir_slot(const char *path, HANDLE handle) {
  int i;
  for (i = 0; i < SUPERFRIENDO_DIR_SLOTS; i++) {
    if (!g_dir_slots[i].used) {
      if (strlen(path) >= sizeof g_dir_slots[i].path) {
        CloseHandle(handle);
        errno = ENAMETOOLONG;
        return -1;
      }
      g_dir_slots[i].handle = handle;
      strcpy(g_dir_slots[i].path, path);
      g_dir_slots[i].used = 1;
      return SUPERFRIENDO_DIR_FD_BASE + i;
    }
  }
  CloseHandle(handle);
  errno = EMFILE;
  return -1;
}

int superfriendo_open(const char *path, int flags, ...) {
  DWORD attrs;
  mode_t mode = 0;
  if ((flags & _O_CREAT) != 0) {
    va_list args;
    va_start(args, flags);
    mode = (mode_t)va_arg(args, int);
    va_end(args);
  }
  if (path == NULL) {
    errno = EINVAL;
    return -1;
  }
  attrs = GetFileAttributesA(path);
  if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
      (flags & (_O_WRONLY | _O_RDWR | _O_CREAT)) == 0) {
    HANDLE handle = CreateFileA(path, GENERIC_READ,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (handle == INVALID_HANDLE_VALUE) return -1;
    return allocate_dir_slot(path, handle);
  }
  return _open(path, flags | _O_BINARY, mode);
}

int superfriendo_close(int fd) {
  int slot = dir_slot_index(fd);
  if (slot >= 0) {
    if (!g_dir_slots[slot].used) {
      errno = EBADF;
      return -1;
    }
    CloseHandle(g_dir_slots[slot].handle);
    g_dir_slots[slot].handle = INVALID_HANDLE_VALUE;
    g_dir_slots[slot].used = 0;
    g_dir_slots[slot].path[0] = '\0';
    return 0;
  }
  return _close(fd);
}

static void fill_stat(struct stat *st, int mode, long long size) {
  memset(st, 0, sizeof *st);
  st->st_mode = (unsigned short)mode;
  st->st_size = (long)size;
}

int superfriendo_fstat(int fd, struct stat *st) {
  struct __stat64 info;
  int slot = dir_slot_index(fd);
  if (st == NULL) {
    errno = EINVAL;
    return -1;
  }
  if (slot >= 0) {
    if (!g_dir_slots[slot].used) {
      errno = EBADF;
      return -1;
    }
    fill_stat(st, _S_IFDIR, 0);
    return 0;
  }
  if (_fstat64(fd, &info) != 0) return -1;
  fill_stat(st, info.st_mode, info.st_size);
  return 0;
}

int superfriendo_lstat(const char *path, struct stat *st) {
  DWORD attrs;
  struct __stat64 info;
  if (path == NULL || st == NULL) {
    errno = EINVAL;
    return -1;
  }
  attrs = GetFileAttributesA(path);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    errno = ENOENT;
    return -1;
  }
  if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
    fill_stat(st, _S_IFLNK, 0);
    return 0;
  }
  if (_stat64(path, &info) != 0) return -1;
  fill_stat(st, info.st_mode, info.st_size);
  return 0;
}

char *superfriendo_realpath(const char *path, char *resolved) {
  if (path == NULL || resolved == NULL) {
    errno = EINVAL;
    return NULL;
  }
  return _fullpath(resolved, path, PATH_MAX);
}

static int resolve_dir(int fd, char resolved[PATH_MAX]) {
  int slot = dir_slot_index(fd);
  if (slot < 0 || !g_dir_slots[slot].used) {
    errno = EBADF;
    return 0;
  }
  strcpy(resolved, g_dir_slots[slot].path);
  return 1;
}

int superfriendo_openat(int dirfd, const char *name, int flags, ...) {
  char dir[PATH_MAX];
  char joined[PATH_MAX];
  mode_t mode = 0;
  if ((flags & _O_CREAT) != 0) {
    va_list args;
    va_start(args, flags);
    mode = (mode_t)va_arg(args, int);
    va_end(args);
  }
  if (!resolve_dir(dirfd, dir) || !join_path(joined, sizeof joined, dir, name)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  return superfriendo_open(joined, flags, mode);
}

int superfriendo_renameat(int from_dir, const char *from, int to_dir, const char *to) {
  char from_base[PATH_MAX];
  char to_base[PATH_MAX];
  char from_path[PATH_MAX];
  char to_path[PATH_MAX];
  if (!resolve_dir(from_dir, from_base) || !resolve_dir(to_dir, to_base) ||
      !join_path(from_path, sizeof from_path, from_base, from) ||
      !join_path(to_path, sizeof to_path, to_base, to)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  if (!MoveFileExA(from_path, to_path, MOVEFILE_REPLACE_EXISTING)) {
    errno = EIO;
    return -1;
  }
  return 0;
}

int superfriendo_unlinkat(int dirfd, const char *name, int flags) {
  char dir[PATH_MAX];
  char joined[PATH_MAX];
  (void)flags;
  if (!resolve_dir(dirfd, dir) || !join_path(joined, sizeof joined, dir, name)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  return _unlink(joined);
}

int superfriendo_mkdir(const char *path, mode_t mode) {
  (void)mode; /* Windows has no per-directory mode bits */
  return _mkdir(path);
}

int superfriendo_rmdir(const char *path) { return _rmdir(path); }

int superfriendo_clock_gettime(int clock_id, struct timespec *ts) {
  static LARGE_INTEGER frequency;
  LARGE_INTEGER counter;
  (void)clock_id;
  if (ts == NULL) {
    errno = EINVAL;
    return -1;
  }
  if (frequency.QuadPart == 0 && !QueryPerformanceFrequency(&frequency)) {
    errno = EIO;
    return -1;
  }
  if (frequency.QuadPart == 0 || !QueryPerformanceCounter(&counter)) {
    errno = EIO;
    return -1;
  }
  ts->tv_sec = (time_t)(counter.QuadPart / frequency.QuadPart);
  ts->tv_nsec =
      (long)(((counter.QuadPart % frequency.QuadPart) * 1000000000LL) / frequency.QuadPart);
  return 0;
}

DIR *superfriendo_opendir(const char *path) {
  char pattern[PATH_MAX];
  DIR *directory;
  size_t used;
  size_t i;
  if (path == NULL) {
    errno = EINVAL;
    return NULL;
  }
  used = strlen(path);
  if (used + 3u > sizeof pattern) {
    errno = ENAMETOOLONG;
    return NULL;
  }
  for (i = 0u; i < used; i++) pattern[i] = path[i] == '/' ? '\\' : path[i];
  if (used > 0u && pattern[used - 1u] != '\\') pattern[used++] = '\\';
  pattern[used++] = '*';
  pattern[used] = '\0';
  directory = (DIR *)calloc(1u, sizeof *directory);
  if (directory == NULL) {
    errno = ENOMEM;
    return NULL;
  }
  directory->handle = FindFirstFileA(pattern, &directory->data);
  if (directory->handle == INVALID_HANDLE_VALUE) {
    free(directory);
    errno = ENOENT;
    return NULL;
  }
  directory->first = 1;
  return directory;
}

struct dirent *superfriendo_readdir(DIR *directory) {
  if (directory == NULL) {
    errno = EINVAL;
    return NULL;
  }
  for (;;) {
    if (directory->done) return NULL;
    if (directory->first) {
      directory->first = 0;
    } else if (!FindNextFileA(directory->handle, &directory->data)) {
      directory->done = 1;
      return NULL;
    }
    if (strcmp(directory->data.cFileName, ".") == 0 ||
        strcmp(directory->data.cFileName, "..") == 0) {
      continue;
    }
    strncpy(directory->entry.d_name, directory->data.cFileName,
            sizeof directory->entry.d_name - 1u);
    directory->entry.d_name[sizeof directory->entry.d_name - 1u] = '\0';
    return &directory->entry;
  }
}

int superfriendo_closedir(DIR *directory) {
  if (directory == NULL) {
    errno = EINVAL;
    return -1;
  }
  if (directory->handle != INVALID_HANDLE_VALUE) FindClose(directory->handle);
  free(directory);
  return 0;
}

#endif /* _WIN32 */
