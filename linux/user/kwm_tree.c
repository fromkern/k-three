/* SPDX-License-Identifier: EUPL-1.2 */
/* The tree contains only tiled windows. A branch has at least two
 * children, so WINDOWS - 1 branch slots suffice at any nesting depth. */
#include "kwm.h"

static int index_of(int group, int id)
{
    struct container *p = &wm.node[group];
    for (int i = 0; i < p->count; i++)
        if (p->child[i] == id) return i;
    return -1;
}

int wm_target(int id)
{
    while (id >= WINDOWS) {
        struct container *p = &wm.node[id];
        id = p->child[p->current];
    }
    return id;
}

static int recent(int space, int floating)
{
    for (int i = 0; i < WINDOWS; i++) {
        int id = wm.order[i];
        if (wm.owner[id] == space && (floating < 0 || wm.floating[id] == floating))
            return id;
    }
    return -1;
}

void wm_focus(int id)
{
    struct workspace *ws = &wm.space[wm.ws];
    if (desk.tde && id != desk.focus) desk.zoom = 0;
    ws->focus = desk.focus = id;
    if (id < 0) return;
    int k = 0;
    while (wm.order[k] != id) k++;
    while (k > 0) {
        wm.order[k] = wm.order[k-1];
        k--;
    }
    wm.order[0] = id;
    while (wm.node[id].parent >= 0) {
        int group = wm.node[id].parent;
        wm.node[group].current = index_of(group, id);
        id = group;
    }
}

static void replace(int space, int old, int next)
{
    int parent = wm.node[old].parent;
    if (parent < 0) wm.space[space].root = next;
    else wm.node[parent].child[index_of(parent, old)] = next;
    wm.node[next].parent = parent;
    wm.node[next].weight = wm.node[old].weight;
}

static int wrap(int space, int old, int mode)
{
    int id = WINDOWS;
    while (wm.node[id].count) id++;
    struct container *p = &wm.node[id];
    replace(space, old, id);
    p->count = 1;
    p->current = 0;
    p->mode = mode;
    p->child[0] = old;
    wm.node[old].parent = id;
    return id;
}

static void equalize(struct container *p)
{
    for (int i = 0; i < p->count; i++)
        wm.node[p->child[i]].weight = 1;
}

static void insert(int group, int position, int id)
{
    struct container *p = &wm.node[group];
    for (int i = p->count; i > position; i--)
        p->child[i] = p->child[i-1];
    if (position <= p->current) p->current++;
    p->child[position] = id;
    p->count++;
    wm.node[id].parent = group;
    equalize(p);
}

static void attach(int space, int id)
{
    struct workspace *ws = &wm.space[space];
    int target = wm_target(ws->root);
    wm.owner[id] = space;
    wm.node[id].parent = -1;
    wm.node[id].weight = 1;
    if (ws->focus < 0) ws->focus = id;
    if (wm.floating[id]) return;
    if (target < 0) {
        ws->root = id;
        return;
    }
    int group = wm.node[target].parent;
    if (group < 0 || (ws->split && wm.node[group].mode != ws->split))
        group = wrap(space, target, ws->split ? ws->split : HORIZONTAL);
    insert(group, index_of(group, target) + 1, id);
    ws->split = 0;
}

static void detach(int id)
{
    int space = wm.owner[id], group = wm.node[id].parent;
    wm.owner[id] = -1;
    wm.node[id].parent = -1;
    if (wm.floating[id]) return;
    if (group < 0) {
        wm.space[space].root = -1;
        return;
    }
    struct container *p = &wm.node[group];
    int k = index_of(group, id);
    p->count--;
    for (int i = k; i < p->count; i++) p->child[i] = p->child[i+1];
    if (p->count == 1) {
        replace(space, group, p->child[0]);
        p->count = 0;
    } else {
        if (p->current > k || p->current == p->count) p->current--;
        equalize(p);
    }
}

static void leave(int dest)
{
    int id = desk.focus;
    if (id < 0) return;
    detach(id);
    wm.space[wm.ws].full = wm.space[wm.ws].split = 0;
    wm_focus(recent(wm.ws, -1));
    if (dest >= 0) attach(dest, id);
    else {
        desk.term[id].visible = 0;
        desk.count--;
    }
}

