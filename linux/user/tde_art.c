/* SPDX-License-Identifier: EUPL-1.2 */
/* A 162-unit landscape. Both display sizes use integer pixel runs. */
#include "kwm.h"

static void pine(int x, int floor, int size, int s)
{
    int top = floor - size*s;
    rect(x, top, s, size*s, BLACK);
    for (int i = 1; i <= 6; i++) {
        int half = (size*i/32 + 1)*s;
        int y = top + size*i/8*s;
        int tier = (size/16+1)*s;
        rect(x-half, y, 2*half+s, tier, BLACK);
        rect(x-half/2, y-tier, half+s, tier, BLACK);
    }
}

static void landscape(int s)
{
    int w = desk.width, h = desk.height - BAR;
    int dawn = wm.theme == 1;
    int ember = wm.theme == 2;
    int sun = dawn ? WHITE : GOLD;
    rect(0, 0, w, h, dawn ? SEA : ember ? BLACK : NAVY);
    rect(0, 20*s, w, 49*s, dawn ? 5 : ember ? 9 : 10);
    rect(0, 30*s, w, 39*s, dawn ? ICE : ember ? 18 : 11);
    rect(0, 39*s, w, 30*s, dawn ? CYAN : PEACH);
    rect(0, 48*s, w, 21*s, dawn ? MINT : 21);
    rect(0, 56*s, w, 13*s, dawn ? WHITE : 25);
    for (int i = 1; i < 30; i++) {
        int x = (i*53%156+2)*s, y = (i*i*13%35+1)*s;
        int ink = i%3 ? ICE : WHITE;
        if (i%7 == 0) {
            rect(x-s, y, 2*s+1, 1, ink);
            rect(x, y-s, 1, 2*s+1, ink);
        } else rect(x, y, 2, 2, ink);
    }
    /* Reflected sunset with progressively wider gaps at the horizon. */
    int radius = 0;
    for (int i = 20; i >= 0; i--) {
        while ((radius+1)*(radius+1) + i*i <= 400) radius++;
        int x = (102-radius)*s, width = (2*radius+1)*s;
        rect(x, (43-i)*s, width, s, sun);
        if (i && (i < 6 || i%4 != 2))
            rect(x, (43+i)*s, width, i > 12 ? s-1 : s, sun);
    }
    for (int i = 0; i < 6; i++) {
        int x = (i*37%119)*s, y = (33+i*9%19)*s;
        rect(x, y, 22*s, s, dawn ? WHITE : 25);
        rect(x+5*s, y-s, 9*s, s, dawn ? WHITE : 25);
    }
    /* Ridges share endpoints. Small height variations break up the slopes. */
    for (int i = 0; i < 81; i++) {
        int x = i*2;
        int a = x < 55 ? 55-x : x-55, b = x < 140 ? 140-x : x-140;
        int z = bound((a*2/3)+27, 27, 64);
        if (b/2+39 < z) z = b/2+39;
        z += (i/3*7%5)-2;
        rect(x*s, z*s, 2*s, (69-z)*s, dawn ? SEA : 10);
        if (a < 14 || b < 10)
            rect(x*s, z*s, 2*s, (i*3%5+1)*s, dawn ? MINT : 23);
        int edge = x < 96 ? x/3+40 : 67-(x-96)/3;
        edge = bound(edge + i*13%4, 40, 68);
        rect(x*s, edge*s, 2*s, (69-edge)*s, NAVY);
    }
    rect(0, 69*s, w, h-69*s, dawn ? 5 : ember ? 18 : 11);
    rect(0, 77*s, w, h-77*s, dawn ? SEA : ember ? 9 : 10);
    rect(0, 88*s, w, h-88*s, NAVY);
    for (int i = 0; i < 21; i++) {
        int width = 22-i + i*3%7;
        rect((102-width/2+i*5%7-3)*s, (69+i)*s, width*s, i%3 ? 1 : s,
             i < 7 ? sun : dawn ? CYAN : PEACH);
        rect((i*31%149)*s, (71+i*17%22)*s, (i%9+1)*s, 1, dawn ? ICE : PEACH);
    }
    for (int i = 0; i < 27; i++) {
        int y = (77+i*3/4+i%3)*s;
        rect(i*3*s, y, 3*s, h-y, BLACK);
        rect(w-(i+1)*2*s, y, 2*s, h-y, BLACK);
    }
    for (int i = 0; i < 6; i++) {
        pine((8+i*11)*s, (82+i*3)*s, 36-i*5+i*7%9, s);
        pine((152-i*8)*s, (84+i*3)*s, 44-i*7+i*3%8, s);
    }
}

int tde_accent(void)
{
    return wm.theme == 1 ? MINT : wm.theme == 2 ? GOLD : PEACH;
}

