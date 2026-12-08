#ifndef PE5400_W78_INTELLISENSE_H
#define PE5400_W78_INTELLISENSE_H

#ifdef __INTELLISENSE__
#include <stdbool.h>
#include <stdint.h>

// Для разбора в редакторе. При целевой сборке классы памяти и адреса задаёт SDCC.
#define __code
#define __xdata
#define __at(address)
#define __sfr volatile uint8_t
#define __sbit volatile bool

// Имена регистров из заголовка 8051.h, используемые в board.c.
extern volatile uint8_t PCON, TCON, TMOD, TL0, TL1, TH0, TH1, SCON, SBUF, IE, IP;
extern volatile bool TR0, TR1, TF0, RI, TI;
#endif

#endif
