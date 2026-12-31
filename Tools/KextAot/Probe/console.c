#include <stdint.h>
#include <stddef.h>

#ifndef AOT_PASS_LABEL
#define AOT_PASS_LABEL "BOOT-TRANSLATE PASS (6 comparisons)"
#endif

enum {
    UART_DATA = 0x00,
    UART_FLAGS = 0x18,
    UART_BAUD_INT = 0x24,
    UART_BAUD_FRAC = 0x28,
    UART_LINE_CONTROL = 0x2c,
    UART_CONTROL = 0x30,
    UART_INTERRUPT_MASK = 0x38,
    UART_INTERRUPT_CLEAR = 0x44,
    UART_TX_FULL = 1U << 5,
    UART_ENABLE_TX_RX = 0x301,
};

static volatile uint32_t startup_data = 0x4b41544f;
static volatile uint32_t startup_bss;

extern int aot_smoke_cases(void);

static volatile uint32_t *uart(unsigned reg) {
    return (volatile uint32_t *)(uintptr_t)(0x09000000U + reg);
}

static void uart_setup(void) {
    *uart(UART_CONTROL) = 0;
    *uart(UART_INTERRUPT_MASK) = 0;
    *uart(UART_INTERRUPT_CLEAR) = 0x7ff;
    *uart(UART_BAUD_INT) = 13;
    *uart(UART_BAUD_FRAC) = 1;
    *uart(UART_LINE_CONTROL) = 3U << 5;
    *uart(UART_CONTROL) = UART_ENABLE_TX_RX;
}

static void write_byte(unsigned char byte) {
    while ((*uart(UART_FLAGS) & UART_TX_FULL) != 0) {
    }
    *uart(UART_DATA) = byte;
}

static void print(const char *text) {
    for (; *text != '\0'; ++text) {
        write_byte((unsigned char)*text);
    }
}

static void print_hex(uint64_t value) {
    static const char digits[] = "0123456789abcdef";
    for (int shift = 60; shift >= 0; shift -= 4) {
        write_byte((unsigned char)digits[(value >> shift) & 15]);
    }
}

void boot_aot_output(const uint8_t *buffer, size_t size) {
    static const char digits[] = "0123456789abcdef";
    print("MACHO ");
    for (size_t i = 0; i < size; ++i) {
        write_byte(digits[buffer[i] >> 4]);
        write_byte(digits[buffer[i] & 15]);
    }
    print("\r\n");
}

void bare_metal_bad_level(void) {
    uart_setup();
    print("KEXT-AOT BARE-METAL FAIL expected EL1\r\n");
}

void bare_metal_fault(uint64_t exception, uint64_t address) {
    uart_setup();
    print("KEXT-AOT BARE-METAL FAIL exception ESR=");
    print_hex(exception);
    print(" ELR=");
    print_hex(address);
    print("\r\n");
}

void bare_metal_main(void) {
    uart_setup();
    print("KEXT-AOT BARE-METAL EL1\r\n");
    if (startup_data != 0x4b41544fU || startup_bss != 0) {
        print("KEXT-AOT BARE-METAL FAIL memory initialization\r\n");
        return;
    }
    int status = aot_smoke_cases();
    if (status == 2) {
        print("BOOT-TRANSLATE REJECTED\r\n");
        return;
    }
    if (status != 0) {
        print("KEXT-AOT BARE-METAL FAIL comparison\r\n");
        return;
    }
    print(AOT_PASS_LABEL "\r\n");
}
