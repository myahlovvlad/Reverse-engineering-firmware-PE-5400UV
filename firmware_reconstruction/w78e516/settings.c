#include "settings.h"
#include "board.h"

bool pe_read_original_settings(struct pe_original_settings *settings)
{
    static const __code char modes[] = "TACF";
    uint8_t mode, mode_marker, wavelength_marker;
    // 3459h хранит индекс режима. Маркеры 55h подтверждают режим и сохранённое положение.
    if (!settings ||
        !pe_fram_read(0x3459, &mode) || mode >= 4 ||
        !pe_fram_read(0x345e, &mode_marker) || mode_marker != 0x55 ||
        !pe_fram_read(0x5352, &wavelength_marker) || wavelength_marker != 0x55) {
        return false;
    }
    // Сохраняем исходный порядок байтов, чтобы режим диагностики мог передать запись без округления.
    for (uint8_t index = 0; index < sizeof(settings->wavelength_be); ++index) {
        pe_fram_read(0x534e + index, &settings->wavelength_be[index]);
    }
    settings->mode = modes[mode];
    return true;
}
