/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_wire.h>
#include <asm/k3_perf.h>
static int copy_field(const unsigned char *source,int cells,int first,int width,unsigned char *copy)
{
    if((cells!=2 && cells!=4 && cells!=8) || first<0 || width<=0 || width>cells*8 || first>cells*8-width) return 0;
    int i=0;while(i<cells) { unsigned char byte=source[i];if(byte>255)return 0;copy[i]=byte;i++; }return 1;
}
static int place(int bit)
{
    int value=1;while(bit){value*=2;bit--;}return value;
}
int k3_wire_get(const unsigned char *octets,int cells,int first,int width,unsigned long *out)
{
    unsigned char copy[8];
    if(width>32 || !copy_field(octets,cells,first,width,copy))return 0;
    int i=0,result=0,weight=1;
    while(i<width) { int bit=first+i;if((copy[bit/8]/place(bit%8))%2)result+=weight;weight*=2;i++; }
    *out=(unsigned long)result;return 1;
}
int k3_wire_put(unsigned char *octets,int cells,int first,int width,unsigned long value)
{
    unsigned char copy[8];
    if(width>32 || !copy_field(octets,cells,first,width,copy))return 0;
    int i=0,limit=1;while(i<width){limit*=2;i++;}
    if(value>=(unsigned long)limit)return 0;
    int remaining=(int)value;i=0;
    while(i<width) {
        int bit=first+i,weight=place(bit%8),byte=bit/8;
        int old=(copy[byte]/weight)%2;copy[byte]=copy[byte]+(remaining%2-old)*weight;
        remaining/=2;i++;
    }
    i=0;while(i<cells){octets[i]=copy[i];i++;}return 1;
}
int k3_wire_any(const unsigned char *octets,int cells,int first,int width,int *out)
{
    unsigned char copy[8];
    if(!copy_field(octets,cells,first,width,copy))return 0;
    int i=0,result=0;
    while(i<width){int bit=first+i;if((copy[bit/8]/place(bit%8))%2){result=1;break;}i++;}
    *out=result;return 1;
}
static int context_valid(unsigned int identifier)
{
    return identifier==32 || identifier==128 || identifier==512 || identifier==2048 || identifier==2176 || identifier==2560 || identifier==4095;
}
int k3_perf_context_encode(unsigned char *octets,unsigned int identifier)
{
    if(!context_valid(identifier))return 0;
    int low=65536-(int)identifier;
    octets[0]=low%256;octets[1]=low/256;
    int i=2;while(i<8){octets[i]=255;i++;}return 1;
}
int k3_perf_context_decode(const unsigned char *octets,unsigned int *identifier)
{
    unsigned char copy[8];if(!copy_field(octets,8,0,64,copy))return 0;
    int i=2;while(i<8){if(copy[i]!=255)return 0;i++;}
    unsigned int value=65536-(copy[0]+copy[1]*256);
    if(!context_valid(value))return 0;
    *identifier=value;return 1;
}
