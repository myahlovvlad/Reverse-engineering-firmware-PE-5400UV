#include "pe5400_panel.h"
#include "pe5400_twin.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CURVE_SLOTS = 50, MAX_STANDARDS = 9, MAX_RESULTS = 100 };
// Версия текстового файла настроек настольного двойника.
static const char settings_header[] = "PE5400-PANEL-1\n";

struct calibration {
    unsigned int wavelength;
    int count;
    struct pe_panel_point points[MAX_STANDARDS];
    double slope, intercept, correlation;
};

struct settings {
    struct calibration curves[CURVE_SLOTS];
    double manual_slope, manual_intercept;
    int active_curve;
};

// Здесь хранятся состояние экрана, текущие измерения и настройки панели.
struct pe_panel {
    struct pe5400_twin device;
    struct settings settings;
    struct calibration draft;
    struct pe_panel_record results[MAX_RESULTS];
    int result_count;
    int selected_curve;
    int expected_standards;
    int mode, screen, status, choice, coefficient, edit_step;
    double edit;
    char uart[128];
};

static void screen(struct pe_panel *panel, int value)
{
    panel->screen = value;
    panel->choice = 0;
}

static void mode_screen(struct pe_panel *panel)
{
    screen(panel, panel->mode == MODE_C ? C_MENU : panel->mode == MODE_F ? F_MENU : LIVE);
}

struct pe_panel *pe_panel_create(void)
{
    struct pe_panel *panel = calloc(1, sizeof(*panel));
    if (panel) {
        pe5400_twin_init(&panel->device);
        panel->mode = MODE_A;
        panel->settings.manual_slope = 1;
        panel->settings.active_curve = panel->selected_curve = -1;
    }
    return panel;
}

void pe_panel_destroy(struct pe_panel *panel) { free(panel); }

int pe_panel_mode(struct pe_panel *panel, int mode)
{
    if (mode < MODE_T || mode > MODE_F) {
        return 0;
    }
    panel->mode = mode;
    panel->status = READY;
    mode_screen(panel);
    return 1;
}

int pe_panel_adc(struct pe_panel *panel, int count)
{
    return count >= 0 && pe5400_twin_set_adc(&panel->device, (unsigned int)count);
}

static bool optical_values(const struct pe_panel *panel, struct pe_panel_view *view)
{
    if (!pe5400_twin_measure(&panel->device, &view->transmittance, &view->absorbance)) {
        return false;
    }
    switch (panel->mode) {
    case MODE_T: view->value = view->transmittance; return true;
    case MODE_A: view->value = view->absorbance; return true;
    case MODE_F:
        view->value = panel->settings.manual_slope * view->absorbance + panel->settings.manual_intercept;
        return isfinite(view->value);
    case MODE_C: {
        const int slot = panel->settings.active_curve;
        if (slot < 0 || panel->settings.curves[slot].wavelength != panel->device.wavelength_tenths) {
            return false;
        }
        const struct calibration *curve = &panel->settings.curves[slot];
        view->value = curve->slope * view->absorbance + curve->intercept;
        return isfinite(view->value);
    }
    default: return false;
    }
}

void pe_panel_get_view(const struct pe_panel *panel, struct pe_panel_view *view)
{
    *view = (struct pe_panel_view){
        .mode = panel->mode, .screen = panel->screen,
        .menu_index = panel->screen == COEFFICIENT ? panel->coefficient : panel->choice,
        .status = panel->status, .wavelength_tenths = (int)panel->device.wavelength_tenths,
        .adc = panel->device.adc, .edit = panel->edit, .standard_index = panel->draft.count,
        .standard_count = panel->expected_standards, .selected_curve = panel->selected_curve,
        .active_curve = panel->settings.active_curve, .result_count = panel->result_count,
        .slope = panel->settings.manual_slope, .intercept = panel->settings.manual_intercept
    };
    for (int i = 0; i < CURVE_SLOTS; ++i) {
        view->curve_count += panel->settings.curves[i].count != 0;
    }
    if (panel->mode == MODE_C && panel->settings.active_curve >= 0) {
        const struct calibration *curve = &panel->settings.curves[panel->settings.active_curve];
        view->slope = curve->slope;
        view->intercept = curve->intercept;
        view->correlation = curve->correlation;
        if (view->status == READY && curve->wavelength != panel->device.wavelength_tenths) {
            view->status = WRONG_WAVELENGTH;
        }
    }
    view->valid = optical_values(panel, view);
}

