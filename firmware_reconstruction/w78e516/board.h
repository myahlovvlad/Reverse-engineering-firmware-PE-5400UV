#ifndef PE5400_W78_BOARD_H
#define PE5400_W78_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __INTELLISENSE__
#include "intellisense.h"
#endif

// Внешняя F-RAM занимает XDATA 0000h–7FFFh. Кадр LCD состоит из восьми страниц.
#define PE_FRAM_BYTES 32768u
#define PE_LCD_BYTES 1024u

enum pe_axis { PE_FILTER, PE_LAMP, PE_WAVELENGTH };

void pe_uart_init(void);
void pe_uart_send(uint8_t byte);
// Возвращает -1, если приёмный регистр UART пуст.
int pe_uart_receive(void);
// Передаёт управление загрузчику, который должен быть записан в LDROM.
void pe_uart_enter_isp(void);

bool pe_fram_read(uint16_t address, uint8_t *out);
bool pe_fram_write(uint16_t address, uint8_t value);

void pe_adc_init(void);
bool pe_adc_read(uint16_t *out);

void pe_ports_init(void);
// Нажатые кнопки строки 0–3 представлены единицами в битах 4–7.
uint8_t pe_key_columns(uint8_t row);
// Возвращает уровни датчиков положения фильтра, лампы и решётки в битах 1–3.
uint8_t pe_position_inputs(void);
// Выставляет фазы одного двигателя. Последовательность и задержки задаёт вызывающий код.
bool pe_motor_phase(enum pe_axis axis, uint8_t phase);
// Передаёт 1024 байта в порядке страниц LCD от верхней к нижней.
void pe_lcd_draw(const uint8_t *frame);

#endif
