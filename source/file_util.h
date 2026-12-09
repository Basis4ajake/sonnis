// file_util: opening files for writing with owner-only permissions.
//
// fopen(path, "w"/"a") creates a missing file with mode 0666 (less the
// umask). These open it with 0600 instead. The SD card's FAT file system has
// no permissions, so on the console the mode is ignored; it matters for the
// host tests and keeps the intent explicit.
#pragma once
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>

// Opens `path` for writing, creating it owner-only if missing. `append`
// keeps the contents and writes at the end; otherwise the file is truncated.
// Returns NULL on failure, like fopen().
static inline FILE *file_open_private(const char *path, bool append)
{
	int fd = open(path, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0600);
	if (fd < 0) return NULL;
	FILE *f = fdopen(fd, append ? "a" : "w");
	if (!f) close(fd);
	return f;
}