void wm_close(void)
{
    leave(-1);
}

/* Minimized views retain their data and slots but have no layout node.
 * TDE has a single workspace. Only owner -1 is free for allocation. */
void wm_minimize(void)
{
    int id = desk.focus;
    if (id < 0) return;
    detach(id);
    wm.owner[id] = MINIMIZED;
    wm.space[wm.ws].full = wm.space[wm.ws].split = 0;
    wm_focus(recent(wm.ws, -1));
}

void wm_restore(int id)
{
    if (wm.owner[id] == MINIMIZED) attach(wm.ws, id);
    if (wm.owner[id] == wm.ws) wm_focus(id);
}

void wm_tile_all(void)
{
    wm.tiled = !wm.tiled;
    desk.zoom = wm.space[wm.ws].full = wm.space[wm.ws].split = 0;
    for (int i = 0; i < WINDOWS; i++) {
        if (wm.owner[i] == MINIMIZED) wm.floating[i] = !wm.tiled;
        if (wm.owner[i] != wm.ws || wm.floating[i] != wm.tiled) continue;
        detach(i);
        wm.floating[i] = !wm.tiled;
        attach(wm.ws, i);
    }
    wm_focus(desk.focus);
}

void wm_init(const char *home)
{
    desk.term = windows;
    desk.i3 = 1;
    desk.focus = -1;
    tr_strcpy_checked(wm.home, sizeof(wm.home), home);
    for (int i = 0; i < WORKSPACES; i++)
        wm.space[i].root = wm.space[i].focus = -1;
    for (int i = 0; i < WINDOWS; i++) {
        wm.owner[i] = -1;
        wm.order[i] = i;
    }
}

int wm_new(void)
{
    if (desk.count >= WINDOWS) {
        wm.message = "Window limit reached";
        return 0;
    }
    int id = 0;
    while (wm.owner[id] != -1) id++;
    wm_prepare(id, desk.focus < 0 ? wm.home : desk.term[desk.focus].path);
    View *t = &desk.term[id];
    t->fx = (desk.width - t->fw)/2;
    t->fy = (desk.height - BAR - t->fh)/2;
    wm.floating[id] = desk.tde && !wm.tiled;
    if (desk.tde) {
        wm.peek[id] = 0;
        t->fx += (id%3-1)*14;
        t->fy += (id%3-1)*12;
    }
    attach(wm.ws, id);
    wm_focus(id);
    desk.count++;
    wm.space[wm.ws].full = 0;
    wm_layout();
    return 1;
}

void wm_cycle(void)
{
    for (int i = 1; i <= WINDOWS; i++) {
        int id = (desk.focus + i) % WINDOWS;
        if (wm.owner[id] == wm.ws || (desk.tde && wm.owner[id] == MINIMIZED)) {
            wm_restore(id);
            return;
        }
    }
}

void wm_float(void)
{
    int id = desk.focus;
    if (id < 0) return;
    if (desk.tde) desk.zoom = 0;
    wm.space[wm.ws].full = 0;
    detach(id);
    wm.floating[id] = !wm.floating[id];
    attach(wm.ws, id);
    wm_focus(id);
}

void wm_toggle_full(void)
{
    struct workspace *ws = &wm.space[wm.ws];
    if (desk.focus >= 0) ws->full = !ws->full;
}

static void measure(int id)
{
    struct container *p = &wm.node[id];
    int w = 0, h = 0;
    if (id < WINDOWS) {
        p->minw = MIN_W;
        p->minh = MIN_H;
        return;
    }
    for (int i = 0; i < p->count; i++) {
        int child = p->child[i];
        struct container *q = &wm.node[child];
        measure(child);
        if (p->mode == HORIZONTAL) w += q->minw + (i ? GAP : 0);
        else if (q->minw > w) w = q->minw;
        if (p->mode == VERTICAL) h += q->minh + (i ? GAP : 0);
        else if (q->minh > h) h = q->minh;
    }
    p->minw = w;
    p->minh = h + (p->mode == TABBED ? 13 : p->mode == STACKING ? 13*p->count : 0);
}

