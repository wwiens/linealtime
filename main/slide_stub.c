// No sliding on the preview or the Pi: swipes switch faces instantly.
#include "ui.h"

bool slide_available(void) { return false; }
void slide_forget(void) {}
bool slide_has(int side) { (void)side; return false; }
void slide_prepare(int side, lv_obj_t *screen) { (void)side, (void)screen; }
void slide_keep_current_as(int side) { (void)side; }
void slide_touch(void) {}
bool slide_drag(int dx) { (void)dx; return false; }
void slide_release(int pos, float speed) { (void)pos, (void)speed; }
int slide_result(void) { return slide_back; }
bool slide_busy(void) { return false; }
void slide_end(void) {}
void slide_log(const char *what, int ms) { (void)what, (void)ms; }
void slide_finish_now(void) {}
void slide_adopt(int side) { (void)side; }
bool slide_vertical_available(void) { return false; }
bool slide_vstart(int dir, lv_obj_t *screen) { (void)dir, (void)screen; return false; }
