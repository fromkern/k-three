/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef K3_UAPI_IOCTL_H
#define K3_UAPI_IOCTL_H
/* Linux ioctl command numbers have a published 2/14/8/8 encoding.
 * Size is measured in native sizeof units. Native shifts scale by 3. */
#define _IOC_NRBITS 8
#define _IOC_TYPEBITS 8
#define _IOC_SIZEBITS 14
#define _IOC_DIRBITS 2
#define _IOC_NRMASK 255U
#define _IOC_TYPEMASK 255U
#define _IOC_SIZEMASK 16383U
#define _IOC_DIRMASK 3U
#define _IOC_NRSHIFT 0
#define _IOC_TYPESHIFT 8
#define _IOC_SIZESHIFT 16
#define _IOC_DIRSHIFT 30
#define _IOC_NONE 0U
#define _IOC_WRITE 1U
#define _IOC_READ 2U
#define _IOC(d,t,n,s) ((d)*1073741824U + (s)*65536U + (t)*256U + (n))
#define _IOC_TYPECHECK(t) (sizeof(t) + 0 * sizeof(char[sizeof(t) <= _IOC_SIZEMASK ? 1 : -1]))
#define _IO(t,n) _IOC(_IOC_NONE,t,n,0)
#define _IOR(t,n,a) _IOC(_IOC_READ,t,n,_IOC_TYPECHECK(a))
#define _IOW(t,n,a) _IOC(_IOC_WRITE,t,n,_IOC_TYPECHECK(a))
#define _IOWR(t,n,a) _IOC(3U,t,n,_IOC_TYPECHECK(a))
#define _IOR_BAD(t,n,a) _IOC(_IOC_READ,t,n,sizeof(a))
#define _IOW_BAD(t,n,a) _IOC(_IOC_WRITE,t,n,sizeof(a))
#define _IOWR_BAD(t,n,a) _IOC(3U,t,n,sizeof(a))
#define _IOC_DIR(x) (((x) / 1073741824U) % 4U)
#define _IOC_SIZE(x) (((x) / 65536U) % 16384U)
#define _IOC_TYPE(x) (((x) / 256U) % 256U)
#define _IOC_NR(x) ((x) % 256U)
#define IOC_IN _IOC(_IOC_WRITE,0,0,0)
#define IOC_OUT _IOC(_IOC_READ,0,0,0)
#define IOC_INOUT _IOC(3U,0,0,0)
#define IOCSIZE_MASK _IOC(0,0,0,_IOC_SIZEMASK)
#define IOCSIZE_SHIFT _IOC_SIZESHIFT
#endif
