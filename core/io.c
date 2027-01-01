#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/select.h>

#include "io.h"
#include "disk.h"
#include "ternary.h"
#include "vm.h"

typedef struct {
    k3_addr base;
    k3_addr size;
    k3_mmio_read_fn read_fn;
    k3_mmio_write_fn write_fn;
    void *user;
} mmio_device_entry;

static mmio_device_entry s_devices[K3_MMIO_MAX_DEVICES];
static size_t s_device_count = 0;

static int64_t s_leds = 0;
static int64_t s_uart_ctrl = 0;
static struct timespec s_boot_time;
static bool s_time_initialized = false;
static uint64_t s_rng_state = 0x123456789ABCDEFULL;

/* Block Storage Device State */
static int64_t s_disk_sector = 0;
static k3_addr s_disk_dma_addr = 0;
static int64_t s_disk_count = K3_DISK_SECTOR_WORDS;
static int64_t s_disk_status = K3_DISK_STATUS_IDLE;

/* Video RAM & Display Controller State */
static bt_word s_vram[K3_MMIO_VRAM_SIZE];

static uint64_t xorshift64(void)
{
    uint64_t x = s_rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    s_rng_state = x;
    return x;
}

static void init_time_base(void)
{
    if (!s_time_initialized) {
        if (clock_gettime(CLOCK_MONOTONIC, &s_boot_time) != 0) {
            s_boot_time.tv_sec = 0;
            s_boot_time.tv_nsec = 0;
        }
        s_rng_state ^= (uint64_t)s_boot_time.tv_nsec;
        s_time_initialized = true;
    }
}

static int64_t get_monotonic_ms(void)
{
    init_time_base();
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    int64_t sec = (int64_t)(now.tv_sec - s_boot_time.tv_sec);
    int64_t nsec = (int64_t)(now.tv_nsec - s_boot_time.tv_nsec);
    return sec * 1000 + nsec / 1000000;
}

static bool stdin_has_data(void)
{
    fd_set fds;
    struct timeval tv = { 0, 0 };
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    return select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv) > 0;
}

