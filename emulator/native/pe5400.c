#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "emu8051.h"
#include "board_model.h"

#ifdef _WIN32
#define PE_API __declspec(dllexport)
#else
#define PE_API __attribute__((visibility("default")))
#endif

enum { ADDRESS_SPACE = 65536, FRAM_SIZE = 32768, UART_CAPACITY = 4096, IO_CAPACITY = 8192 };
enum { AUXR = 0x8e, CHPCON = 0xbf, CHPENR = 0xf6 };

struct io_event {
    uint64_t cycle;
    uint16_t pc;
    uint16_t address;
    uint8_t value;
    char kind;
};

struct pe5400 {
    struct em8051 cpu;  /* The callbacks receive this first member. */
    uint8_t code[ADDRESS_SPACE];
    uint8_t xdata[ADDRESS_SPACE];
    uint8_t upper[128];
    uint8_t aux[256];
    uint8_t port_levels[4];
    uint8_t p1_latch;
    struct pe_board board;
    uint8_t keypad_columns[4];
    uint64_t cycles;
    uint64_t instructions;
    uint64_t hits[ADDRESS_SPACE];
    uint64_t xreads[ADDRESS_SPACE];
    uint64_t xwrites[ADDRESS_SPACE];
    struct io_event io[IO_CAPACITY];
    unsigned int io_count;
    unsigned int io_next;
    bool board_capture;
    uint8_t capture_adc;
    uint8_t capture_home;
    uint8_t tx_queue[UART_CAPACITY];
    unsigned int tx_read;
    unsigned int tx_write;
    unsigned int uart_overruns;
    unsigned int tx_ticks;
    unsigned int rx_ticks;
    uint8_t tx_byte;
    uint8_t rx_byte;
    uint8_t rx_latch;
    int core_error;
    int exception_code;
    uint16_t executed_pc;
    unsigned int image_size;
    uint8_t chp_sequence;
    uint8_t chp_value;
    bool isp_waiting;
};

static void trace_io(struct pe5400 *machine, char kind, uint16_t address, uint8_t value)
{
    struct io_event *event = &machine->io[machine->io_next];
    *event = (struct io_event){machine->cycles, machine->executed_pc, address, value, kind};
    machine->io_next = (machine->io_next + 1) % IO_CAPACITY;
    if (machine->io_count < IO_CAPACITY) {
        ++machine->io_count;
    }
}

static void trace_adc_pins(struct pe5400 *machine, uint8_t value)
{
    const uint8_t pins = value & 0x1f;
    if (machine->board_capture && machine->capture_adc != pins) {
        machine->capture_adc = pins;
        trace_io(machine, 'A', 0x90, pins);
    }
}

static bool uses_aux_ram(struct em8051 *cpu, uint16_t address)
{
    return address < 0x100 && (cpu->mSFR[CHPCON - 0x80] & 0x10) != 0;
}

static uint16_t external_address(struct em8051 *cpu, uint16_t address)
{
    // MOVX via R0/R1 drives the high byte from the P2 latch.
    const uint8_t opcode = cpu->mCodeMem[cpu->mPC];
    if (opcode == 0xe2 || opcode == 0xe3 || opcode == 0xf2 || opcode == 0xf3) {
        return (uint16_t)(address | (cpu->mSFR[REG_P2] << 8));
    }
    return address;
}

static uint8_t read_xdata(struct em8051 *cpu, uint16_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    if (uses_aux_ram(cpu, address)) {
        return machine->aux[address];
    }
    address = external_address(cpu, address);
    ++machine->xreads[address];
    if (address == 0x8001 && (machine->xdata[0x8003] & 0x02)) {
        // The firmware configures port B as input and scans rows on port C.
        uint8_t value = 0xff;
        for (unsigned int row = 0; row < 4; ++row) {
            if (!(machine->xdata[0x8002] & (1u << row))) {
                value &= (uint8_t)~machine->keypad_columns[row];
            }
        }
        return pe_motion_inputs(&machine->board, value);
    }
    return machine->xdata[address];
}

