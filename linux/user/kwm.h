/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KWM_H
#define KWM_H
#include <asm/k3_fb.h>
#include <asm/k3_process.h>
#include "trklibc.h"
#include "trlinux.h"

#define COLS 50
#define LINES 17
#define INPUT 96
struct terminal_window {
    int visible, x, y, w, h;
    int row, column, length;
    char lines[LINES][COLS + 1];
    char input[INPUT];
    char path[256];
};
struct desktop {
    int fd, failed, focus, floating, count;
    int pressed, grab_x, grab_y;
    struct k3fb_batch batch;
    struct terminal_window term[2];
};
extern struct desktop desk;
void kwm_command(struct terminal_window *term, char **envp);
void kwm_print(struct terminal_window *term, const char *s);
int kwm_run(char **envp);
#endif
