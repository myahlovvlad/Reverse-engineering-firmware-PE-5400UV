#include "board_model.h"

#include <string.h>

enum { SCLK = 0x01, CS = 0x02, DRDY = 0x04, DOUT = 0x08, DIN = 0x10 };
enum { ADC_COMMAND, ADC_WRITE, ADC_READ_DATA, ADC_READ_REGISTER };
enum { FILTER, SECONDARY, WAVELENGTH };

void pe_board_reset(struct pe_board *board)
{
    const uint16_t sample = board->adc.sample;
    memset(&board->adc, 0, sizeof(board->adc));
    board->adc.sample = sample;
    board->adc.dout = true;
    board->axes[FILTER] = (struct pe_axis){-1, 4, 0};
    board->axes[SECONDARY] = (struct pe_axis){-1, 12, 0};
    board->axes[WAVELENGTH] = (struct pe_axis){-1, 4, 0};
}

static void adc_schedule(struct pe_adc *adc, uint64_t cycle)
{
    // Clock register FS[1:0] for the model's 2.4576 MHz ADC master clock.
    static const unsigned int rate[] = {20, 25, 100, 200};
    static const unsigned int rate_clk[] = {50, 60, 250, 500};
    const unsigned int *rates = (adc->clock & 0x04) ? rate_clk : rate;
    adc->ready_at = cycle + 1843200 / rates[adc->clock & 3];
}

static void clock_adc(struct pe_adc *adc, bool din, uint64_t cycle)
{
    if (adc->phase == ADC_READ_DATA || adc->phase == ADC_READ_REGISTER) {
        const unsigned int width = adc->phase == ADC_READ_DATA ? 16 : 8;
        adc->dout = ((adc->shift_out >> (width - 1 - adc->bits)) & 1u) != 0;
        if (++adc->bits == width) {
            if (adc->phase == ADC_READ_DATA) {
                adc->last_sample = adc->shift_out;
                ++adc->conversions;
                adc_schedule(adc, cycle);
            }
            adc->bits = 0;
            adc->phase = ADC_COMMAND;
        }
        return;
    }
    if (adc->phase == ADC_COMMAND && adc->bits == 0 && din) {
        return; // The communication register accepts a zero as its first bit.
    }
    adc->shift_in = (uint8_t)((adc->shift_in << 1) | (din ? 1u : 0u));
    if (++adc->bits != 8) {
        return;
    }
    const uint8_t value = adc->shift_in;
    adc->bits = adc->shift_in = 0;
    if (adc->phase == ADC_WRITE) {
        if (adc->selected_register == 1) {
            adc->setup = value;
            adc_schedule(adc, cycle);
        } else if (adc->selected_register == 2) {
            adc->clock = value;
            adc_schedule(adc, cycle);
        }
        adc->phase = ADC_COMMAND;
        return;
    }
    adc->selected_register = (value >> 4) & 7;
    adc->standby = (value & 4) != 0;
    if ((value & 8) == 0) {
        adc->phase = ADC_WRITE;
    } else if (adc->selected_register == 3) {
        adc->shift_out = adc->sample;
        adc->phase = ADC_READ_DATA;
    } else {
        if (adc->selected_register == 0) {
            adc->shift_out = adc->standby || cycle < adc->ready_at ? 0x80 : 0;
        } else if (adc->selected_register == 1) {
            adc->shift_out = adc->setup;
        } else {
            adc->shift_out = adc->selected_register == 2 ? adc->clock : 0;
        }
        adc->phase = ADC_READ_REGISTER;
    }
}

void pe_adc_pins(struct pe_board *board, uint8_t before, uint8_t after, uint64_t cycle)
{
    if ((board->profile & PE_MODEL_ADC) && !(after & CS) && !(before & SCLK) && (after & SCLK)) {
        clock_adc(&board->adc, (after & DIN) != 0, cycle);
    }
}

uint8_t pe_adc_levels(const struct pe_board *board, uint64_t cycle, uint8_t levels)
{
    if (board->profile & PE_MODEL_ADC) {
        if (!(board->faults & PE_FAULT_ADC_NOT_READY) && !board->adc.standby && cycle >= board->adc.ready_at) {
            levels &= (uint8_t)~DRDY;
        }
        if (!board->adc.dout) {
            levels &= (uint8_t)~DOUT;
        }
    }
    return levels;
}

static void step_axis(struct pe_axis *axis, uint8_t coils, int orientation, bool jammed)
{
    static const uint8_t phases[] = {1, 3, 2, 6, 4, 12, 8, 9};
    for (int next = 0; next < 8; ++next) {
        if (phases[next] != coils) {
            continue;
        }
        if (axis->phase >= 0 && !jammed) {
            const int delta = (next - axis->phase + 8) % 8;
            if (delta == 1 || delta == 7) {
                axis->position += delta == 1 ? orientation : -orientation;
                ++axis->steps;
            }
        }
        axis->phase = next;
        return;
    }
}

void pe_motion_write(struct pe_board *board, uint16_t address, uint8_t value)
{
    if (!(board->profile & PE_MODEL_MOTION)) {
        return;
    }
    if (address == 0x8000) {
        step_axis(&board->axes[FILTER], value & 0xf, 1, (board->faults & PE_FAULT_FILTER_JAM) != 0);
        step_axis(&board->axes[SECONDARY], value >> 4, 1, (board->faults & PE_FAULT_SECONDARY_JAM) != 0);
    } else if (address == 0x8002) {
        step_axis(&board->axes[WAVELENGTH], value >> 4, -1, (board->faults & PE_FAULT_WAVELENGTH_JAM) != 0);
    }
}

uint8_t pe_motion_inputs(const struct pe_board *board, uint8_t inputs)
{
    if (board->profile & PE_MODEL_MOTION) {
        // Filter index has finite width and is high when the wheel sees the marker.
        const int period = 800;
        const int filter_position = (board->axes[FILTER].position % period + period) % period;
        if (filter_position >= 8) {
            inputs &= (uint8_t)~0x02;
        }
        for (int axis = SECONDARY; axis <= WAVELENGTH; ++axis) {
            if (board->axes[axis].position <= 0) {
                inputs &= (uint8_t)~(2u << axis);
            }
        }
    }
    return inputs;
}

int pe_board_status(const struct pe_board *board, int field)
{
    switch (field) {
    case 0: case 1: case 2: return board->axes[field].position;
    case 3: return board->adc.conversions;
    case 4: case 5: case 6: return board->axes[field - 4].steps;
    case 7: return board->adc.last_sample;
    case 8: return board->adc.clock;
    case 9: return board->adc.setup;
    case 10: return board->profile;
    case 11: return board->faults;
    default: return -1;
    }
}