static bool fit(struct calibration *curve)
{
    // Подбираем коэффициенты уравнения C = K × A + B по введённым стандартам.
    double mean_x = 0, mean_y = 0;
    for (int i = 0; i < curve->count; ++i) {
        mean_x += curve->points[i].absorbance;
        mean_y += curve->points[i].concentration;
        for (int j = 0; j < i; ++j) {
            if (fabs(curve->points[i].absorbance - curve->points[j].absorbance) <= 1e-12) {
                return false;
            }
        }
    }
    mean_x /= curve->count;
    mean_y /= curve->count;
    double xx = 0, yy = 0, xy = 0;
    for (int i = 0; i < curve->count; ++i) {
        const double x = curve->points[i].absorbance - mean_x;
        const double y = curve->points[i].concentration - mean_y;
        xx += x * x;
        yy += y * y;
        xy += x * y;
    }
    if (xx <= 1e-20 || yy <= 1e-20) {
        return false;
    }
    curve->slope = xy / xx;
    curve->intercept = mean_y - curve->slope * mean_x;
    curve->correlation = fmax(-1, fmin(1, xy / (sqrt(xx) * sqrt(yy))));
    return isfinite(curve->slope) && isfinite(curve->intercept) && isfinite(curve->correlation);
}

static int next_curve(const struct pe_panel *panel, int slot, int delta)
{
    for (int i = 0; i < CURVE_SLOTS; ++i) {
        slot = (slot + delta + CURVE_SLOTS) % CURVE_SLOTS;
        if (panel->settings.curves[slot].count) {
            return slot;
        }
    }
    return -1;
}

static void record_standard(struct pe_panel *panel)
{
    double transmittance, absorbance;
    if (!pe5400_twin_measure(&panel->device, &transmittance, &absorbance)) {
        panel->status = REFERENCE_REQUIRED;
        return;
    }
    panel->draft.points[panel->draft.count++] = (struct pe_panel_point){absorbance, panel->edit};
    if (panel->draft.count < panel->expected_standards) {
        panel->edit = 0;
        return;
    }
    if (!fit(&panel->draft)) {
        screen(panel, C_MENU);
        panel->status = CURVE_ERROR;
        return;
    }
    for (int i = 0; i < CURVE_SLOTS; ++i) {
        if (!panel->settings.curves[i].count) {
            panel->settings.curves[i] = panel->draft;
            panel->settings.active_curve = panel->selected_curve = i;
            screen(panel, CURVE);
            panel->status = SAVED;
            return;
        }
    }
    screen(panel, C_MENU);
    panel->status = MEMORY_FULL;
}

static void format_concentration_field(char output[16], double value)
{
    const double magnitude = fabs(value);
    int precision = 0;
    if (magnitude < 10) {
        precision = 3;
    } else if (magnitude < 100) {
        precision = 2;
    } else if (magnitude < 1000) {
        precision = 1;
    }
    if (magnitude >= 100000) {
        snprintf(output, 16, "%.4g", value);
    } else {
        snprintf(output, 16, "%.*f", precision, value);
    }
}

static void measurement_uart(struct pe_panel *panel, const struct pe_panel_view *view)
{
    // Режимы T и A используют строку фотометрии. В режимах C и F добавляются K, B и C.
    const double wavelength = panel->device.wavelength_tenths / 10.0;
    const double t = view->transmittance;
    const int t_precision = t < 1 ? 3 : (t < 10 ? 2 : 1);
    if (panel->mode == MODE_T || panel->mode == MODE_A) {
        snprintf(panel->uart, sizeof(panel->uart), "WL=%6.1f    T=%6.*f    A=%6.3f\r\n",
                 wavelength, t_precision, t, view->absorbance);
        return;
    }
    double slope = panel->settings.manual_slope;
    double intercept = panel->settings.manual_intercept;
    if (panel->mode == MODE_C) {
        const struct calibration *curve = &panel->settings.curves[panel->settings.active_curve];
        slope = curve->slope;
        intercept = curve->intercept;
    }
    char k[16], b[16], c[16];
    format_concentration_field(k, slope);
    format_concentration_field(b, intercept);
    format_concentration_field(c, view->value);
    snprintf(panel->uart, sizeof(panel->uart), "WL=%6.1f    T=%6.*f    A= %6.3f    K=%6s    B=%6s    C=%6s\r\n",
             wavelength, t_precision, t, view->absorbance, k, b, c);
}

