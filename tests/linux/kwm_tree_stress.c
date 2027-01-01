/* SPDX-License-Identifier: EUPL-1.2 */
/* Host-side invariant checks of the guest's pure placement operations.
 * Integration tests separately inspect T27 execution and framebuffer data. */
#include "kwm.h"
#include <assert.h>
#include <stdlib.h>

static int seen[NODES];

static void walk(int space, int id, int parent)
{
    assert(id >= 0 && id < NODES && !seen[id]);
    seen[id] = 1;
    struct container *p = &wm.node[id];
    assert(p->parent == parent && p->weight >= 0);
    if (id < WINDOWS) {
        assert(wm.owner[id] == space && !wm.floating[id]);
        return;
    }
    assert(p->count >= 2 && p->count <= WINDOWS);
    assert(p->current >= 0 && p->current < p->count);
    for (int j = 0; j < p->count; j++) walk(space, p->child[j], id);
}

static void verify(void)
{
    int active = 0, painted = 0, order[WINDOWS] = {0};
    for (int i = 0; i < NODES; i++) seen[i] = 0;
    for (int i = 0; i < WORKSPACES; i++) {
        struct workspace *s = &wm.space[i];
        if (s->root >= 0) walk(i, s->root, -1);
        if (s->focus >= 0) assert(wm.owner[s->focus] == i);
        else assert(s->root < 0 && !s->full);
    }
    for (int i = WINDOWS; i < NODES; i++) assert(seen[i] == !!wm.node[i].count);
    for (int i = 0; i < WINDOWS; i++) {
        assert(wm.order[i] >= 0 && wm.order[i] < WINDOWS && !order[wm.order[i]]);
        order[wm.order[i]] = 1;
        View *t = &desk.term[i];
        if (desk.tde && wm.owner[i] == MINIMIZED) {
            assert(t->visible && !wm.painted[i] && !seen[i]);
            active++;
            continue;
        }
        assert(t->visible == (wm.owner[i] >= 0));
        active += t->visible;
        if (t->visible) {
            assert(wm.space[wm.owner[i]].focus >= 0);
            assert(seen[i] == !wm.floating[i]);
        }
        if (!wm.painted[i]) continue;
        painted++;
        assert(wm.owner[i] == wm.ws);
        if (wm.space[wm.ws].full) {
            assert(i == desk.focus);
            continue;
        }
        assert(t->w >= MIN_W && t->h >= MIN_H && t->x >= 0 && t->y >= 0);
        assert(t->x+t->w <= desk.width && t->y+t->h <= desk.height-BAR);
        if (wm.floating[i]) continue;
        for (int j = 0; j < i; j++) {
            if (!wm.painted[j] || wm.floating[j]) continue;
            View *other = &desk.term[j];
            assert(t->x+t->w <= other->x || other->x+other->w <= t->x ||
                   t->y+t->h <= other->y || other->y+other->h <= t->y);
        }
    }
    assert(painted == wm.layers && active == desk.count);
    assert(desk.focus == wm.space[wm.ws].focus);
    assert(desk.focus < 0 ? !painted : wm.painted[desk.focus]);
}

static void desktop(int wide)
{
    for (int k = '0'; k <= '9'; k++) {
        wm_key(k, 0);
        while (desk.focus >= 0) wm_close();
    }
    wm_key('1', 0);
    desk.tde = 1;
    desk.width = wide ? 486 : 324;
    desk.height = wide ? 324 : 216;
    for (int i = 0; i < WINDOWS; i++) {
        assert(wm_new());
        windows[desk.focus].calc.value = 27+i;
        wm_minimize();
    }
    assert(!wm_new() && desk.focus < 0 && desk.count == WINDOWS);
    wm_tile_all();
    for (int i = WINDOWS-1; i >= 0; i--) {
        wm_restore(i);
        assert(desk.focus == i && windows[i].calc.value == 27+i);
        wm_layout();
        verify();
    }
    for (int i = 0; i < 10000; i++) {
        switch (rand()%10) {
        case 0: wm_minimize(); break;
        case 1: wm_restore(rand()%WINDOWS); break;
        case 2: wm_tile_all(); break;
        case 3: wm_close(); break;
        case 4: wm_new(); break;
        case 5: wm_float(); break;
        case 6: wm_cycle(); break;
        case 7: wm_toggle_full(); break;
        case 8: wm_key(RIGHT, 1); break;
        default: wm_key('v', 0); break;
        }
        wm_layout();
        verify();
    }
    for (int i = 0; i < WINDOWS; i++) {
        if (!windows[i].visible) continue;
        wm_restore(i);
        wm_close();
    }
    assert(!desk.count);
}

int main(void)
{
    int keys[] = {'\r','\r','\r','\t','v','h','s','w','e','q','q','q',' ',' ','f',
                  '1','2','3','4','5','6','7','8','9','0',UP,LEFT,DOWN,RIGHT};
    wm_init("/");
    for (int i = 0; i < 100000; i++) {
        if (i == 0 || i == 50000) {
            for (int k = '0'; k <= '9'; k++) {
                wm_key(k, 0);
                while (desk.focus >= 0) wm_close();
            }
            assert(!desk.count);
            desk.width = i ? 486 : 324;
            desk.height = i ? 324 : 216;
        }
        wm_key(keys[rand() % (sizeof(keys) / sizeof(keys[0]))], rand()%2);
        wm_layout();
        verify();
        if (i%3 == 0) {
            wm_resize(i%2 ? rand()%800-400 : 0, i%2 ? 0 : rand()%600-300);
            wm_layout();
            verify();
        }
    }
    desktop(0);
    desktop(1);
    return 0;
}
