#include "board.h"

#ifdef __INTELLISENSE__
#define XDATA_BYTE(address) (*(volatile uint8_t *)(uintptr_t)(address))
#else
#include <8051.h>
#define XDATA_BYTE(address) (*(volatile __xdata uint8_t *)(address))
#endif

// Дополнительные регистры W78E516DDG для разрешения записи и входа в ISP.
__sfr __at (0xbf) CHPCON;
__sfr __at (0xf6) CHPENR;

// P1.0–P1.4 идут к AD7705. Остальные объявления описывают управление LCD.
__sbit __at (0x90) ADC_SCLK;
__sbit __at (0x91) ADC_CS_N;
__sbit __at (0x92) ADC_DRDY_N;
__sbit __at (0x93) ADC_DOUT;
__sbit __at (0x94) ADC_DIN;
__sbit __at (0x97) LCD_EN;
__sbit __at (0xb2) LCD_DI;
__sbit __at (0xb3) LCD_RW;
__sbit __at (0xb4) LCD_CS_A_N;
__sbit __at (0xb5) LCD_CS_B_N;

// Внешние параллельные порты по КД. U1 обслуживает двигатели и клавиатуру, U2 передаёт данные LCD.
__xdata __at (0x8000) volatile uint8_t U1_A;
__xdata __at (0x8001) volatile uint8_t U1_B;
__xdata __at (0x8002) volatile uint8_t U1_C;
__xdata __at (0x8003) volatile uint8_t U1_CONTROL;
__xdata __at (0xa001) volatile uint8_t U2_B;
__xdata __at (0xa003) volatile uint8_t U2_CONTROL;

void pe_uart_init(void)
{
    CHPENR = 0x87;
    CHPENR = 0x59;
    CHPCON &= 0xef; // MOVX обращается к внешней F-RAM и по адресам ниже 0100h.
    CHPENR = 0;
    // Таймер 1 в режиме автоперезагрузки задаёт 115200 бод при такте 22,1184 МГц.
    TR1 = 0;
    TMOD = (TMOD & 0x0f) | 0x20;
    SCON = 0x50;
    PCON |= 0x80;
    TH1 = 0xff;
    TL1 = 0xff;
    TR1 = 1;
}

void pe_uart_send(uint8_t byte)
{
    TI = 0;
    SBUF = byte;
    while (!TI) {
    }
    TI = 0;
}

int pe_uart_receive(void)
{
    if (!RI) {
        return -1;
    }
    RI = 0;
    return SBUF;
}

void pe_uart_enter_isp(void)
{
    // Повторяем вход в ISP из оригинальной прошивки. Обмен с ПК продолжает код в LDROM.
    CHPENR = 0x87;
    CHPENR = 0x59;
    CHPCON = 0x03;
    TCON = 0;
    IP = 0;
    IE = 0x82;
    TL0 = 0xf0;
    TH0 = 0xff;
    TMOD = 0x01;
    TCON = 0x10;
    PCON = 0x01;
    for (;;) {
    }
}

bool pe_fram_read(uint16_t address, uint8_t *out)
{
    if (address >= PE_FRAM_BYTES || !out) {
        return false;
    }
    *out = XDATA_BYTE(address);
    return true;
}

bool pe_fram_write(uint16_t address, uint8_t value)
{
    if (address >= PE_FRAM_BYTES) {
        return false;
    }
    XDATA_BYTE(address) = value;
    return true;
}

static void adc_send(uint8_t byte)
{
    ADC_CS_N = 0;
    for (uint8_t bit = 0; bit < 8; ++bit) {
        ADC_SCLK = 0;
        ADC_DIN = (byte & 0x80) != 0;
        ADC_SCLK = 1;
        byte <<= 1;
    }
    ADC_CS_N = 1;
    ADC_DIN = 1;
}