static void append_result(struct pe_panel *panel)
{
    // Строка UART появляется только после успешной записи измерения.
    struct pe_panel_view view = {0};
    if (!optical_values(panel, &view)) {
        panel->status = INVALID_MEASUREMENT;
    } else if (panel->result_count == MAX_RESULTS) {
        panel->status = MEMORY_FULL;
    } else {
        panel->results[panel->result_count++] = (struct pe_panel_record){
            panel->mode, (int)panel->device.wavelength_tenths, view.value
        };
        panel->status = RESULT_ADDED;
        measurement_uart(panel, &view);
    }
}

static void accept(struct pe_panel *panel)
{
    // Назначение «Ввод» зависит от текущего экрана.
    switch (panel->screen) {
    case LIVE: screen(panel, RESULTS); break;
    case RESULTS: append_result(panel); break;
    case RESULTS_MENU:
        if (panel->choice == 0) {
            panel->status = EXPORT_RESULTS;
        } else if (panel->choice == 1 && panel->result_count) {
            --panel->result_count;
            panel->status = DELETED;
        } else if (panel->choice == 2) {
            panel->result_count = 0;
            panel->status = DELETED;
        }
        screen(panel, RESULTS);
        break;
    case SERVICE:
        if (panel->choice == 0) {
            pe5400_twin_record_dark(&panel->device);
            panel->status = DARK_RECORDED;
        } else if (panel->choice == 1) {
            panel->device.tungsten = !panel->device.tungsten;
            panel->device.has_blank = false;
        } else {
            panel->device.deuterium = !panel->device.deuterium;
            panel->device.has_blank = false;
        }
        screen(panel, LIVE);
        break;
    case WAVELENGTH:
        if (pe5400_twin_wavelength(&panel->device, (unsigned int)lround(panel->edit * 10))) {
            mode_screen(panel);
        } else {
            panel->status = DEVICE_ERROR;
        }
        break;
    case C_MENU:
        if (panel->choice == 0) {
            panel->edit = 2;
            screen(panel, STANDARD_COUNT);
        } else {
            const int destination = panel->choice == 1 ? C_LOAD : C_DELETE;
            panel->selected_curve = next_curve(panel, -1, 1);
            if (panel->selected_curve >= 0) {
                screen(panel, destination);
            } else {
                panel->status = NO_CURVE;
            }
        }
        break;
    case STANDARD_COUNT:
        panel->expected_standards = (int)panel->edit;
        panel->edit = 0;
        panel->edit_step = 0;
        panel->draft = (struct calibration){.wavelength = panel->device.wavelength_tenths};
        screen(panel, STANDARD);
        break;
    case STANDARD: record_standard(panel); break;
    case C_LOAD: panel->settings.active_curve = panel->selected_curve; screen(panel, CURVE); break;
    case C_DELETE: screen(panel, C_CONFIRM); break;
    case C_CONFIRM:
        panel->settings.curves[panel->selected_curve].count = 0;
        if (panel->settings.active_curve == panel->selected_curve) {
            panel->settings.active_curve = -1;
        }
        panel->selected_curve = next_curve(panel, panel->selected_curve, 1);
        screen(panel, panel->selected_curve < 0 ? C_MENU : C_DELETE);
        panel->status = DELETED;
        break;
    case CURVE: screen(panel, RESULTS); break;
    case F_MENU:
        if (panel->choice < 2) {
            panel->coefficient = panel->choice;
            panel->edit = panel->choice == 0 ? panel->settings.manual_slope : panel->settings.manual_intercept;
            panel->edit_step = 0;
            screen(panel, COEFFICIENT);
        } else {
            screen(panel, LIVE);
        }
        break;
    case COEFFICIENT:
        if (panel->coefficient == 0) {
            panel->settings.manual_slope = panel->edit;
        } else {
            panel->settings.manual_intercept = panel->edit;
        }
        screen(panel, F_MENU);
        panel->choice = panel->coefficient;
        panel->status = SAVED;
        break;
    }
}

int pe_panel_number(struct pe_panel *panel, double number)
{
    if (!isfinite(number)) {
        return 0;
    }
    switch (panel->screen) {
    case WAVELENGTH: if (number < 190 || number > 1000) return 0; break;
    case STANDARD_COUNT: if (number < 2 || number > MAX_STANDARDS || floor(number) != number) return 0; break;
    case STANDARD: if (number < 0 || number > 999999) return 0; break;
    case COEFFICIENT: if (fabs(number) > 999999) return 0; break;
    default: return 0;
    }
    panel->edit = number;
    return 1;
}

