/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KNET_CRYPTO_H
#define KNET_CRYPTO_H
#include <uapi/asm/k3_crypto.h>
int knet_crypto_call(unsigned long arg);
int knet_random_flow(int *port, long *sequence);
#endif