/* Built-in standard peripheral handler */
static bool standard_peripheral_read(k3_vm *vm, k3_addr address, bt_word *out)
{
    int64_t val = 0;

    switch (address) {
    case K3_MMIO_UART_DATA: {
        int ch = EOF;
        if (stdin_has_data()) {
            unsigned char c = 0;
            if (read(STDIN_FILENO, &c, 1) == 1) {
                ch = (int)c;
            }
        }
        val = (ch == EOF) ? -1 : (int64_t)ch;
        break;
    }

    case K3_MMIO_UART_STAT: {
        int64_t rx_ready = stdin_has_data() ? 1 : 0;
        int64_t tx_ready = 1;
        val = rx_ready | (tx_ready << 1);
        break;
    }

    case K3_MMIO_UART_CTRL:
        val = s_uart_ctrl;
        break;

    case K3_MMIO_TIMER_L: {
        int64_t ms = get_monotonic_ms();
        int64_t modulus = 2 * K3_TRYTE_MAX + 1;
        int64_t high = ms / modulus;
        int64_t low = ms - high * modulus;
        if (low > K3_TRYTE_MAX) {
            low -= modulus;
        } else if (low < -K3_TRYTE_MAX) {
            low += modulus;
        }
        val = low;
        break;
    }

    case K3_MMIO_TIMER_H: {
        int64_t ms = get_monotonic_ms();
        int64_t high = ms / (2 * K3_TRYTE_MAX + 1);
        if (high > K3_TRYTE_MAX) high = K3_TRYTE_MAX;
        if (high < -K3_TRYTE_MAX) high = -K3_TRYTE_MAX;
        val = high;
        break;
    }

    case K3_MMIO_TIMER_INT:
        val = (int64_t)vm->timer.interval;
        break;

    case K3_MMIO_TIMER_CTRL:
        val = (vm->timer.enabled ? 1 : 0) | ((vm->irq_pending & 1) ? 8 : 0);
        break;

    case K3_MMIO_SYS_IRQ_CTRL: {
        int64_t enabled = vm ? vm->irq_enabled : 0;
        int64_t pending = vm ? vm->irq_pending : 0;
        int64_t active = vm ? (int64_t)(vm->active_irq + 1) : 0;
        val = enabled | (pending << 1) | (active << 9);
        break;
    }

    case K3_MMIO_RNG_WORD: {
        uint64_t r = xorshift64();
        val = (int64_t)(r % (uint64_t)(2 * K3_WORD_MAX + 1)) - K3_WORD_MAX;
        break;
    }

    case K3_MMIO_RNG_TRIT: {
        uint64_t r = xorshift64();
        val = (int64_t)(r % 3) - 1;
        break;
    }

    case K3_MMIO_SYS_RESET:
    case K3_MMIO_SYS_HALT:
        val = 0;
        break;

    case K3_MMIO_SYS_LEDS:
        val = s_leds;
        break;

    case K3_MMIO_SYS_TICKS_L: {
        uint64_t count = vm ? vm->instruction_count : 0;
        int64_t modulus = 2 * K3_TRYTE_MAX + 1;
        int64_t high = (int64_t)(count / (uint64_t)modulus);
        int64_t low = (int64_t)(count - (uint64_t)high * (uint64_t)modulus);
        if (low > K3_TRYTE_MAX) low -= modulus;
        val = low;
        break;
    }

    case K3_MMIO_SYS_TICKS_H: {
        uint64_t count = vm ? vm->instruction_count : 0;
        int64_t high = (int64_t)(count / (uint64_t)(2 * K3_TRYTE_MAX + 1));
        if (high > K3_TRYTE_MAX) high = K3_TRYTE_MAX;
        val = high;
        break;
    }

    case K3_MMIO_SYS_MEMSIZE:
        val = (int64_t)k3_vm_memory_words(vm);
        break;

    case K3_MMIO_SYS_USER_BASE:
        if (vm) (void)k3_address_to_value(vm->user_base, &val);
        break;

    case K3_MMIO_SYS_USER_LIMIT:
        if (vm) (void)k3_address_to_value(vm->user_limit, &val);
        break;

    /* Block Device / Disk Registers */
    case K3_MMIO_DISK_SECTOR:
        val = s_disk_sector;
        break;

    case K3_MMIO_DISK_DMA_ADDR:
        (void)k3_address_to_value(s_disk_dma_addr, &val);
        break;

    case K3_MMIO_DISK_COUNT:
        val = s_disk_count;
        break;

    case K3_MMIO_DISK_CMD:
        val = 0;
        break;

    case K3_MMIO_DISK_STATUS:
        val = s_disk_status;
        break;

    case K3_MMIO_DISK_PERSISTENT:
        val = k3_disk_persistent();
        break;

    case K3_MMIO_DISK_CAPACITY:
        val = K3_DISK_MAX_SECTORS;
        break;

    case K3_MMIO_VRAM_CTRL:
        val = 0;
        break;

    case K3_MMIO_VRAM_COLS:
        val = 20;
        break;

    case K3_MMIO_VRAM_ROWS:
        val = 5;
        break;

    default:
        return false;
    }

    return bt_word_from_i64(val, out);
}