static void navigate(struct pe_panel *panel, int delta)
{
    static const double steps[] = {0.1, 1, 10, 100};
    switch (panel->screen) {
    case C_MENU: case F_MENU: case SERVICE: panel->choice = (panel->choice + delta + 3) % 3; break;
    case RESULTS_MENU: panel->choice = (panel->choice + delta + 3) % 3; break;
    case C_LOAD: case C_DELETE: panel->selected_curve = next_curve(panel, panel->selected_curve, delta); break;
    case STANDARD_COUNT:
        pe_panel_number(panel, panel->edit + delta);
        break;
    case WAVELENGTH: case STANDARD: case COEFFICIENT:
        pe_panel_number(panel, panel->edit + delta * steps[panel->edit_step]);
        break;
    }
}

int pe_panel_press(struct pe_panel *panel, int key)
{
    panel->status = READY;
    switch (key) {
    case KEY_MODE: return pe_panel_mode(panel, (panel->mode + 1) % 4);
    case KEY_MENU: screen(panel, panel->mode <= MODE_A ? SERVICE : panel->mode == MODE_C ? C_MENU : F_MENU); break;
    case KEY_WAVE:
        panel->edit = panel->device.wavelength_tenths / 10.0;
        panel->edit_step = 0;
        screen(panel, WAVELENGTH);
        break;
    case KEY_ZERO:
        if (panel->device.adc <= panel->device.dark[panel->device.gain - 1]
                || !pe5400_twin_reference(&panel->device)) {
            panel->status = REFERENCE_REQUIRED;
        } else {
            panel->status = ZEROED;
        }
        break;
    case KEY_PRINT:
        if (panel->screen == RESULTS) {
            screen(panel, RESULTS_MENU);
        } else {
            panel->status = EXPORT_RESULTS;
        }
        break;
    case KEY_ENTER: accept(panel); break;
    case KEY_CANCEL:
        if (panel->screen == RESULTS) screen(panel, LIVE);
        else if (panel->screen == RESULTS_MENU) screen(panel, RESULTS);
        else if (panel->screen == C_CONFIRM) screen(panel, C_DELETE);
        else if (panel->screen == COEFFICIENT) {
            screen(panel, F_MENU);
            panel->choice = panel->coefficient;
        }
        else mode_screen(panel);
        break;
    case KEY_UP: navigate(panel, panel->screen == WAVELENGTH || panel->screen == STANDARD_COUNT
                    || panel->screen == STANDARD || panel->screen == COEFFICIENT ? 1 : -1); break;
    case KEY_DOWN: navigate(panel, panel->screen == WAVELENGTH || panel->screen == STANDARD_COUNT
                    || panel->screen == STANDARD || panel->screen == COEFFICIENT ? -1 : 1); break;
    case KEY_LEFT: panel->edit_step = (panel->edit_step + 1) % 4; break;
    case KEY_RIGHT: panel->edit_step = (panel->edit_step + 3) % 4; break;
    default: return 0;
    }
    return 1;
}

int pe_panel_result(const struct pe_panel *panel, int index, struct pe_panel_record *record)
{
    if (index < 0 || index >= panel->result_count) {
        return 0;
    }
    *record = panel->results[index];
    return 1;
}

int pe_panel_curve(const struct pe_panel *panel, int slot, struct pe_panel_point *points, int capacity)
{
    if (slot < 0 || slot >= CURVE_SLOTS || capacity < panel->settings.curves[slot].count) {
        return 0;
    }
    const struct calibration *curve = &panel->settings.curves[slot];
    memcpy(points, curve->points, (size_t)curve->count * sizeof(*points));
    return curve->count;
}

size_t pe_panel_command(struct pe_panel *panel, const char *line, char *reply, size_t capacity)
{
    if (capacity < PE5400_REPLY_MAX) {
        return 0;
    }
    return pe5400_twin_command(&panel->device, line, reply);
}

size_t pe_panel_take_uart(struct pe_panel *panel, char *output, size_t capacity)
{
    const size_t size = strlen(panel->uart);
    if (capacity < size || !size) {
        return 0;
    }
    memcpy(output, panel->uart, size);
    panel->uart[0] = '\0';
    return size;
}

