#include "board.h"
#include "settings.h"

// Диагностическое приложение APROM для проверки UART, АЦП и F-RAM.
static void text(const __code char *value)
{
    while (*value) {
        pe_uart_send(*value++);
    }
}

static void hex_byte(uint8_t value)
{
    static const __code char digits[] = "0123456789ABCDEF";
    pe_uart_send(digits[value >> 4]);
    pe_uart_send(digits[value & 0x0f]);
}

static bool connected;

static void diagnostics(char command)
{
    // Однобуквенные команды читают АЦП и F-RAM без установки сеанса.
    switch (command) {
        case '?':
            text("a ADC, m F-RAM[0000], s settings\r\n");
            break;
        case 'a': {
            uint16_t sample;
            pe_adc_init();
            if (pe_adc_read(&sample)) {
                text("ADC=");
                hex_byte(sample >> 8);
                hex_byte((uint8_t)sample);
                text("\r\n");
            } else {
                text("ADC timeout\r\n");
            }
            break;
        }
        case 'm': {
            uint8_t value;
            if (pe_fram_read(0, &value)) {
                text("FRAM[0000]=");
                hex_byte(value);
                text("\r\n");
            }
            break;
        }
        case 's': {
            struct pe_original_settings settings;
            if (pe_read_original_settings(&settings)) {
                text("MODE=");
                pe_uart_send(settings.mode);
                text(" WL=");
                for (uint8_t i = 0; i < sizeof(settings.wavelength_be); ++i) {
                    hex_byte(settings.wavelength_be[i]);
                }
                text("\r\n");
            } else {
                text("Settings unavailable\r\n");
            }
            break;
        }
    }
}

static bool same(const char *input, const __code char *name)
{
    while (*name && *input == *name) {
        ++input;
        ++name;
    }
    return *input == *name;
}

static void decimal(uint16_t value)
{
    uint8_t digits[5];
    uint8_t n = 0;
    do {
        digits[n++] = (uint8_t)(value % 10) + '0';
        value /= 10;
    } while (value);
    while (n) {
        pe_uart_send(digits[--n]);
    }
}

static bool print_wavelength(void)
{
    struct pe_original_settings settings;
    if (!pe_read_original_settings(&settings)) {
        return false;
    }
    uint32_t bits = 0;
    for (uint8_t i = 0; i < sizeof(settings.wavelength_be); ++i) {
        bits = (bits << 8) | settings.wavelength_be[i];
    }
    // Разбираем binary32 из F-RAM и округляем до десятых долей нанометра целыми числами.
    const uint8_t exponent = (bits >> 23) & 0xff;
    if ((bits & 0x80000000ul) || exponent < 134 || exponent > 136) {
        return false;
    }
    const uint32_t mantissa = (bits & 0x7ffffful) | 0x800000ul;
    const uint8_t shift = 150 - exponent;
    const uint16_t tenths = (uint16_t)((mantissa * 10 + (1ul << (shift - 1))) >> shift);
    if (tenths < 1900 || tenths > 10000) {
        return false;
    }
    if (tenths < 10000) {
        pe_uart_send(' ');
    }
    decimal(tenths / 10);
    pe_uart_send('.');
    decimal(tenths % 10);
    return true;
}

static void command(const char *line)
{
    if (!line[1] && (*line == '?' || *line == 'a' || *line == 'm' || *line == 's')) {
        diagnostics(*line);
        return;
    }
    // Штатные команды приложения возвращают эхо, CR LF и приглашение.
    for (const char *byte = line; *byte; ++byte) {
        pe_uart_send(*byte);
    }
    text("\r\n");
    if (same(line, "connect")) {
        connected = true;
        text("ok.");
    } else if (same(line, "help")) {
        text("connect   quit   gettype   getsoftver   getwl   ge 1   ud");
    } else if (!connected) {
        text("Error");
    } else if (same(line, "quit")) {
        connected = false;
    } else if (same(line, "gettype")) {
        text("PE-5400UV");
    } else if (same(line, "getsoftver")) {
        text("W78-BSP");
    } else if (same(line, "getwl")) {
        if (!print_wavelength()) {
            text("Error");
        }
    } else if (same(line, "ge 1")) {
        uint16_t sample;
        pe_adc_init();
        if (pe_adc_read(&sample)) {
            decimal(sample);
            text("\r\n");
        } else {
            text("Error");
        }
    } else if (same(line, "ud")) {
        pe_uart_enter_isp();
    } else {
        text("Invalid Command.");
    }
    text("\r\n>");
}

int main(void)
{
    char line[30];
    uint8_t length = 0;
    bool invalid = false;
    pe_uart_init();
    text("PE5400 W78 BSP\r\n");
    for (;;) {
        const int byte = pe_uart_receive();
        if (byte < 0) {
            continue;
        }
        if (byte == '\r' || byte == '\n') {
            if (invalid) {
                text("Bad Argument\r\n>");
            } else if (length) {
                line[length] = '\0';
                command(line);
            }
            length = 0;
            invalid = false;
        } else if (byte < 32 || byte > 126 || length == sizeof(line) - 1) {
            // После неверного байта или переполнения ждём конца строки для синхронизации.
            invalid = true;
        } else if (!invalid) {
            line[length++] = (char)byte;
        }
    }
}