static bool standard_peripheral_write(k3_vm *vm, k3_addr address, const bt_word *value)
{
    int64_t val = 0;
    if (!bt_word_to_i64(value, &val)) {
        return false;
    }

    switch (address) {
    case K3_MMIO_UART_DATA: {
        int ch = (int)(val & 0xFF);
        /* A guest might wait for input immediately after a prompt or an
         * echoed key. Complete the UART transmission before returning. */
        return putchar(ch) != EOF && fflush(stdout) == 0;
    }

    case K3_MMIO_UART_CTRL:
        s_uart_ctrl = val;
        return true;

    case K3_MMIO_TIMER_INT:
        if (!vm || val < 0) return false;
        vm->timer.interval = vm->timer.remaining = (uint64_t)val;
        if (!val) vm->timer.enabled = false;
        return true;

    case K3_MMIO_TIMER_CTRL:
        if (!vm || val < 0 || (val & ~INT64_C(7)) ||
            ((val & 1) && !vm->timer.interval)) return false;
        if ((val & 1) && !vm->timer.enabled) vm->timer.remaining = vm->timer.interval;
        vm->timer.enabled = (val & 1) != 0;
        if (val & 2) k3_vm_clear_irq(vm, 0);
        if (val & 4) k3_vm_raise_irq(vm, 0);
        return true;

    case K3_MMIO_SYS_IRQ_CTRL:
        if (vm != NULL) {
            if (val & 1) {
                vm->irq_enabled = 1;
            } else if (val & (1 << 8)) {
                vm->irq_enabled = 0;
            }
            uint8_t to_clear = (uint8_t)((val >> 1) & 0x7F);
            vm->irq_pending &= ~to_clear;
            uint8_t to_raise = (uint8_t)((val >> 9) & 0xFF);
            vm->irq_pending |= to_raise;
        }
        return true;

    case K3_MMIO_SYS_RESET:
        if (val != 0 && vm != NULL) {
            k3_vm_reset(vm);
        }
        return true;

    case K3_MMIO_SYS_HALT:
        if (val != 0 && vm != NULL) {
            vm->status = K3_VM_HALTED;
        }
        return true;

    case K3_MMIO_SYS_LEDS:
        s_leds = val;
        return true;

    case K3_MMIO_SYS_USER_BASE:
        if (vm != NULL && vm->mode == K3_MODE_KERNEL) {
            (void)k3_address_from_value(val, &vm->user_base);
        }
        return true;

    case K3_MMIO_SYS_USER_LIMIT:
        if (vm != NULL && vm->mode == K3_MODE_KERNEL) {
            (void)k3_address_from_value(val, &vm->user_limit);
        }
        return true;

    /* Block Device / Disk Registers */
    case K3_MMIO_DISK_SECTOR:
        s_disk_sector = val;
        return true;

    case K3_MMIO_DISK_DMA_ADDR:
        (void)k3_address_from_value(val, &s_disk_dma_addr);
        return true;

    case K3_MMIO_DISK_COUNT:
        s_disk_count = val;
        return true;

    case K3_MMIO_DISK_CMD:
        s_disk_status = k3_disk_command(vm, val, s_disk_sector, s_disk_dma_addr, s_disk_count)
            ? K3_DISK_STATUS_IDLE : K3_DISK_STATUS_ERROR;
        return true;

    case K3_MMIO_VRAM_CTRL:
        if (val == 1) {
            printf("+--------------------+\n");
            for (int r = 0; r < 5; ++r) {
                putchar('|');
                for (int c = 0; c < 20; ++c) {
                    int64_t ch_val = 0;
                    bt_word_to_i64(&s_vram[r * 20 + c], &ch_val);
                    int ch = (int)(ch_val & 0xFF);
                    if (ch < 32 || ch > 126) ch = ' ';
                    putchar(ch);
                }
                printf("|\n");
            }
            printf("+--------------------+\n");
            fflush(stdout);
        }
        return true;

    case K3_MMIO_GUI_LAUNCH:
        /* Native Wayland GUI request acknowledged */
        return true;

    default:
        return false;
    }
}

/* Indexed device RAM is separate from CPU memory and the text console.
 * A completed transfer leaves the cursor one past the last pixel. */
static struct {
    uint8_t pixels[K3_FB_WIDE_WIDTH * K3_FB_WIDE_HEIGHT];
    size_t stride, rows;
    size_t cursor, x, y, width, height;
    int status;
    k3_frame_sink sink;
    void *user;
} fb;

void k3_io_set_wide_frame(bool wide)
{
    memset(&fb, 0, sizeof(fb));
    fb.stride = wide ? K3_FB_WIDE_WIDTH : K3_FB_WIDTH;
    fb.rows = wide ? K3_FB_WIDE_HEIGHT : K3_FB_HEIGHT;
}

void k3_io_set_frame_sink(k3_frame_sink sink, void *user)
{
    fb.sink = sink;
    fb.user = user;
    fb.status = sink ? 1 : 0;
}