static void write_xdata(struct em8051 *cpu, uint16_t address, uint8_t value)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    if (uses_aux_ram(cpu, address)) {
        machine->aux[address] = value;
        return;
    }
    address = external_address(cpu, address);
    ++machine->xwrites[address];
    const uint8_t previous = machine->xdata[address];
    machine->xdata[address] = value;
    if (address == 0x8000 || address == 0x8002) {
        pe_motion_write(&machine->board, address, value);
        const uint8_t mask = address == 0x8000 ? 0xff : 0xf0;
        if (machine->board_capture && ((previous ^ value) & mask)) {
            trace_io(machine, 'M', address, value & mask);
            const uint8_t home = pe_motion_inputs(&machine->board, 0xff) & 0x0e;
            if (home != machine->capture_home) {
                machine->capture_home = home;
                trace_io(machine, 'H', 0x8001, home);
            }
        }
    }
}

static uint8_t read_port(struct em8051 *cpu, uint8_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    uint8_t levels = machine->port_levels[(address - 0x80) >> 4];
    if (address == 0x90) {
        levels = pe_adc_levels(&machine->board, machine->cycles, levels);
        trace_adc_pins(machine, cpu->mSFR[address - 0x80] & levels);
    }
    return cpu->mSFR[address - 0x80] & levels;
}

static void write_port(struct em8051 *cpu, uint8_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    const uint8_t value = cpu->mSFR[address - 0x80];
    if (address == 0x90) {
        pe_adc_pins(&machine->board, machine->p1_latch, value, machine->cycles);
        machine->p1_latch = value;
        trace_adc_pins(machine, value & pe_adc_levels(&machine->board, machine->cycles, machine->port_levels[1]));
    }
    if (!machine->board_capture) {
        trace_io(machine, 'P', address, value);
    }
}

static unsigned int uart_frame_ticks(const struct em8051 *cpu)
{
    // Mode 1, 8N1, Timer 1 auto-reload. SMOD halves the divisor.
    const unsigned int divisor = (cpu->mSFR[REG_PCON] & 0x80) ? 16 : 32;
    return 10 * divisor * (256 - cpu->mSFR[REG_TH1]);
}

static bool uart_clock_running(const struct em8051 *cpu)
{
    return (cpu->mSFR[REG_TCON] & 0x40) && (cpu->mSFR[REG_TMOD] & 0xf0) == 0x20
        && (cpu->mSFR[REG_SCON] & 0xc0) == 0x40;
}

static uint8_t read_sbuf(struct em8051 *cpu, uint8_t address)
{
    (void)address;
    return ((struct pe5400 *)cpu)->rx_latch;
}

static void write_sbuf(struct em8051 *cpu, uint8_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    if (machine->tx_ticks) {
        ++machine->uart_overruns;
    }
    machine->tx_byte = cpu->mSFR[address - 0x80];
    machine->tx_ticks = uart_frame_ticks(cpu);
    if (!machine->board_capture) {
        trace_io(machine, 'T', address, machine->tx_byte);
    }
}

static void write_chp_key(struct em8051 *cpu, uint8_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    const uint8_t value = cpu->mSFR[address - 0x80];
    if (value == 0x87) {
        machine->chp_sequence = 1;
    } else if (value == 0x59 && machine->chp_sequence == 1) {
        machine->chp_sequence = 2;
    } else {
        machine->chp_sequence = 0;
    }
}

static void write_chip_control(struct em8051 *cpu, uint8_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    if (machine->chp_sequence == 2) {
        machine->chp_value = cpu->mSFR[address - 0x80] & 0x13;
    }
    cpu->mSFR[address - 0x80] = machine->chp_value;
}

