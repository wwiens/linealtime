// Settings and reminders are kept as small binary files in a data folder
// (/var/lib/linealtime by default, or $LINEALTIME_DATA).
#include "ui.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *data_dir(void)
{
    const char *d = getenv("LINEALTIME_DATA");
    return d && *d ? d : "/var/lib/linealtime";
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
    bool longer = fgetc(f) != EOF;  // a file of another size is from another version
    fclose(f);
    return n == size && !longer;
}

void storage_save(const char *key, const void *buf, size_t size)
{
    char path[512], tmp[520];
    mkdir(data_dir(), 0755);
    path_for(key, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "linealtime: can't save %s: %s\n", path, strerror(errno));
        return;
    }
    bool ok = fwrite(buf, 1, size, f) == size && fflush(f) == 0 && fsync(fileno(f)) == 0;
    ok = fclose(f) == 0 && ok;
    // Replace the old file only with a whole new one, so a full card or a power
    // cut can't leave half a file.
    if (!ok || rename(tmp, path) != 0) {
        fprintf(stderr, "linealtime: can't save %s: %s\n", path, strerror(errno));
        unlink(tmp);
    }
}