/* The same small original icons appear in the launcher and on the desktop. */
void tde_icon(int app, int x, int y)
{
    int accent = tde_accent();
    if (app == FILES) {
        rect(x, y+1, 9, 4, GOLD);
        rect(x, y+4, 20, 12, 21);
        rect(x+2, y+6, 16, 6, WHITE);
        rect(x, y+8, 20, 8, GOLD);
    } else if (app == KWEB) {
        rect(x+4, y, 12, 16, CYAN);
        rect(x+2, y+2, 16, 12, CYAN);
        rect(x+7, y+1, 6, 14, SEA);
        rect(x+8, y+2, 4, 12, CYAN);
        rect(x+2, y+7, 16, 2, SEA);
        rect(x+4, y+3, 3, 2, WHITE);
    } else if (app == CALC) {
        rect(x+3, y, 14, 16, WHITE);
        rect(x+5, y+2, 10, 4, SEA);
        for (int i = 0; i < 6; i++)
            rect(x+5+i%3*4, y+8+i/3*4, 2, 2, i==5 ? 18 : NAVY);
    } else if (app == TDE_SETTINGS) {
        for (int i = 0; i < 3; i++) {
            rect(x+1, y+2+i*5, 18, 2, WHITE);
            rect(x+4+i*5, y+1+i*5, 4, 4, i==1 ? GOLD : CYAN);
        }
    } else {
        rect(x, y, 20, 16, app == ABOUT ? accent : MINT);
        rect(x+1, y+3, 18, 12, BLACK);
        if (app == MONITOR) {
            for (int i = 0; i < 3; i++) rect(x+4+i*5, y+10-2*i, 3, 3+2*i, i==2 ? GOLD : MINT);
        } else text(x+4, y+5, app == ABOUT ? "T3" : ">_", WHITE, 2);
    }
}

/* Opaque windows cover their previous pixels when they stay put or grow.
 * Restore exposed background before painting the new stack in z order. */
static void expose(struct bounds *old)
{
    struct bounds *b = &wm.damage;
    if (!old->right) return;
    if (old->left < b->left) b->left = old->left;
    if (old->top < b->top) b->top = old->top;
    if (old->right > b->right) b->right = old->right;
    if (old->bottom > b->bottom) b->bottom = old->bottom;
}

static int damage(void)
{
    struct bounds *b = &wm.damage;
    int style = 1 + wm.theme + 3*wm.plain;
    int reset = wm.background != style;
    wm.background = style;
    b->left = desk.width;
    b->top = desk.height;
    b->right = b->bottom = 0;
    expose(&wm.overlay);
    for (int id = 0; id < WINDOWS; id++) {
        struct bounds *old = &wm.old[id];
        if (!wm.painted[id]) {
            expose(old);
            old->right = 0;
            continue;
        }
        View *t = &desk.term[id];
        int right = t->x+t->w, bottom = t->y+t->h;
        if (old->right) {
            int covers_x = t->x <= old->left && right >= old->right;
            int covers_y = t->y <= old->top && bottom >= old->bottom;
            if (!covers_x || !covers_y) {
                /* A one-axis drag only exposes the trailing strip. */
                if (covers_y && right >= old->right && t->x < old->right)
                    old->right = t->x;
                else if (covers_y && t->x <= old->left && right > old->left)
                    old->left = right;
                else if (covers_x && bottom >= old->bottom && t->y < old->bottom)
                    old->bottom = t->y;
                else if (covers_x && t->y <= old->top && bottom > old->top)
                    old->top = bottom;
                expose(old);
            }
        }
        old->left = t->x;
        old->top = t->y;
        old->right = right;
        old->bottom = bottom;
    }
    if (reset) {
        b->left = b->top = 0;
        b->right = desk.width;
        b->bottom = desk.height-BAR;
    }
    wm.clipping = !reset && b->right;
    return b->right;
}

void tde_desktop(void)
{
    if (!damage()) return;
    if (wm.plain) rect(0, 0, desk.width, desk.height-BAR, wm.theme == 1 ? SEA : NAVY);
    else landscape(desk.width/162);
    wm.clipping = 0;
    /* Icons contain transparent glyphs. Repaint a whole intersecting
     * icon on its original backing plate, never a partial stamp. */
    for (int i = 0; i < tde_icons(); i++) {
        int app = tde_shortcut(i), y = 10+i*tde_pitch();
        if (wm.damage.left >= 61 || y >= wm.damage.bottom || y+31 <= wm.damage.top)
            continue;
        const char *name = tde_label(app);
        int n = tr_strlen(name)*6;
        rect(24, y+2, 20, 16, BLACK);
        tde_icon(app, 22, y);
        rect(30-n/2, y+20, n+4, 11, BLACK);
        text(33-n/2, y+22, name, WHITE, 9);
    }
    wm_flush();
}
