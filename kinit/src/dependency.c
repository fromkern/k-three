/* SPDX-License-Identifier: EUPL-1.2 */
#include "config.h"
static int equal(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a[i] == b[i];
}
static int before(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a[i] < b[i];
}
static int fail(struct ki_config_error *error, int code, const char *msg)
{
    int i = 0;
    if (error) {
        error->line = 0;
        error->code = code;
        while (msg[i]) { error->message[i] = msg[i]; i++; }
        error->message[i] = 0;
    }
    return -1;
}
int ki_service_index(const struct ki_service *services, int count, const char *name)
{
    int i;
    if (!services || !name || count < 0 || count > KI_MAX_SERVICES) return -1;
    for (i = 0; i < count; i++) if (equal(services[i].name, name)) return i;
    return -1;
}
int ki_order(const struct ki_service *services, int count, const char *root,
             int *order, int *order_count, struct ki_config_error *error)
{
    int selected[KI_MAX_SERVICES];
    int emitted[KI_MAX_SERVICES];
    int edges[KI_MAX_SERVICES][KI_MAX_SERVICES];
    int i;
    int j;
    int changed = 1;
    int total = 0;
    if (order_count) *order_count = 0;
    if (error) { error->line = 0; error->code = 0; error->message[0] = 0; }
    if (!services || !order || !order_count || count < 0 || count > KI_MAX_SERVICES)
        return fail(error, KI_E_BOUND, "invalid graph size or pointer");
    for (i = 0; i < count; i++) {
        if (!services[i].name[0] || services[i].after_count < 0 ||
            services[i].after_count > KI_MAX_DEPS || services[i].requires_count < 0 ||
            services[i].requires_count > KI_MAX_DEPS || services[i].wants_count < 0 ||
            services[i].wants_count > KI_MAX_DEPS)
            return fail(error, KI_E_BOUND, "invalid unit or dependency count");
        for (j = 0; j < i; j++) if (equal(services[i].name, services[j].name))
            return fail(error, KI_E_DUPLICATE, "duplicate unit name");
        selected[i] = !root && services[i].enabled == 1;
        emitted[i] = 0;
        for (j = 0; j < count; j++) edges[i][j] = 0;
    }
    if (root) {
        i = ki_service_index(services, count, root);
        if (i < 0) return fail(error, KI_E_MISSING, "requested root unit does not exist");
        selected[i] = 1;
    }
    while (changed) {
        changed = 0;
        for (i = 0; i < count; i++) if (selected[i]) {
            for (j = 0; j < services[i].requires_count + services[i].wants_count; j++) {
                int required = j < services[i].requires_count;
                const char *name;
                int index;
                if (required) name = services[i].requires[j];
                else name = services[i].wants[j - services[i].requires_count];
                index = ki_service_index(services, count, name);
                if (index < 0) {
                    if (required) return fail(error, KI_E_MISSING, "required dependency does not exist");
                } else if (!selected[index]) { selected[index] = 1; changed = 1; }
            }
        }
    }
    for (i = 0; i < count; i++) if (selected[i]) {
        total++;
        for (j = 0; j < services[i].requires_count + services[i].wants_count + services[i].after_count; j++) {
            const char *name;
            int index;
            if (j < services[i].requires_count) name = services[i].requires[j];
            else if (j < services[i].requires_count + services[i].wants_count)
                name = services[i].wants[j - services[i].requires_count];
            else name = services[i].after[j - services[i].requires_count - services[i].wants_count];
            index = ki_service_index(services, count, name);
            if (index >= 0 && selected[index]) edges[i][index] = 1;
        }
    }
    while (*order_count < total) {
        int candidate = -1;
        for (i = 0; i < count; i++) if (selected[i] && !emitted[i]) {
            int blocked = 0;
            for (j = 0; j < count; j++) if (edges[i][j] && !emitted[j]) blocked = 1;
            if (!blocked && (candidate < 0 || before(services[i].name, services[candidate].name)))
                candidate = i;
        }
        if (candidate < 0) {
            *order_count = 0;
            return fail(error, KI_E_CYCLE, "dependency ordering cycle");
        }
        order[(*order_count)++] = candidate;
        emitted[candidate] = 1;
    }
    return 0;
}
void ki_shutdown_order(int *order, int count)
{
    int i;
    if (!order || count < 0 || count > KI_MAX_SERVICES) return;
    for (i = 0; i < count / 2; i++) {
        int temporary = order[i];
        order[i] = order[count - 1 - i];
        order[count - 1 - i] = temporary;
    }
}