static bool fb_read(k3_addr reg, bt_word *out)
{
    int64_t value;
    switch (reg) {
    case K3_MMIO_FB_WIDTH: value = (int64_t)fb.stride; break;
    case K3_MMIO_FB_HEIGHT: value = (int64_t)fb.rows; break;
    case K3_MMIO_FB_COLORS: value = K3_FB_COLORS; break;
    case K3_MMIO_FB_CURSOR: value = (int64_t)fb.cursor; break;
    case K3_MMIO_FB_PIXEL:
        if (fb.cursor >= (fb.stride * fb.rows)) return false;
        value = fb.pixels[fb.cursor++];
        break;
    case K3_MMIO_FB_PRESENT: value = fb.status; break;
    default: return false;
    }
    return bt_word_from_i64(value, out);
}

static bool fb_write(k3_addr reg, const bt_word *word)
{
    int64_t value;
    if (!bt_word_to_i64(word, &value) || value < 0 || value > (int64_t)(fb.stride * fb.rows))
        return false;
    size_t n = (size_t)value;
    switch (reg) {
    case K3_MMIO_FB_CURSOR: fb.cursor = n; break;
    case K3_MMIO_FB_PIXEL:
        if (n >= K3_FB_COLORS || fb.cursor >= (fb.stride * fb.rows)) return false;
        fb.pixels[fb.cursor++] = (uint8_t)n;
        break;
    case K3_MMIO_FB_X:
        if (n >= fb.stride) return false;
        fb.x = n;
        break;
    case K3_MMIO_FB_Y:
        if (n >= fb.rows) return false;
        fb.y = n;
        break;
    case K3_MMIO_FB_W:
        if (!n || n > fb.stride) return false;
        fb.width = n;
        break;
    case K3_MMIO_FB_H:
        if (!n || n > fb.rows) return false;
        fb.height = n;
        break;
    case K3_MMIO_FB_FILL:
        if (n >= K3_FB_COLORS || !fb.width || !fb.height ||
            fb.width > fb.stride - fb.x || fb.height > fb.rows - fb.y)
            return false;
        for (size_t row = fb.y; row < fb.y + fb.height; ++row)
            memset(fb.pixels + row * fb.stride + fb.x, (int)n, fb.width);
        break;
    case K3_MMIO_FB_PRESENT:
        if (n != 1) return false;
        if (fb.sink)
            fb.status = fb.sink(fb.user, fb.pixels, fb.stride * fb.rows) ? 1 : -1;
        break;
    default: return false;
    }
    return true;
}

static struct {
    uint8_t tx[K3_NET_FRAME_MAX], rx[K3_NET_FRAME_MAX];
    size_t used, cursor, available;
    int status;
    k3_net_send_fn send;
    k3_net_recv_fn receive;
    void *user;
} nic;

void k3_io_set_network(k3_net_send_fn send, k3_net_recv_fn receive, void *user)
{
    memset(&nic, 0, sizeof(nic));
    if (send && receive) {
        nic.send = send;
        nic.receive = receive;
        nic.user = user;
    }
}

static bool nic_read(k3_addr reg, bt_word *out)
{
    int value;
    switch (reg) {
    case K3_MMIO_NET_LINK: value = nic.send != NULL; break;
    case K3_MMIO_NET_TX: value = nic.status; break;
    case K3_MMIO_NET_RX:
        if (!nic.available && nic.receive) {
            int n = nic.receive(nic.user, nic.rx, sizeof(nic.rx));
            if (n && (n < 14 || n > K3_NET_FRAME_MAX))
                return bt_word_from_i64(-1, out);
            nic.available = (size_t)n;
            nic.cursor = 0;
        }
        value = (int)nic.available;
        break;
    case K3_MMIO_NET_RX_DATA:
        if (!nic.available) return false;
        value = nic.rx[nic.cursor++];
        nic.available--;
        break;
    default: return false;
    }
    return bt_word_from_i64(value, out);
}