static void show(int id, int x, int y, int w, int h)
{
    View *t = &desk.term[id];
    t->x = x;
    t->y = y;
    t->w = w;
    t->h = h;
    wm.painted[id] = 1;
    wm.stack[wm.layers++] = id;
}

static void arrange(int id, int x, int y, int w, int h)
{
    struct container *p = &wm.node[id];
    p->x = x;
    p->y = y;
    p->w = w;
    p->h = h;
    if (id < WINDOWS) {
        show(id, x, y, w, h);
        return;
    }
    /* If the requested partition no longer fits, retain the tree and
     * expose its children as tabs. A later resize restores the split. */
    p->shown = w < p->minw || h < p->minh ? TABBED : p->mode;
    p->headers = 0;
    if (p->shown >= TABBED) {
        p->headers = p->shown == STACKING ? 13*p->count : h >= MIN_H+13 ? 13 : 0;
        arrange(p->child[p->current], x, y+p->headers, w, h-p->headers);
        return;
    }
    int horizontal = p->mode == HORIZONTAL;
    int spare = horizontal ? w - p->minw : h - p->minh;
    int total = 0;
    for (int i = 0; i < p->count; i++) total += wm.node[p->child[i]].weight;
    for (int i = 0; i < p->count; i++) {
        struct container *q = &wm.node[p->child[i]];
        int part = total ? spare * q->weight / total : spare / (p->count-i);
        total -= q->weight;
        spare -= part;
        if (horizontal) {
            arrange(p->child[i], x, y, q->minw + part, h);
            x += q->minw + part + GAP;
        } else {
            arrange(p->child[i], x, y, w, q->minh + part);
            y += q->minh + part + GAP;
        }
    }
}

void wm_layout(void)
{
    struct workspace *ws = &wm.space[wm.ws];
    wm.layers = 0;
    for (int i = 0; i < WINDOWS; i++) wm.painted[i] = 0;
    for (int i = WINDOWS; i < NODES; i++) wm.node[i].shown = 0;
    if (ws->full && desk.focus >= 0) {
        show(desk.focus, -1, -15, desk.width+2, desk.height+16);
        return;
    }
    if (desk.tde && desk.zoom && desk.focus >= 0) {
        show(desk.focus, 0, 0, desk.width, desk.height - BAR);
        return;
    }
    if (ws->root >= 0) {
        measure(ws->root);
        arrange(ws->root, 0, 0, desk.width, desk.height - BAR);
    }
    for (int i = WINDOWS-1; i >= 0; i--) {
        int id = wm.order[i];
        if (wm.owner[id] == wm.ws && wm.floating[id]) {
            View *t = &desk.term[id];
            show(id, t->fx, t->fy, t->fw, t->fh);
        }
    }
}

/* Use remaining pixels above the subtree minima as weights. Moving one
 * divider conserves the pair's span and leaves every other child fixed. */
void wm_drag(int group, int left, int delta)
{
    struct container *p = &wm.node[group];
    int h = p->shown == HORIZONTAL;
    if ((!h && p->shown != VERTICAL) || left < 0 || left+1 >= p->count) return;
    for (int i = 0; i < p->count; i++) {
        struct container *q = &wm.node[p->child[i]];
        q->weight = h ? q->w - q->minw : q->h - q->minh;
    }
    struct container *a = &wm.node[p->child[left]], *b = &wm.node[p->child[left+1]];
    delta = bound(delta, -a->weight, b->weight);
    a->weight += delta;
    b->weight -= delta;
}

void wm_resize(int dx, int dy)
{
    int id = desk.focus;
    if (id < 0 || wm.space[wm.ws].full) return;
    if (wm.floating[id]) {
        View *t = &desk.term[id];
        t->fw = bound(t->fw + dx, MIN_W, desk.width - t->fx);
        t->fh = bound(t->fh + dy, MIN_H, desk.height - BAR - t->fy);
        return;
    }
    while (wm.node[id].parent >= 0) {
        int group = wm.node[id].parent;
        struct container *p = &wm.node[group];
        if (p->shown == (dx ? HORIZONTAL : VERTICAL)) {
            int k = index_of(group, id);
            int d = dx ? dx : dy;
            if (k+1 < p->count) wm_drag(group, k, d);
            else wm_drag(group, k-1, -d);
            return;
        }
        id = group;
    }
}

