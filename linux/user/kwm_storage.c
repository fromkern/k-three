/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"
struct desktop desk;

/* Independent writable objects fit k3cc's 3^8-cell aggregate bound. */
char log_a[SCROLL], log_b[SCROLL];
struct browser files_a, files_b;
