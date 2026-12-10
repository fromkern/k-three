/* SPDX-License-Identifier: EUPL-1.2 */
#include <k3/utf16.h>
int k3t_utf16_decode(const unsigned *units, size_t count, wchar_t *out)
{
    if(!units || !out || !count) return 0;
    unsigned first=units[0];
    if(first>65535U) return 0;
    if(first<55296U || first>57343U) { *out=(wchar_t)first;return 1; }
    if(first>56319U || count<2U) return 0;
    unsigned second=units[1];
    if(second<56320U || second>57343U) return 0;
    *out=(wchar_t)(65536U+(first-55296U)*1024U+second-56320U);
    return 2;
}
int k3t_utf16_encode(wchar_t scalar, unsigned *units, size_t capacity)
{
    if(!units || !capacity || scalar<0 || scalar>1114111) return 0;
    if(scalar>=55296 && scalar<=57343) return 0;
    if(scalar<65536) { units[0]=(unsigned)scalar;return 1; }
    if(capacity<2U) return 0;
    unsigned value=(unsigned)(scalar-65536);
    unsigned first=55296U+value/1024U;
    unsigned second=56320U+value%1024U;
    units[0]=first;units[1]=second;return 2;
}
int k3t_utf16_load(const unsigned *octets, int big_endian, unsigned *unit)
{
    if(!octets || !unit || big_endian<0 || big_endian>1) return 0;
    unsigned first=octets[0],second=octets[1];
    if(first>255U || second>255U) return 0;
    *unit=big_endian ? first*256U+second : first+second*256U;return 1;
}
int k3t_utf16_store(unsigned unit, int big_endian, unsigned *octets)
{
    if(!octets || unit>65535U || big_endian<0 || big_endian>1) return 0;
    unsigned low=unit%256U,high=unit/256U;
    octets[0]=big_endian ? high : low;
    octets[1]=big_endian ? low : high;return 1;
}