int wm_direction(int c)
{
    if (c == 'j' || c == LEFT) return LEFT;
    if (c == 'k' || c == DOWN) return DOWN;
    if (c == 'l' || c == UP) return UP;
    if (c == ';' || c == RIGHT) return RIGHT;
    return 0;
}

static void direction(int d, int move)
{
    int id = desk.focus, horizontal = d == LEFT || d == RIGHT;
    int step = d == LEFT || d == UP ? -1 : 1;
    int axis = horizontal ? HORIZONTAL : VERTICAL;
    if (id < 0) return;
    if (wm.floating[id]) {
        View *t = &desk.term[id];
        if (!move) wm_cycle();
        else if (horizontal) t->fx = bound(t->fx + step*12, 0, desk.width - t->fw);
        else t->fy = bound(t->fy + step*12, 0, desk.height - BAR - t->fh);
        return;
    }
    while (wm.node[id].parent >= 0) {
        int group = wm.node[id].parent;
        struct container *p = &wm.node[group];
        int k = index_of(group, id), next = k + step;
        int mode = p->shown ? p->shown : p->mode;
        if ((mode == axis || mode == (horizontal ? TABBED : STACKING)) &&
            next >= 0 && next < p->count) {
            int sibling = p->child[next];
            if (!move) wm_focus(wm_target(sibling));
            else if (id == desk.focus) {
                p->child[k] = sibling;
                p->child[next] = id;
                wm_focus(id);
            } else {
                /* Moving out of a nested branch. The ancestor survives
                 * even when removing the leaf collapses its parent. */
                int leaf = desk.focus;
                detach(leaf);
                wm.owner[leaf] = wm.ws;
                insert(group, next + (step > 0), leaf);
                wm_focus(leaf);
            }
            return;
        }
        id = group;
    }
    if (move && id != desk.focus && wm.node[id].mode != axis) {
        int leaf = desk.focus;
        detach(leaf);
        wm.owner[leaf] = wm.ws;
        int group = wrap(wm.ws, wm.space[wm.ws].root, axis);
        insert(group, step > 0, leaf);
        wm_focus(leaf);
    }
}

void wm_key(int c, int shift)
{
    struct workspace *ws = &wm.space[wm.ws];
    int id = desk.focus, d = wm_direction(c);
    wm.mode = 0;
    desk.pressed = 0;
    if (c >= '0' && c <= '9') {
        int dest = c == '0' ? 9 : c - '1';
        if (dest == wm.ws) return;
        if (shift) leave(dest);
        else {
            wm.ws = dest;
            wm_focus(wm.space[dest].focus);
        }
    } else if (c == '\r' || c == '\n') wm_new();
    else if (c == '\t') wm_cycle();
    else if (c == 'd') {
        wm.mode = MENU;
        wm.choice = TERMINAL;
        wm.input[0] = wm.length = 0;
    } else if (c == 'e' && shift) wm.mode = QUIT;
    else if (c == 'h' || c == 'v') ws->split = c == 'h' ? HORIZONTAL : VERTICAL;
    else if (id < 0) return;
    else if (d) direction(d, shift);
    else if (c == 'q') wm_close();
    else if (c == 'f') wm_toggle_full();
    else if (c == 'r' && !ws->full) wm.mode = SIZING;
    else if (c == ' ' && shift) wm_float();
    else if (c == ' ') {
        int next = recent(wm.ws, !wm.floating[id]);
        if (next >= 0) wm_focus(next);
    } else if ((c == 'w' || c == 's' || c == 'e') && !wm.floating[id]) {
        int parent = wm.node[id].parent;
        int mode = parent >= 0 ? wm.node[parent].mode : ws->split;
        int next = c == 'w' ? TABBED : c == 's' ? STACKING :
                   mode == HORIZONTAL ? VERTICAL : HORIZONTAL;
        if (parent < 0) ws->split = next;
        else {
            wm.node[parent].mode = next;
            equalize(&wm.node[parent]);
            ws->split = 0;
        }
    }
}