void pe_adc_init(void)
{
    ADC_DRDY_N = 1;
    ADC_DOUT = 1;
    ADC_CS_N = 1;
    ADC_SCLK = 1;
    ADC_DIN = 1;
    // Настройки исходной прошивки для канала 1. Пары байтов задают регистры Clock и Setup.
    adc_send(0x20);
    adc_send(0x01);
    adc_send(0x10);
    adc_send(0x44);
}

bool pe_adc_read(uint16_t *out)
{
    if (!out) {
        return false;
    }
    TR0 = 0;
    TMOD = (TMOD & 0xf0) | 0x01;
    TH0 = 0;
    TL0 = 0;
    TF0 = 0;
    TR0 = 1;
    // Таймер 0 ограничивает ожидание активного низкого уровня DRDY.
    uint8_t remaining = 15;
    while (ADC_DRDY_N) {
        if (TF0) {
            TF0 = 0;
            if (--remaining == 0) {
                TR0 = 0;
                return false;
            }
        }
    }
    TR0 = 0;

    // Читаем 16-битный регистр данных, начиная со старшего бита.
    adc_send(0x38);
    ADC_CS_N = 0;
    uint16_t value = 0;
    for (uint8_t bit = 0; bit < 16; ++bit) {
        ADC_SCLK = 0;
        ADC_SCLK = 1;
        value = (uint16_t)((value << 1) | ADC_DOUT);
    }
    ADC_CS_N = 1;
    *out = value;
    return true;
}

void pe_ports_init(void)
{
    LCD_CS_A_N = 1;
    LCD_CS_B_N = 1;
    LCD_EN = 0;
    LCD_RW = 0;
    U1_CONTROL = 0x82;
    U1_A = 0;
    U1_C = 0x0f;
    U2_CONTROL = 0x81;
}

uint8_t pe_key_columns(uint8_t row)
{
    if (row >= 4) {
        return 0;
    }
    // Строки клавиатуры занимают младшую половину U1_C. Старшие биты управляют решёткой.
    const uint8_t idle = U1_C | 0x0f;
    U1_C = idle & (uint8_t)~(1u << row);
    uint8_t columns = (uint8_t)(~U1_B & 0xf0);
    U1_C = idle;
    return columns;
}

uint8_t pe_position_inputs(void)
{
    return U1_B & 0x0e;
}

bool pe_motor_phase(enum pe_axis axis, uint8_t phase)
{
    switch (axis) {
    case PE_FILTER:
        U1_A = (U1_A & 0xf0) | (phase & 0x0f);
        break;
    case PE_LAMP:
        U1_A = (U1_A & 0x0f) | (phase << 4);
        break;
    case PE_WAVELENGTH:
        U1_C = (U1_C & 0x0f) | (phase << 4);
        break;
    default:
        return false;
    }
    return true;
}

static void lcd_send(bool data, uint8_t byte)
{
    LCD_DI = data;
    U2_B = byte;
    LCD_EN = 1;
#ifndef __INTELLISENSE__
    __asm
        nop
        nop
    __endasm;
#endif
    LCD_EN = 0;
#ifndef __INTELLISENSE__
    __asm
        nop
        nop
    __endasm;
#endif
}

void pe_lcd_draw(const uint8_t *frame)
{
    // Каждая половина контроллера принимает 64 столбца. В байте 8 вертикальных пикселей.
    for (uint8_t half = 0; half < 2; ++half) {
        LCD_CS_A_N = half == 0;
        LCD_CS_B_N = half != 0;
        lcd_send(false, 0x3f);
        lcd_send(false, 0xc0);
        for (uint8_t page = 0; page < 8; ++page) {
            lcd_send(false, 0xb8 | page);
            lcd_send(false, 0x40);
            const uint8_t *row = frame + (uint16_t)page * 128u + (uint16_t)half * 64u;
            for (uint8_t column = 0; column < 64; ++column) {
                lcd_send(true, row[column]);
            }
        }
        LCD_CS_A_N = 1;
        LCD_CS_B_N = 1;
    }
}
