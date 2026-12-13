/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_ENGINE_H
#define KINIT_ENGINE_H
#include "config.h"
#include "lifecycle.h"
struct ki_engine {
    const struct ki_service *services; /* Must remain alive and immutable. */
    struct ki_life life[KI_MAX_SERVICES];
    int order[KI_MAX_SERVICES];
    int count;
    int selected;
    int begun[KI_MAX_SERVICES];
    int blocked[KI_MAX_SERVICES];
    int shutdown;
};
int ki_engine_init(struct ki_engine *engine, const struct ki_service *services,
                   int count, const char *target, struct ki_config_error *error);
/* One action at a time; independent units can be launched without waiting for
 * earlier units to finish. Caller acknowledges via life API before polling again.
 * SPAWN success must mean exec loaded, not merely fork returned. */
int ki_engine_next(struct ki_engine *engine, long now, int *service);
int ki_engine_shutdown(struct ki_engine *engine);
#endif
