/*
 * K-Three Memory-Mapped I/O (MMIO) Hardware Peripheral Architecture.
 *
 * Strict C11, balanced-ternary architecture.
 */

#ifndef K3_IO_H
#define K3_IO_H

#include <stdbool.h>
#include <stdint.h>

#include "vm.h"

/*
 * Standard K-Three MMIO Peripheral Address Map (Page 8).
 *
 * Registers are addressed as normal memory words via LOAD and STORE:
 *   6000: IO_UART_DATA   - R: read char (-1 on EOF), W: write char to console
 *   6001: IO_UART_STAT   - R: binary status flags (bit 0 = RX ready, bit 1 = TX ready)
 *   6002: IO_UART_CTRL   - R/W: serial control register
 *   6004: IO_TIMER_L     - R: monotonic ms timestamp (low 9-trit tryte)
 *   6005: IO_TIMER_H     - R: monotonic ms timestamp (high 9-trit tryte)
 *   6006: IO_TIMER_INT   - R/W: interval in fetched K3 instructions; zero disables
 *   6007: IO_TIMER_CTRL  - W bits 0 enable, 1 ack, 2 trigger; R bits 0 enable, 3 pending
 *   6008: IO_RNG_WORD    - R: hardware pseudo-random 27-trit word
 *   6009: IO_RNG_TRIT    - R: hardware random balanced trit (-1, 0, +1)
 *   6010: IO_SYS_RESET   - W: write 1 to trigger CPU reset
 *   6011: IO_SYS_HALT    - W: write 1 to halt CPU
 *   6012: IO_SYS_LEDS    - R/W: front-panel status word
 *   6013: IO_SYS_TICKS_L - R: CPU instruction count (low 9-trit tryte)
 *   6014: IO_SYS_TICKS_H - R: CPU instruction count (high 9-trit tryte)
 *   6015: IO_SYS_MEMSIZE - R: mapped words in the current address space
 */

#define K3_MMIO_BASE            6000
#define K3_MMIO_UART_DATA       6000
#define K3_MMIO_UART_STAT       6001
#define K3_MMIO_UART_CTRL       6002
#define K3_MMIO_TIMER_L         6004
#define K3_MMIO_TIMER_H         6005
#define K3_MMIO_TIMER_INT       6006
#define K3_MMIO_TIMER_CTRL      6007
#define K3_MMIO_RNG_WORD        6008
#define K3_MMIO_RNG_TRIT        6009
#define K3_MMIO_SYS_RESET       6010
#define K3_MMIO_SYS_HALT        6011
#define K3_MMIO_SYS_LEDS        6012
#define K3_MMIO_SYS_TICKS_L     6013
#define K3_MMIO_SYS_TICKS_H     6014
#define K3_MMIO_SYS_MEMSIZE     6015
#define K3_MMIO_SYS_IRQ_CTRL    6016
#define K3_MMIO_SYS_USER_BASE   6017
#define K3_MMIO_SYS_USER_LIMIT  6018

/* Hardware Storage / Block Device Controller */
#define K3_MMIO_DISK_SECTOR     6020
#define K3_MMIO_DISK_DMA_ADDR   6021
#define K3_MMIO_DISK_COUNT      6022
#define K3_MMIO_DISK_CMD        6023
#define K3_MMIO_DISK_STATUS     6024
#define K3_MMIO_DISK_CAPACITY   6025
#define K3_MMIO_DISK_PERSISTENT 6019

#define K3_DISK_SECTOR_WORDS    64
#define K3_DISK_MAX_SECTORS     6561

#define K3_DISK_CMD_NONE        0
#define K3_DISK_CMD_READ        1
#define K3_DISK_CMD_WRITE       2
#define K3_DISK_CMD_SYNC        3
#define K3_DISK_CMD_BEGIN       4
#define K3_DISK_CMD_ABORT       5

#define K3_DISK_STATUS_IDLE     0
#define K3_DISK_STATUS_BUSY     1
#define K3_DISK_STATUS_ERROR    (-1)

/* Hardware Text Video RAM & Display Controller */
#define K3_MMIO_VRAM_CTRL       6026
#define K3_MMIO_VRAM_COLS       6027
#define K3_MMIO_VRAM_ROWS       6028
#define K3_MMIO_GUI_LAUNCH      6029
#define K3_MMIO_VRAM_BASE       6030
#define K3_MMIO_VRAM_SIZE       100
#define K3_MMIO_VRAM_END        6129