static void write_power_control(struct em8051 *cpu, uint8_t address)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    // The current image contains APROM only. Timer 0's ISP wake-up uses LDROM.
    machine->isp_waiting = (cpu->mSFR[address - 0x80] & 1) && (machine->chp_value & 3) == 3;
}

static void clock_uart(struct pe5400 *machine)
{
    struct em8051 *cpu = &machine->cpu;
    if (uart_clock_running(cpu)) {
        if (machine->tx_ticks && --machine->tx_ticks == 0) {
            const unsigned int next = (machine->tx_write + 1) % UART_CAPACITY;
            if (next == machine->tx_read) {
                ++machine->uart_overruns;
            } else {
                machine->tx_queue[machine->tx_write] = machine->tx_byte;
                machine->tx_write = next;
            }
            cpu->mSFR[REG_SCON] |= 0x02;
        }
        if (machine->rx_ticks && --machine->rx_ticks == 0) {
            if ((cpu->mSFR[REG_SCON] & 0x11) == 0x10) {
                machine->rx_latch = machine->rx_byte;
                cpu->mSFR[REG_SCON] |= 0x01;
                if (!machine->board_capture) {
                    trace_io(machine, 'R', 0x99, machine->rx_byte);
                }
            } else {
                ++machine->uart_overruns;
            }
        }
    }
    cpu->serial_interrupt_trigger = (cpu->mSFR[REG_SCON] & 3) != 0;
}

static void capture_exception(struct em8051 *cpu, int code)
{
    struct pe5400 *machine = (struct pe5400 *)cpu;
    // The upstream register-preservation hooks are checks on firmware conventions.
    if (code == EXCEPTION_ILLEGAL_OPCODE || code == EXCEPTION_STACK) {
        machine->core_error = 1;
        machine->exception_code = code;
    }
}

PE_API void pe_reset(struct pe5400 *machine)
{
    memset(machine->xdata + FRAM_SIZE, 0, sizeof(machine->xdata) - FRAM_SIZE);
    memset(machine->upper, 0, sizeof(machine->upper));
    memset(machine->cpu.mLowerData, 0, sizeof(machine->cpu.mLowerData));
    memset(machine->aux, 0, sizeof(machine->aux));
    memset(machine->hits, 0, sizeof(machine->hits));
    memset(machine->xreads, 0, sizeof(machine->xreads));
    memset(machine->xwrites, 0, sizeof(machine->xwrites));
    memset(machine->port_levels, 0xff, sizeof(machine->port_levels));
    memset(machine->keypad_columns, 0, sizeof(machine->keypad_columns));
    machine->cycles = machine->instructions = 0;
    machine->io_count = machine->io_next = 0;
    machine->board_capture = false;
    machine->tx_read = machine->tx_write = 0;
    machine->tx_ticks = machine->rx_ticks = 0;
    machine->rx_latch = 0;
    machine->uart_overruns = 0;
    machine->core_error = machine->exception_code = 0;
    machine->chp_value = machine->chp_sequence = 0;
    machine->isp_waiting = false;
    machine->p1_latch = 0xff;
    pe_board_reset(&machine->board);
    reset(&machine->cpu, false);
    machine->cpu.mSFR[REG_PCON] = 0x10;
    machine->cpu.mSFR[AUXR - 0x80] = 0x06;
    machine->cpu.mInterruptActive = 0;
    machine->cpu.serial_out_remaining_bits = 0;
    machine->cpu.serial_interrupt_trigger = false;
}

