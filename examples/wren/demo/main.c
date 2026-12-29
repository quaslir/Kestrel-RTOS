#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "wren.h"

#include "kestrel/mutex.h"
#include "kestrel/task.h"
#include "kestrel/time.h"

#define MS(x) ((uint32_t)(x) * PORT_TICK_HZ / 1000u)

#define LED_FAST   (1u << 0)
#define LED_SLOW   (1u << 1)
#define LED_MIRROR (3u << 2)
#define LED_RUNNER (0xFu << 4)
#define DEMO_LEDS  0xFFu

static kestrel_mutex_t uart_lock;

static volatile uint32_t fast_ms = 250u;
static volatile uint32_t runner_ms = 0u;
static volatile bool runner_paused = false;
static volatile bool status_on = true;
static volatile uint32_t runner_pos = 0u;
static char shell_line[64];
static uint32_t shell_len = 0u;
static volatile bool hex_text_mode = false;
static char hex_text[7];

static uint8_t seg_char(char c)
{
    static const uint8_t digits[16] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07,
                                        0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71 };
    if (c >= '0' && c <= '9') {
        return digits[c - '0'];
    }
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    switch (c) {
    case 'A':
        return 0x77;
    case 'B':
        return 0x7C;
    case 'C':
        return 0x39;
    case 'D':
        return 0x5E;
    case 'E':
        return 0x79;
    case 'F':
        return 0x71;
    case 'G':
        return 0x3D;
    case 'H':
        return 0x76;
    case 'I':
        return 0x30;
    case 'J':
        return 0x1E;
    case 'L':
        return 0x38;
    case 'N':
        return 0x54;
    case 'O':
        return 0x5C;
    case 'P':
        return 0x73;
    case 'Q':
        return 0x67;
    case 'R':
        return 0x50;
    case 'S':
        return 0x6D;
    case 'T':
        return 0x78;
    case 'U':
        return 0x3E;
    case 'Y':
        return 0x6E;
    case '-':
        return 0x40;
    case '_':
        return 0x08;
    case '=':
        return 0x48;
    default:
        return 0x00;
    }
}

static uint8_t seg_digit(uint32_t d)
{
    return seg_char((char)('0' + d % 10u));
}

static void hex_write(const uint8_t s[6])
{
    HEX_LO =
        (uint32_t)s[0] | ((uint32_t)s[1] << 8) | ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 24);
    HEX_HI = (uint32_t)s[4] | ((uint32_t)s[5] << 8);
}

static void lock(void)
{
    kestrel_mutex_lock(&uart_lock, KESTREL_WAIT_FOREVER);
}

static void unlock(void)
{
    kestrel_mutex_unlock(&uart_lock);
}

static uint32_t switches(void)
{
    return SW_READ() & 0xFu;
}

static void put_bin(uint32_t v, uint32_t bits)
{
    while (bits > 0u) {
        bits--;
        uart_putc((v >> bits) & 1u ? '1' : '0');
    }
}

static void put_pad(uint32_t v, uint32_t width)
{
    uint32_t digits = 1u;
    for (uint32_t t = v; t >= 10u; t /= 10u) {
        digits++;
    }
    while (digits < width) {
        uart_putc(' ');
        digits++;
    }
    uart_putdec(v);
}

static uint32_t runner_period(void)
{
    static const uint32_t speeds[4] = { 400u, 200u, 100u, 50u };
    if (runner_ms != 0u) {
        return runner_ms;
    }
    return speeds[(switches() >> 2) & 3u];
}

static void task_fast(void *arg)
{
    (void)arg;
    while (1) {
        if (GPIO_ODR & LED_FAST) {
            GPIO_CLR = LED_FAST;
        } else {
            GPIO_SET = LED_FAST;
        }
        kestrel_delay(MS(fast_ms));
    }
}

static void task_slow(void *arg)
{
    (void)arg;
    uint32_t last = kestrel_get_ticks();
    while (1) {
        GPIO_SET = LED_SLOW;
        kestrel_delay_until(&last, MS(500u));
        GPIO_CLR = LED_SLOW;
        kestrel_delay_until(&last, MS(500u));
    }
}

static void task_mirror(void *arg)
{
    (void)arg;
    while (1) {
        uint32_t on = (switches() & 3u) << 2;
        GPIO_SET = on;
        GPIO_CLR = LED_MIRROR & ~on;
        kestrel_delay(MS(20u));
    }
}

static void task_runner(void *arg)
{
    (void)arg;
    int32_t dir = 1;
    while (1) {
        if (!runner_paused) {
            GPIO_CLR = LED_RUNNER;
            GPIO_SET = 1u << (4u + runner_pos);
            if (runner_pos == 3u) {
                dir = -1;
            } else if (runner_pos == 0u) {
                dir = 1;
            }
            runner_pos = (uint32_t)((int32_t)runner_pos + dir);
        }
        kestrel_delay(MS(runner_period()));
    }
}

