/* SPDX-License-Identifier: EUPL-1.2 */
/* Compile the real parser into this test unit so its private helpers can
 * be exercised with hostile and truncated replies without any network. */
#include "dns.c"

int check_dns(void)
{
    int query[KNET_MTU], name[DNS_NAME], i;
    const int *q = query + KNET_HEADERS;
    struct knet_flow flow;
    int reply[61] = {
        0, 17, 129, 128, 0, 1, 0, 2, 0, 0, 0, 0,
        7, 101, 120, 97, 109, 112, 108, 101, 3, 99, 111, 109, 0, 0, 1, 0, 1,
        192, 12, 0, 5, 0, 1, 0, 0, 0, 1, 0, 4, 1, 120, 192, 12,
        192, 41, 0, 1, 0, 1, 0, 0, 0, 1, 0, 4, 192, 0, 2, 33
    };
    flow.id = 17;
    flow.port = 50432;
    if (dns_query(query, "ExAmple.com.", 16843009, &flow) != 57 ||
        knet_checksum(query, 20) || knet_udp_checksum(query, 37))
        return 1;
    if (dns_answer(reply, 61, q, 29) != 57)
        return 2;
    for (i = 0; i < 61; i++)
        if (dns_answer(reply, i, q, 29) >= 0)
            return 3;
    reply[1]++;
    if (dns_answer(reply, 61, q, 29) >= 0)
        return 4;
    reply[1]--;
    reply[2] = 131;
    if (dns_answer(reply, 61, q, 29) >= 0)
        return 5;
    reply[2] = 129;
    reply[13]++;
    if (dns_answer(reply, 61, q, 29) >= 0)
        return 6;
    reply[13]--;
    reply[46] = 12;
    if (dns_answer(reply, 61, q, 29) >= 0)
        return 7;
    reply[46] = 45;
    if (dns_name(reply, 61, 45, name) >= 0)
        return 8;
    reply[44] = 41;
    if (dns_name(reply, 61, 41, name) >= 0)
        return 9;
    if (dns_query(query, "a..com", 16843009, &flow) ||
        dns_query(query, "-leading.example", 16843009, &flow) ||
        dns_query(query, "trailing-.example", 16843009, &flow))
        return 10;
    return 0;
}