/* Graphics controller. Each pixel is one native three-trit RGB index. */
#define K3_FB_WIDTH             324
#define K3_FB_HEIGHT            216
#define K3_FB_WIDE_WIDTH        486
#define K3_FB_WIDE_HEIGHT       324
#define K3_FB_COLORS            27
#define K3_FB_PIXELS            (K3_FB_WIDTH * K3_FB_HEIGHT)
#define K3_MMIO_FB_WIDTH        6130
#define K3_MMIO_FB_HEIGHT       6131
#define K3_MMIO_FB_COLORS       6132
#define K3_MMIO_FB_CURSOR       6133
#define K3_MMIO_FB_PIXEL        6134
#define K3_MMIO_FB_X            6135
#define K3_MMIO_FB_Y            6136
#define K3_MMIO_FB_W            6137
#define K3_MMIO_FB_H            6138
#define K3_MMIO_FB_FILL         6139
#define K3_MMIO_FB_PRESENT      6140
/* K3NIC Ethernet II, one wire octet per cell, no preamble or FCS. */
#define K3_MMIO_NET_LINK        6141
#define K3_MMIO_NET_TX_DATA     6142
#define K3_MMIO_NET_TX          6143
#define K3_MMIO_NET_RX          6144
#define K3_MMIO_NET_RX_DATA     6145
#define K3_MMIO_CRYPTO_CAP      6146
#define K3_MMIO_CRYPTO_DATA     6147
#define K3_MMIO_CRYPTO_CMD      6148
#define K3_MMIO_WORDS           (K3_MMIO_CRYPTO_CMD + 1 - K3_MMIO_BASE)
#define K3_CRYPTO_MAX           24576
/* In-place synchronous request. First octet is the command on input,
 * then the success flag on output. Return the total response size. */
typedef int (*k3_crypto_fn)(void *user, uint8_t *data, size_t count, size_t capacity);
void k3_io_set_crypto(k3_crypto_fn execute, void *user);
#define K3_NET_FRAME_MAX        1514
/* Nonblocking packet callbacks. Receive returns zero for no packet,
 * a negative value on transport failure, or the full datagram length. */
typedef bool (*k3_net_send_fn)(void *user, const uint8_t *data, size_t count);
typedef int (*k3_net_recv_fn)(void *user, uint8_t *data, size_t capacity);
void k3_io_set_network(k3_net_send_fn send, k3_net_recv_fn receive, void *user);

/* Host display transport only. The frame is borrowed during this call. */
typedef bool (*k3_frame_sink)(void *user, const uint8_t *pixels, size_t count);
/* Select scanout geometry before boot. Also clears the controller. */
void k3_io_set_wide_frame(bool wide);
void k3_io_set_frame_sink(k3_frame_sink sink, void *user);

#define K3_MMIO_MAX_DEVICES     16

typedef bool (*k3_mmio_read_fn)(void *user, k3_vm *vm, k3_addr address, bt_word *out);
typedef bool (*k3_mmio_write_fn)(void *user, k3_vm *vm, k3_addr address, const bt_word *value);

/* Initialize or reset the I/O subsystem state */
void k3_io_init(void);
void k3_io_reset(void);

/* Default VM MMIO callbacks to install in k3_vm_callbacks */
bool k3_io_mmio_read(void *user, k3_vm *vm, k3_addr address, bt_word *out);
bool k3_io_mmio_write(void *user, k3_vm *vm, k3_addr address, const bt_word *value);

/* Attach standard MMIO handlers to a VM callback structure */
void k3_io_attach(k3_vm *vm);

/* Attach a locked packed T27 image, or detach with NULL. Reset aborts pending writes. */
bool k3_io_disk_attach(const char *image_path);

/* Register custom MMIO peripheral device */
bool k3_io_register_device(k3_addr base, k3_addr size,
                           k3_mmio_read_fn read_fn,
                           k3_mmio_write_fn write_fn,
                           void *user);

/* Access front-panel LED state (for diagnostics/GUI/TUI) */
int64_t k3_io_get_leds(void);
void k3_io_set_leds(int64_t val);

#endif /* K3_IO_H */