PE_API struct pe5400 *pe_create(const uint8_t *image, int size)
{
    if (!image || size <= 0 || size > ADDRESS_SPACE) {
        return NULL;
    }
    struct pe5400 *machine = calloc(1, sizeof(*machine));
    if (!machine) {
        return NULL;
    }
    memset(machine->code, 0xff, sizeof(machine->code));
    memcpy(machine->code, image, size);
    machine->image_size = (unsigned int)size;
    machine->board.adc.sample = 16000;
    struct em8051 *cpu = &machine->cpu;
    cpu->mCodeMem = machine->code;
    cpu->mCodeMemMaxIdx = 0xffff;
    cpu->mUpperData = machine->upper;
    cpu->xread = read_xdata;
    cpu->xwrite = write_xdata;
    cpu->except = capture_exception;
    for (int address = 0x80; address <= 0xb0; address += 0x10) {
        cpu->sfrread[address - 0x80] = read_port;
        cpu->sfrwrite[address - 0x80] = write_port;
    }
    cpu->sfrread[REG_SBUF] = read_sbuf;
    cpu->sfrwrite[REG_SBUF] = write_sbuf;
    cpu->sfrwrite[REG_PCON] = write_power_control;
    cpu->sfrwrite[CHPENR - 0x80] = write_chp_key;
    cpu->sfrwrite[CHPCON - 0x80] = write_chip_control;
    pe_reset(machine);
    return machine;
}

PE_API void pe_destroy(struct pe5400 *machine)
{
    free(machine);
}

PE_API int pe_run(struct pe5400 *machine, int cycles)
{
    struct em8051 *cpu = &machine->cpu;
    for (int cycle = 0; cycle < cycles && !machine->core_error && !machine->isp_waiting; ++cycle) {
        ++machine->cycles;
        machine->executed_pc = cpu->mPC;
        clock_uart(machine);
        if (tick(cpu)) {
            ++machine->instructions;
            ++machine->hits[machine->executed_pc];
            if (machine->executed_pc >= machine->image_size) {
                machine->core_error = 1;
                machine->exception_code = -1;
            }
        }
    }
    return machine->core_error;
}

PE_API int pe_rx(struct pe5400 *machine, int value)
{
    if (machine->rx_ticks || !uart_clock_running(&machine->cpu)
        || !(machine->cpu.mSFR[REG_SCON] & 0x10) || value < 0 || value > 255) {
        return 0;
    }
    machine->rx_byte = (uint8_t)value;
    machine->rx_ticks = uart_frame_ticks(&machine->cpu);
    return 1;
}

PE_API int pe_tx(struct pe5400 *machine)
{
    if (machine->tx_read == machine->tx_write) {
        return -1;
    }
    const int value = machine->tx_queue[machine->tx_read];
    machine->tx_read = (machine->tx_read + 1) % UART_CAPACITY;
    return value;
}

PE_API int pe_pc(struct pe5400 *machine) { return machine->cpu.mPC; }
PE_API int pe_error_pc(struct pe5400 *machine) { return machine->executed_pc; }
PE_API int pe_exception(struct pe5400 *machine) { return machine->exception_code; }
PE_API uint64_t pe_cycles(struct pe5400 *machine) { return machine->cycles; }
PE_API uint64_t pe_instructions(struct pe5400 *machine) { return machine->instructions; }
PE_API unsigned int pe_overruns(struct pe5400 *machine) { return machine->uart_overruns; }
PE_API uint64_t pe_hits(struct pe5400 *machine, int addr) { return machine->hits[(uint16_t)addr]; }
PE_API int pe_sfr(struct pe5400 *machine, int addr) { return machine->cpu.mSFR[addr & 0x7f]; }
PE_API int pe_xdata(struct pe5400 *machine, int addr) { return machine->xdata[(uint16_t)addr]; }

PE_API int pe_copy_fram(const struct pe5400 *machine, uint8_t *bytes, int size)
{
    if (!bytes || size != FRAM_SIZE) {
        return 0;
    }
    memcpy(bytes, machine->xdata, FRAM_SIZE);
    return 1;
}

PE_API int pe_load_fram(struct pe5400 *machine, const uint8_t *bytes, int size)
{
    if (!bytes || size != FRAM_SIZE) {
        return 0;
    }
    memcpy(machine->xdata, bytes, FRAM_SIZE);
    return 1;
}

