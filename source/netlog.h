// netlog: a small ring buffer of network events/failures, viewable on the
// device (Settings > Network log) and appended to sdmc:/3ds/sonnis/debug.log.
// Thread-safe; called from the worker, read by the UI.
#pragma once

#define NETLOG_LINES 18
#define NETLOG_WIDTH 112

#define NETLOG_FILE "sdmc:/3ds/sonnis/debug.log"
#define NETLOG_FILE_OLD "sdmc:/3ds/sonnis/debug.old.log"
#define NETLOG_FILE_MAX (256 * 1024) // rotate once the file is larger than this

void netlog_init(void);
void netlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Copies up to max most-recent lines (oldest first). Returns count.
int netlog_copy(char out[][NETLOG_WIDTH], int max);
void netlog_clear(void);

// Appends one line to the log file only (not the on-screen ring), rotating
// the file when it gets too large. Used for diagnostics output.
void netlog_file_line(const char *line);
