#ifndef PE5400_W78_SETTINGS_H
#define PE5400_W78_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

// Подтверждённые поля F-RAM оригинальной прошивки 3.17.0.
struct pe_original_settings {
    char mode;
    uint8_t wavelength_be[4]; // Длина волны в нм, binary32 старшим байтом вперёд.
};

bool pe_read_original_settings(struct pe_original_settings *settings);

#endif
