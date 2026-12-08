#ifndef PE5400_PANEL_H
#define PE5400_PANEL_H

#include <stddef.h>

#ifdef _WIN32
#define PANEL_API __declspec(dllexport)
#else
#define PANEL_API
#endif

enum pe_mode { MODE_T, MODE_A, MODE_C, MODE_F };
enum pe_key { KEY_MODE, KEY_MENU, KEY_WAVE, KEY_ZERO, KEY_PRINT, KEY_ENTER, KEY_CANCEL,
              KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
enum pe_screen { LIVE, WAVELENGTH, SERVICE, C_MENU, STANDARD_COUNT, STANDARD, C_LOAD, C_DELETE,
                 C_CONFIRM, CURVE, F_MENU, COEFFICIENT, RESULTS, RESULTS_MENU };
enum pe_status { READY, ZEROED, DARK_RECORDED, REFERENCE_REQUIRED, ARGUMENT_ERROR, CURVE_ERROR,
                 NO_CURVE, MEMORY_FULL, SAVED, DELETED, WRONG_WAVELENGTH, INVALID_MEASUREMENT,
                 RESULT_ADDED, EXPORT_RESULTS, DEVICE_ERROR };

struct pe_panel;

// Снимок состояния для интерфейса. Поле valid определяет, можно ли показывать результат.
struct pe_panel_view {
    int mode, screen, menu_index, status, wavelength_tenths, adc, valid;
    int standard_index, standard_count, curve_count, selected_curve, active_curve, result_count;
    double value, absorbance, transmittance, edit, slope, intercept, correlation;
};

struct pe_panel_record {
    int mode, wavelength_tenths;
    double value;
};

struct pe_panel_point { double absorbance, concentration; };

PANEL_API struct pe_panel *pe_panel_create(void);
PANEL_API void pe_panel_destroy(struct pe_panel *panel);
PANEL_API int pe_panel_press(struct pe_panel *panel, int key);
PANEL_API int pe_panel_mode(struct pe_panel *panel, int mode);
PANEL_API int pe_panel_adc(struct pe_panel *panel, int count);
PANEL_API int pe_panel_number(struct pe_panel *panel, double number);
PANEL_API void pe_panel_get_view(const struct pe_panel *panel, struct pe_panel_view *view);
PANEL_API int pe_panel_result(const struct pe_panel *panel, int index, struct pe_panel_record *record);
PANEL_API int pe_panel_curve(const struct pe_panel *panel, int slot, struct pe_panel_point *points, int capacity);
PANEL_API size_t pe_panel_command(struct pe_panel *panel, const char *line, char *reply, size_t capacity);
// Забирает ожидающую строку измерения один раз. При недостаточном буфере оставляет её в панели.
PANEL_API size_t pe_panel_take_uart(struct pe_panel *panel, char *output, size_t capacity);
PANEL_API size_t pe_panel_export(const struct pe_panel *panel, char *text, size_t capacity);
PANEL_API int pe_panel_restore(struct pe_panel *panel, const char *text);

#endif
