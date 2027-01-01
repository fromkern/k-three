/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_UAPI_FB_H
#define K3_UAPI_FB_H

/* K3 native framebuffer. Lengths, coordinates and colors are T27 cells.
 * Ordered rectangles use half-open extents. Color = 9 * R + 3 * G + B. */
#define K3FB_INFO 0x4b31
#define K3FB_RECTS 0x4b32
#define K3FB_PRESENT 0x4b33
#define K3FB_STAMPS 0x4b34
#define K3FB_MAX_RECTS 81

struct k3fb_info {
    int width, height, colors, attached;
};
struct k3fb_rect {
    int x, y, width, height, color;
};
struct k3fb_batch {
    int count;
    struct k3fb_rect rects[K3FB_MAX_RECTS];
};
/* Transparent 5x7 masks. A nonzero trit draws the specified color.
 * first = c0 + 3^7*c1 + 3^14*c2, last = c3 + 3^7*c4. */
struct k3fb_stamp {
    int x, y, color;
    long first, last;
};
struct k3fb_stamps {
    int count;
    struct k3fb_stamp items[K3FB_MAX_RECTS];
};
#endif