static bool nic_write(k3_addr reg, const bt_word *word)
{
    int64_t value;
    if (!bt_word_to_i64(word, &value) || value < 0) return false;
    switch (reg) {
    case K3_MMIO_NET_TX_DATA:
        if (!nic.send || value > 255 || nic.used >= sizeof(nic.tx)) return false;
        nic.tx[nic.used++] = (uint8_t)value;
        return true;
    case K3_MMIO_NET_TX:
        if (!value) {
            nic.status = 0;
        } else {
            if (!nic.send || value < 14 || value != (int64_t)nic.used) return false;
            nic.status = nic.send(nic.user, nic.tx, nic.used) ? 1 : -1;
        }
        nic.used = 0;
        return true;
    case K3_MMIO_NET_RX:
        if (value) return false;
        nic.available = 0;
        return true;
    default: return false;
    }
}

static struct {
    uint8_t buffer[K3_CRYPTO_MAX + 1];
    size_t used, pos;
    int remaining;
    k3_crypto_fn execute;
    void *user;
} accelerator;

void k3_io_set_crypto(k3_crypto_fn execute, void *user)
{
    memset(&accelerator, 0, sizeof(accelerator));
    accelerator.execute = execute;
    accelerator.user = user;
}

static bool crypto_read(k3_addr reg, bt_word *out)
{
    if (reg == K3_MMIO_CRYPTO_CAP)
        return bt_word_from_i64(accelerator.execute != NULL, out);
    if (reg == K3_MMIO_CRYPTO_CMD)
        return bt_word_from_i64(accelerator.remaining, out);
    if (accelerator.remaining <= 0) return false;
    accelerator.remaining--;
    return bt_word_from_i64(accelerator.buffer[++accelerator.pos], out);
}

static bool crypto_write(k3_addr reg, const bt_word *word)
{
    int64_t value;
    if (!accelerator.execute || !bt_word_to_i64(word, &value) || value < 0) return false;
    if (reg == K3_MMIO_CRYPTO_DATA) {
        if (accelerator.remaining || accelerator.used == K3_CRYPTO_MAX || value > 255)
            return false;
        accelerator.buffer[++accelerator.used] = (uint8_t)value;
        return true;
    }
    if (reg != K3_MMIO_CRYPTO_CMD || value > 9) return false;
    if (!value) {
        k3_io_set_crypto(accelerator.execute, accelerator.user);
        return true;
    }
    if (accelerator.remaining) return false;
    accelerator.buffer[0] = (uint8_t)value;
    int n = accelerator.execute(accelerator.user, accelerator.buffer, accelerator.used + 1,
                                sizeof(accelerator.buffer));
    accelerator.used = accelerator.pos = 0;
    accelerator.remaining = n > 0 && n <= K3_CRYPTO_MAX + 1 && accelerator.buffer[0] == 1
                          ? n - 1 : -1;
    return true;
}

void k3_io_init(void)
{
    k3_io_set_network(NULL, NULL, NULL);
    k3_io_set_crypto(NULL, NULL);
    k3_io_set_wide_frame(false);
    s_device_count = 0;
    s_leds = 0;
    s_uart_ctrl = 0;
    s_disk_sector = 0;
    s_disk_dma_addr = 0;
    s_disk_count = K3_DISK_SECTOR_WORDS;
    s_disk_status = K3_DISK_STATUS_IDLE;
    k3_disk_reset();
    for (size_t i = 0; i < K3_MMIO_VRAM_SIZE; ++i) {
        bt_word_zero(&s_vram[i]);
    }
    init_time_base();
}

void k3_io_reset(void)
{
    k3_io_init();
}

bool k3_io_register_device(k3_addr base, k3_addr size,
                           k3_mmio_read_fn read_fn,
                           k3_mmio_write_fn write_fn,
                           void *user)
{
    if (s_device_count >= K3_MMIO_MAX_DEVICES || size == 0 || !k3_address_range(base, size) ||
        (base < K3_MMIO_BASE + K3_MMIO_WORDS && K3_MMIO_BASE < base + size)) {
        return false;
    }
    for (size_t i = 0; i < s_device_count; ++i)
        if (base < s_devices[i].base + s_devices[i].size && s_devices[i].base < base + size) return false;
    s_devices[s_device_count].base = base;
    s_devices[s_device_count].size = size;
    s_devices[s_device_count].read_fn = read_fn;
    s_devices[s_device_count].write_fn = write_fn;
    s_devices[s_device_count].user = user;
    s_device_count++;
    return true;
}

