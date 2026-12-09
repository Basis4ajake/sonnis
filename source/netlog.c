#include "netlog.h"

#include "file_util.h"
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static char ring[NETLOG_LINES][NETLOG_WIDTH];
static int head, count;
static LightLock lock;
static LightLock file_lock; // the worker, diagnostics and the log server all append
static u64 t0;

void netlog_init(void)
{
	LightLock_Init(&lock);
	LightLock_Init(&file_lock);
	t0 = osGetTime();
}

void netlog(const char *fmt, ...)
{
	char msg[NETLOG_WIDTH - 10];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof msg, fmt, ap);
	va_end(ap);

	char line[NETLOG_WIDTH];
	unsigned secs = (unsigned)((osGetTime() - t0) / 1000);
	snprintf(line, sizeof line, "%4u.%u %s", secs, (unsigned)((osGetTime() - t0) / 100 % 10), msg);

	LightLock_Lock(&lock);
	memcpy(ring[(head + count) % NETLOG_LINES], line, sizeof line);
	if (count < NETLOG_LINES) count++;
	else head = (head + 1) % NETLOG_LINES;
	LightLock_Unlock(&lock);

	netlog_file_line(line);
}

void netlog_file_line(const char *line)
{
	// (The SD card's FAT file system has no permissions; the mode is ignored.)
	LightLock_Lock(&file_lock);
	mkdir("sdmc:/3ds", 0700);
	mkdir("sdmc:/3ds/sonnis", 0700);
	FILE *f = file_open_private(NETLOG_FILE, true);
	if (!f) { LightLock_Unlock(&file_lock); return; }
	// Keep the log from growing forever: once it passes NETLOG_FILE_MAX it
	// becomes the single ".old" file and a fresh one is started, so at most
	// two files of that size ever exist.
	long size = -1;
	if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
	if (size > NETLOG_FILE_MAX) {
		fclose(f);
		remove(NETLOG_FILE_OLD); // FAT rename won't replace an existing file
		rename(NETLOG_FILE, NETLOG_FILE_OLD);
		f = file_open_private(NETLOG_FILE, true);
		if (!f) { LightLock_Unlock(&file_lock); return; }
	}
	fprintf(f, "%s\n", line);
	fclose(f);
	LightLock_Unlock(&file_lock);
}

int netlog_copy(char out[][NETLOG_WIDTH], int max)
{
	LightLock_Lock(&lock);
	int n = count < max ? count : max;
	int start = head + (count - n);
	for (int i = 0; i < n; i++) memcpy(out[i], ring[(start + i) % NETLOG_LINES], NETLOG_WIDTH);
	LightLock_Unlock(&lock);
	return n;
}

void netlog_clear(void)
{
	LightLock_Lock(&lock);
	head = count = 0;
	LightLock_Unlock(&lock);
}