static bool write_values(char **output, size_t *remaining, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    const int count = vsnprintf(*output, *remaining, format, arguments);
    va_end(arguments);
    if (count < 0 || (size_t)count >= *remaining) {
        return false;
    }
    *output += count;
    *remaining -= (size_t)count;
    return true;
}

size_t pe_panel_export(const struct pe_panel *panel, char *text, size_t capacity)
{
    char *cursor = text;
    size_t remaining = capacity;
    const struct pe5400_twin *device = &panel->device;
    if (!write_values(&cursor, &remaining, "%s%d %u %u %u %d %d %d %.17g %.17g\n",
            settings_header, panel->mode, device->wavelength_tenths, device->gain, device->filter,
            device->tungsten, device->deuterium, panel->settings.active_curve,
            panel->settings.manual_slope, panel->settings.manual_intercept)) {
        return 0;
    }
    for (int i = 0; i < CURVE_SLOTS; ++i) {
        const struct calibration *curve = &panel->settings.curves[i];
        if (!curve->count) continue;
        if (!write_values(&cursor, &remaining, "%d %u %d", i, curve->wavelength, curve->count)) return 0;
        for (int j = 0; j < curve->count; ++j) {
            if (!write_values(&cursor, &remaining, " %.17g %.17g", curve->points[j].absorbance,
                    curve->points[j].concentration)) return 0;
        }
        if (!write_values(&cursor, &remaining, "\n")) return 0;
    }
    return (size_t)(cursor - text);
}

static bool restore_curve(struct settings *settings, const char **input)
{
    const char *cursor = *input;
    int slot, count, consumed;
    unsigned int wavelength;
    if (sscanf(cursor, "%3d %5u %2d%n", &slot, &wavelength, &count, &consumed) != 3
            || slot < 0 || slot >= CURVE_SLOTS || settings->curves[slot].count
            || wavelength < 1900 || wavelength > 10000 || count < 2 || count > MAX_STANDARDS) {
        return false;
    }
    struct calibration *curve = &settings->curves[slot];
    curve->count = count;
    curve->wavelength = wavelength;
    cursor += consumed;
    for (int index = 0; index < count; ++index) {
        struct pe_panel_point *point = &curve->points[index];
        if (*cursor != ' ' || sscanf(cursor, " %40lf %40lf%n", &point->absorbance, &point->concentration, &consumed) != 2
                || !isfinite(point->absorbance) || !isfinite(point->concentration)
                || point->concentration < 0 || point->concentration > 999999) return false;
        cursor += consumed;
    }
    if (*cursor != '\n' || !fit(curve)) return false;
    *input = cursor + 1;
    return true;
}

int pe_panel_restore(struct pe_panel *panel, const char *text)
{
    const size_t header_length = sizeof(settings_header) - 1;
    if (strncmp(text, settings_header, header_length) != 0) return 0;
    const char *cursor = text + header_length;
    struct settings settings = {0};
    int mode, tungsten, deuterium, consumed;
    unsigned int wavelength, gain, filter;
    if (sscanf(cursor, "%2d %5u %2u %2u %2d %2d %3d %40lf %40lf%n", &mode,
            &wavelength, &gain, &filter, &tungsten, &deuterium, &settings.active_curve,
            &settings.manual_slope, &settings.manual_intercept, &consumed) != 9
            || mode < MODE_T || mode > MODE_F || wavelength < 1900 || wavelength > 10000
            || gain < 1 || gain > PE5400_GAIN_COUNT || filter > 8
            || tungsten < 0 || tungsten > 1 || deuterium < 0 || deuterium > 1
            || settings.active_curve < -1 || settings.active_curve >= CURVE_SLOTS
            || !isfinite(settings.manual_slope) || !isfinite(settings.manual_intercept)
            || fabs(settings.manual_slope) > 999999 || fabs(settings.manual_intercept) > 999999
            || cursor[consumed] != '\n') return 0;
    cursor += consumed + 1;
    while (*cursor) {
        if (!restore_curve(&settings, &cursor)) return 0;
    }
    if (settings.active_curve >= 0 && !settings.curves[settings.active_curve].count) return 0;
    panel->settings = settings;
    panel->selected_curve = settings.active_curve;
    panel->device.wavelength_tenths = wavelength;
    panel->device.gain = gain;
    panel->device.filter = filter;
    panel->device.tungsten = tungsten != 0;
    panel->device.deuterium = deuterium != 0;
    panel->device.has_blank = false;
    panel->result_count = 0;
    return pe_panel_mode(panel, mode);
}