PE_API int pe_port(struct pe5400 *machine, int port, int levels)
{
    if (port < 0 || port > 3 || levels < 0 || levels > 255) {
        return 0;
    }
    machine->port_levels[port] = (uint8_t)levels;
    return 1;
}

PE_API int pe_key(struct pe5400 *machine, int row, int column, int pressed)
{
    if (row < 0 || row > 3 || column < 4 || column > 7) {
        return 0;
    }
    const uint8_t mask = (uint8_t)(1u << column);
    if (pressed) {
        machine->keypad_columns[row] |= mask;
    } else {
        machine->keypad_columns[row] &= (uint8_t)~mask;
    }
    return 1;
}

PE_API int pe_board_profile(struct pe5400 *machine, int profile)
{
    if (profile < 0 || profile > 3) {
        return 0;
    }
    machine->board.profile = profile;
    pe_board_reset(&machine->board);
    return 1;
}

PE_API int pe_adc_sample(struct pe5400 *machine, int sample)
{
    if (sample < 0 || sample > UINT16_MAX) {
        return 0;
    }
    machine->board.adc.sample = (uint16_t)sample;
    return 1;
}

PE_API int pe_board_fault(struct pe5400 *machine, int faults)
{
    if (faults < 0 || faults > 15) {
        return 0;
    }
    machine->board.faults = faults;
    return 1;
}

PE_API int pe_board_value(struct pe5400 *machine, int field)
{
    return pe_board_status(&machine->board, field);
}

PE_API void pe_capture_board(struct pe5400 *machine)
{
    machine->io_count = machine->io_next = 0;
    machine->board_capture = true;
    machine->capture_adc = 0xff;
    machine->capture_home = pe_motion_inputs(&machine->board, 0xff) & 0x0e;
    trace_adc_pins(machine, machine->p1_latch &
        pe_adc_levels(&machine->board, machine->cycles, machine->port_levels[1]));
    trace_io(machine, 'M', 0x8000, machine->xdata[0x8000]);
    trace_io(machine, 'M', 0x8002, machine->xdata[0x8002] & 0xf0);
    trace_io(machine, 'H', 0x8001, machine->capture_home);
}

PE_API int pe_finish_board_capture(struct pe5400 *machine)
{
    machine->board_capture = false;
    return (int)machine->io_count;
}

PE_API int pe_export(struct pe5400 *machine, const char *path, int kind)
{
    if (kind < 0 || kind > 2) {
        return 0;
    }
    FILE *out = fopen(path, "wb");
    if (!out) {
        return 0;
    }
    if (kind == 0) {
        for (unsigned int addr = 0; addr < ADDRESS_SPACE; ++addr) {
            if (machine->hits[addr]) {
                fprintf(out, "%04X\n", addr);
            }
        }
    } else if (kind == 1) {
        fputs("address,reads,writes,last_value\n", out);
        for (unsigned int addr = 0; addr < ADDRESS_SPACE; ++addr) {
            if (machine->xreads[addr] || machine->xwrites[addr]) {
                fprintf(out, "%04X,%llu,%llu,%02X\n", addr,
                    (unsigned long long)machine->xreads[addr], (unsigned long long)machine->xwrites[addr],
                    machine->xdata[addr]);
            }
        }
    } else {
        fputs("cycle,kind,pc,address,value\n", out);
        const unsigned int first = (machine->io_next + IO_CAPACITY - machine->io_count) % IO_CAPACITY;
        for (unsigned int index = 0; index < machine->io_count; ++index) {
            const struct io_event *event = &machine->io[(first + index) % IO_CAPACITY];
            fprintf(out, "%llu,%c,%04X,%02X,%02X\n", (unsigned long long)event->cycle,
                event->kind, event->pc, event->address, event->value);
        }
    }
    const int write_error = ferror(out);
    return fclose(out) == 0 && !write_error;
}
