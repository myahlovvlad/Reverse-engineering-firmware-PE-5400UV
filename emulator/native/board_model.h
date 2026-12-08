#ifndef PE5400_BOARD_MODEL_H
#define PE5400_BOARD_MODEL_H

#include <stdbool.h>
#include <stdint.h>

enum { PE_MODEL_ADC = 1, PE_MODEL_MOTION = 2 };
enum { PE_FAULT_ADC_NOT_READY = 1, PE_FAULT_FILTER_JAM = 2,
       PE_FAULT_SECONDARY_JAM = 4, PE_FAULT_WAVELENGTH_JAM = 8 };

struct pe_axis {
    int phase;
    int position;
    int steps;
};

struct pe_adc {
    uint16_t sample;
    uint16_t shift_out;
    uint16_t last_sample;
    uint8_t shift_in;
    uint8_t bits;
    uint8_t setup;
    uint8_t clock;
    uint8_t selected_register;
    uint8_t phase;
    bool dout;
    bool standby;
    uint64_t ready_at;
    int conversions;
};

struct pe_board {
    int profile;
    int faults;
    struct pe_adc adc;
    struct pe_axis axes[3];
};

void pe_board_reset(struct pe_board *board);
void pe_adc_pins(struct pe_board *board, uint8_t before, uint8_t after, uint64_t cycle);
uint8_t pe_adc_levels(const struct pe_board *board, uint64_t cycle, uint8_t levels);
void pe_motion_write(struct pe_board *board, uint16_t address, uint8_t value);
uint8_t pe_motion_inputs(const struct pe_board *board, uint8_t inputs);
int pe_board_status(const struct pe_board *board, int field);

#endif
