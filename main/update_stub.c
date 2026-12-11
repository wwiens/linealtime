// Stand-in for software updates where there are none: the Pi (updated with
// git and linux/install.sh) and the host preview. The preview shows the
// Software screen with made-up values; UPDATE_DEMO=receiving, installed,
// failed or rollback shows the other states.
#include "ui.h"
#include <stdlib.h>
#include <string.h>

#ifdef CAL_FIXTURE
const bool update_supported = true;
static const char *demo(void)
{
    const char *d = getenv("UPDATE_DEMO");
    return d ? d : "";
}
#else
const bool update_supported = false;
static const char *demo(void)
{
    return "";
}
#endif

void update_start(void) {}
void update_tick(void) {}

const char *update_version(void)
{
    return "e09d0af";
}

const char *update_built(void)
{
    return "Dec 10 2026, 3:05 PM";
}

const char *update_note(void)
{
    if (!strcmp(demo(), "rollback")) return "Version 4f1c2aa didn't work, so the clock went back to this one.";
    return "";
}

bool update_note_is_problem(void)
{
    return !strcmp(demo(), "rollback");
}

const char *update_chip_version(void)
{
    return update_supported ? "3.1.0" : "";
}

bool update_server_start(char *address, int size)
{
    if (!update_supported) return false;
    strncpy(address, "http://192.168.1.50", size - 1);
    address[size - 1] = 0;
    return true;
}

void update_server_stop(void) {}
bool update_wants_dark(void) { return false; }
void update_is_dark(bool dark) { (void)dark; }

void update_get_status(update_status_t *out)
{
    const char *d = demo();
    out->state = !strcmp(d, "receiving")   ? update_receiving
                 : !strcmp(d, "installed") ? update_installed
                 : !strcmp(d, "failed")    ? update_failed
                                           : update_waiting;
    out->percent = 42;
    out->why = "That file isn't Lineal Time firmware for this board.";
}