static void task_display(void *arg)
{
    (void)arg;
    uint8_t s[6];
    while (1) {
        if (hex_text_mode) {
            for (uint32_t i = 0u; i < 6u; i++) {
                s[5u - i] = seg_char(hex_text[i]);
            }
        } else {
            uint32_t ticks = kestrel_get_ticks();
            uint32_t sec = ticks / PORT_TICK_HZ;
            uint32_t min = (sec / 60u) % 100u;
            sec %= 60u;
            s[0] = seg_digit(sec);
            s[1] = seg_digit(sec / 10u);
            s[2] = seg_digit(min);
            if ((ticks % PORT_TICK_HZ) < PORT_TICK_HZ / 2u) {
                s[2] |= 0x80u;
            }
            s[3] = seg_digit(min / 10u);
            s[4] = runner_paused ? seg_char('P') : seg_char('R');
            s[5] = seg_char("0123456789ABCDEF"[switches()]);
        }
        hex_write(s);
        kestrel_delay(MS(50u));
    }
}

static void task_status(void *arg)
{
    (void)arg;
    uint32_t last = kestrel_get_ticks();
    while (1) {
        kestrel_delay_until(&last, MS(1000u));
        if (!status_on) {
            continue;
        }
        uint32_t ticks = kestrel_get_ticks();
        lock();
        uart_puts("\r\n[");
        put_pad(ticks / PORT_TICK_HZ, 5u);
        uart_puts(" s] ticks=");
        uart_putdec(ticks);
        uart_puts(" sw=");
        put_bin(switches(), 4u);
        uart_puts(" leds=");
        put_bin(GPIO_ODR & DEMO_LEDS, 8u);
        uart_puts(" runner=");
        if (runner_paused) {
            uart_puts("paused");
        } else {
            uart_putdec(runner_period());
            uart_puts("ms");
        }
        uart_puts("\r\nwren> ");
        for (uint32_t i = 0u; i < shell_len; i++) {
            uart_putc(shell_line[i]);
        }
        unlock();
    }
}

static bool str_eq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static const char *after(const char *line, const char *cmd)
{
    while (*cmd) {
        if (*line++ != *cmd++) {
            return NULL;
        }
    }
    if (*line != ' ') {
        return NULL;
    }
    while (*line == ' ') {
        line++;
    }
    return line;
}

static bool parse_uint(const char *s, uint32_t *out)
{
    uint32_t v = 0u;
    if (*s < '0' || *s > '9') {
        return false;
    }
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s++ - '0');
    }
    if (*s != '\0') {
        return false;
    }
    *out = v;
    return true;
}

static void cmd_help(void)
{
    uart_puts("commands:\r\n"
              "  help            this list\r\n"
              "  info            cpu and rtos info\r\n"
              "  uptime          time since start\r\n"
              "  sw              switch state\r\n"
              "  tasks           what every task does\r\n"
              "  blink <ms>      LED0 period (20..5000)\r\n"
              "  speed <ms>      runner period, 0 = from SW2..3\r\n"
              "  pause / resume  stop or start the runner\r\n"
              "  mute / unmute   1 s status line\r\n"
              "  hex <text>      show up to 6 chars on HEX5..0\r\n"
              "  hex clock       back to the clock display\r\n"
              "  echo <text>     print text\r\n"
              "  clear           clear the screen\r\n");
}

static void cmd_info(void)
{
    uint32_t hi = MTIME_HI;
    uint32_t lo = MTIME_LO;
    uart_puts("cpu    : wren-rv32, RV32I + Zicsr, 5-stage pipeline\r\n");
    uart_puts("rtos   : Kestrel, preemptive, tick ");
    uart_putdec(PORT_TICK_HZ);
    uart_puts(" Hz\r\n");
    uart_puts("mtime  : 0x");
    uart_puthex(hi);
    uart_puthex(lo);
    uart_puts("\r\n");
}

static void cmd_uptime(void)
{
    uint32_t ticks = kestrel_get_ticks();
    uint32_t s = ticks / PORT_TICK_HZ;
    uart_putdec(s / 3600u);
    uart_puts("h ");
    uart_putdec((s / 60u) % 60u);
    uart_puts("m ");
    uart_putdec(s % 60u);
    uart_puts("s (");
    uart_putdec(ticks);
    uart_puts(" ticks)\r\n");
}

