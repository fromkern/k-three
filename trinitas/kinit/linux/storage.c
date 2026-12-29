/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"
struct km_manager manager;
struct ki_service km_units[KM_MAX], km_staging[KM_MAX];
struct ki_logger km_journal;
struct kc_reply km_output;
union km_buffer km_buffer;
char km_description[KM_MAX][KM_DESCRIPTION], km_pending[KM_MAX][KM_DESCRIPTION];
char km_override[KM_MAX][KM_OVERRIDE];
char km_reload[KM_MAX][KC_TEXT], km_pending_reload[KM_MAX][KC_TEXT];
long km_pending_watchdog[KM_MAX];
struct km_trigger km_pending_trigger[KM_MAX], km_triggers[KM_MAX];
