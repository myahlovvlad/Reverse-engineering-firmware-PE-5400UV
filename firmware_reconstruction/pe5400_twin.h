#ifndef PE5400_TWIN_H
#define PE5400_TWIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { PE5400_GAIN_COUNT = 8, PE5400_COMMAND_MAX = 29, PE5400_REPLY_MAX = 384 };
enum { PE5400_ADC_FAULT = 1, PE5400_FILTER_FAULT = 2, PE5400_WAVELENGTH_FAULT = 8 };

// Состояние настольной модели. Длины волн хранятся в десятых долях нанометра.
struct pe5400_twin {
    bool connected;
    bool tungsten;
    bool deuterium;
    bool has_blank;
    unsigned int wavelength_tenths;
    unsigned int lamp_transition_tenths;
    unsigned int selected_lamp;
    unsigned int gain;
    unsigned int filter;
    unsigned int sample_cell;
    unsigned int slit;
    unsigned int blank_gain;
    unsigned int fault_mask;
    uint16_t adc;
    uint16_t blank; // Отсчёт раствора сравнения для blank_gain.
    uint16_t dark[PE5400_GAIN_COUNT]; // Темновые отсчёты для усилений 1–8.
};

void pe5400_twin_init(struct pe5400_twin *device);
bool pe5400_twin_set_adc(struct pe5400_twin *device, unsigned int count);
void pe5400_twin_record_dark(struct pe5400_twin *device);
bool pe5400_twin_reference(struct pe5400_twin *device);
bool pe5400_twin_wavelength(struct pe5400_twin *device, unsigned int tenths);
bool pe5400_twin_measure(const struct pe5400_twin *device, double *transmittance_percent, double *absorbance);
// Возвращает число байтов UART-ответа. Завершающий нуль в длину не входит.
size_t pe5400_twin_command(struct pe5400_twin *device, const char *line, char reply[PE5400_REPLY_MAX]);

#endif