static void cmd_tasks(void)
{
    uart_puts("prio 3  fast    LED0 toggles every ");
    uart_putdec(fast_ms);
    uart_puts(" ms\r\n");
    uart_puts("prio 3  slow    LED1 1 Hz (delay_until, no drift)\r\n");
    uart_puts("prio 2  mirror  SW0..1 -> LED2..3 every 20 ms\r\n");
    uart_puts("prio 2  runner  LED4..7 back and forth\r\n");
    uart_puts("prio 2  shell   this command line\r\n");
    uart_puts("prio 2  display HEX: SW | run/pause | mm.ss\r\n");
    uart_puts("prio 1  status  1 s status line\r\n");
}

static void execute(const char *line)
{
    const char *arg;
    uint32_t v;

    if (*line == '\0') {
        return;
    }
    if (str_eq(line, "help")) {
        cmd_help();
    } else if (str_eq(line, "info")) {
        cmd_info();
    } else if (str_eq(line, "uptime")) {
        cmd_uptime();
    } else if (str_eq(line, "sw")) {
        uart_puts("SW3..0 = ");
        put_bin(switches(), 4u);
        uart_puts("\r\n");
    } else if (str_eq(line, "tasks")) {
        cmd_tasks();
    } else if ((arg = after(line, "blink")) != NULL) {
        if (parse_uint(arg, &v) && v >= 20u && v <= 5000u) {
            fast_ms = v;
            uart_puts("ok\r\n");
        } else {
            uart_puts("usage: blink <20..5000>\r\n");
        }
    } else if ((arg = after(line, "speed")) != NULL) {
        if (parse_uint(arg, &v) && (v == 0u || (v >= 10u && v <= 5000u))) {
            runner_ms = v;
            uart_puts("ok\r\n");
        } else {
            uart_puts("usage: speed <0 | 10..5000>\r\n");
        }
    } else if (str_eq(line, "pause")) {
        runner_paused = true;
        uart_puts("runner paused\r\n");
    } else if (str_eq(line, "resume")) {
        runner_paused = false;
        uart_puts("runner running\r\n");
    } else if (str_eq(line, "mute")) {
        status_on = false;
        uart_puts("status off\r\n");
    } else if (str_eq(line, "unmute")) {
        status_on = true;
        uart_puts("status on\r\n");
    } else if ((arg = after(line, "hex")) != NULL) {
        if (str_eq(arg, "clock")) {
            hex_text_mode = false;
        } else {
            uint32_t i = 0u;
            while (i < 6u && arg[i] != '\0') {
                hex_text[i] = arg[i];
                i++;
            }
            while (i < 6u) {
                hex_text[i++] = ' ';
            }
            hex_text_mode = true;
        }
        uart_puts("ok\r\n");
    } else if ((arg = after(line, "echo")) != NULL) {
        uart_puts(arg);
        uart_puts("\r\n");
    } else if (str_eq(line, "clear")) {
        uart_puts("\x1b[2J\x1b[H");
    } else {
        uart_puts("unknown command, try help\r\n");
    }
}

static void task_shell(void *arg)
{
    (void)arg;

    lock();
    uart_puts("wren> ");
    unlock();
    while (1) {
        while (UART_STATUS & UART_RX_VALID) {
            char c = (char)UART_RXDATA;
            lock();
            if (c == '\r' || c == '\n') {
                uart_puts("\r\n");
                shell_line[shell_len] = '\0';
                execute(shell_line);
                shell_len = 0u;
                uart_puts("wren> ");
            } else if (c == 0x7F || c == 0x08) {
                if (shell_len > 0u) {
                    shell_len--;
                    uart_puts("\b \b");
                }
            } else if (c >= ' ' && c <= '~' && shell_len < sizeof(shell_line) - 1u) {
                shell_line[shell_len++] = c;
                uart_putc(c);
            }
            unlock();
        }
        kestrel_delay(MS(10u));
    }
}

int main(void)
{
    if (WREN_UART_DIV != 0) {
        UART_DIV = WREN_UART_DIV;
    }
    GPIO_ODR = 0u;
    GPIO_DIR = DEMO_LEDS;
    kestrel_mutex_init(&uart_lock);

    uart_puts("\r\n\r\n=== wren-rv32 + Kestrel RTOS demo ===\r\n");
    uart_puts("7 tasks, type 'help'\r\n");

    kestrel_new_task(task_fast, NULL, 3U);
    kestrel_new_task(task_slow, NULL, 3U);
    kestrel_new_task(task_mirror, NULL, 2U);
    kestrel_new_task(task_runner, NULL, 2U);
    kestrel_new_task(task_shell, NULL, 2U);
    kestrel_new_task(task_display, NULL, 2U);
    kestrel_new_task(task_status, NULL, 1U);
    kestrel_start();
}
