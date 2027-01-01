/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"
struct desktop desk;
struct manager wm;
View windows[WINDOWS];
long logs[WINDOWS][LOG_WORDS];
struct browser folders[APP_SLOTS];
struct web_page pages[APP_SLOTS];
int web_cells[APP_SLOTS][WEB_TEXT];
/* One synchronous reader, regardless of the number of open pages. */
char web_source[WEB_SOURCE + 1];