bool k3_io_mmio_read(void *user, k3_vm *vm, k3_addr address, bt_word *out)
{
    (void)user;
    if (!vm || vm->mode != K3_MODE_KERNEL) return false;

    if (address >= K3_MMIO_FB_WIDTH && address <= K3_MMIO_FB_PRESENT)
        return fb_read(address, out);
    if (address >= K3_MMIO_NET_LINK && address <= K3_MMIO_NET_RX_DATA)
        return nic_read(address, out);
    if (address >= K3_MMIO_CRYPTO_CAP && address <= K3_MMIO_CRYPTO_CMD)
        return crypto_read(address, out);

    /* Check standard peripheral range */
    if (address >= K3_MMIO_BASE && address <= (K3_MMIO_BASE + 31)) {
        if (standard_peripheral_read(vm, address, out)) {
            return true;
        }
    }

    /* Check Video RAM range 5030..5129 */
    if (address >= K3_MMIO_VRAM_BASE && address <= K3_MMIO_VRAM_END) {
        *out = s_vram[address - K3_MMIO_VRAM_BASE];
        return true;
    }

    /* Check registered custom devices */
    for (size_t i = 0; i < s_device_count; ++i) {
        if (address >= s_devices[i].base &&
            address < s_devices[i].base + s_devices[i].size) {
            if (s_devices[i].read_fn != NULL) {
                return s_devices[i].read_fn(s_devices[i].user, vm, address, out);
            }
        }
    }

    return false;
}

bool k3_io_mmio_write(void *user, k3_vm *vm, k3_addr address, const bt_word *value)
{
    (void)user;
    if (!vm || vm->mode != K3_MODE_KERNEL) return false;

    if (address >= K3_MMIO_FB_WIDTH && address <= K3_MMIO_FB_PRESENT)
        return fb_write(address, value);
    if (address >= K3_MMIO_NET_LINK && address <= K3_MMIO_NET_RX_DATA)
        return nic_write(address, value);
    if (address >= K3_MMIO_CRYPTO_CAP && address <= K3_MMIO_CRYPTO_CMD)
        return crypto_write(address, value);

    /* Check standard peripheral range */
    if (address >= K3_MMIO_BASE && address <= (K3_MMIO_BASE + 31)) {
        if (standard_peripheral_write(vm, address, value)) {
            return true;
        }
    }

    /* Check Video RAM range 5030..5129 */
    if (address >= K3_MMIO_VRAM_BASE && address <= K3_MMIO_VRAM_END) {
        s_vram[address - K3_MMIO_VRAM_BASE] = *value;
        return true;
    }

    /* Check registered custom devices */
    for (size_t i = 0; i < s_device_count; ++i) {
        if (address >= s_devices[i].base &&
            address < s_devices[i].base + s_devices[i].size) {
            if (s_devices[i].write_fn != NULL) {
                return s_devices[i].write_fn(s_devices[i].user, vm, address, value);
            }
        }
    }

    return false;
}

void k3_io_attach(k3_vm *vm)
{
    if (vm == NULL) return;
    (void)k3_vm_add_device(vm, K3_MMIO_BASE, K3_MMIO_WORDS, K3_MEM_R | K3_MEM_W);
    for (size_t i = 0; i < s_device_count; ++i)
        (void)k3_vm_add_device(vm, s_devices[i].base, s_devices[i].size, K3_MEM_R | K3_MEM_W);
    vm->callbacks.on_mmio_read = k3_io_mmio_read;
    vm->callbacks.on_mmio_write = k3_io_mmio_write;
}

int64_t k3_io_get_leds(void)
{
    return s_leds;
}

void k3_io_set_leds(int64_t val)
{
    s_leds = val;
}
