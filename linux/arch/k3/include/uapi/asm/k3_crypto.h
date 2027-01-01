/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_UAPI_CRYPTO_H
#define K3_UAPI_CRYPTO_H
/* Optional primitive accelerator. Native word counts and pointers,
 * one canonical wire octet in each addressed T27 cell. */
#define KNET_CRYPTO 0x4b44
#define K3C_MAX 24576
#define K3C_RANDOM 1
#define K3C_PUBLIC 2
#define K3C_EXCHANGE 3
#define K3C_HASH 4
#define K3C_HMAC 5
#define K3C_SEAL 6
#define K3C_OPEN 7
#define K3C_CERT 8
#define K3C_SIGNATURE 9

struct knet_crypto {
    int op, count, capacity;
    char *input, *output;
};
#endif
