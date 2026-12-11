/* SPDX-License-Identifier: EUPL-1.2 */
#include <k3/binary.h>
int k3t_binary_decode(const unsigned char *octets, int width, int endian, int *limbs)
{
    if(!octets || !limbs || (width!=1 && width!=2 && width!=4 && width!=8) ||
       (endian!=0 && endian!=1)) return 0;
    int low=0,high=0;
    int i=width;
    while(i>0) {
        i--;
        int value=octets[endian ? width-1-i : i];
        if(value>255) return 0;
        if(i>=4) high=high*256+value;
        else low=low*256+value;
    }
    limbs[0]=low;limbs[1]=high;return 1;
}
int k3t_binary_encode(int low, int high, int width, int endian, unsigned char *octets)
{
    if(!octets || (width!=1 && width!=2 && width!=4 && width!=8) ||
       (endian!=0 && endian!=1) || low<0 || low>4294967295 || high<0 || high>4294967295)
        return 0;
    if(width<8 && high!=0) return 0;
    if((width==1 && low>255) || (width==2 && low>65535)) return 0;
    int i=0;
    while(i<width) {
        int value;
        if(i<4) { value=low%256;low/=256; }
        else { value=high%256;high/=256; }
        octets[endian ? width-1-i : i]=(unsigned char)value;i++;
    }
    return 1;
}
