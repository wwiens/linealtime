// Settings and reminders are kept as small binary files in a data folder
// (/var/lib/clockline by default, or $CLOCKLINE_DATA).
#include "ui.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *data_dir(void)
{
    const char *d = getenv("CLOCKLINE_DATA");
    return d && *d ? d : "/var/lib/clockline";
}

static void path_for(const char *key, char *buf, size_t size)
{
    snprintf(buf, size, "%s/%s.bin", data_dir(), key);
}

bool storage_load(const char *key, void *buf, size_t size)
{
    char path[512];
    path_for(key, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(buf, 1, size, f);
    fclose(f);
    return n == size;
}

void storage_save(const char *key, const void *buf, size_t size)
{
    char path[512], tmp[520];
    mkdir(data_dir(), 0755);
    path_for(key, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "clockline: can't save %s: %s\n", path, strerror(errno));
        return;
    }
    fwrite(buf, 1, size, f);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, path);  // atomic replace, so a power cut can't leave half a file
}
