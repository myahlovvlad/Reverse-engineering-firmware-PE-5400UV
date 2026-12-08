#include "pe5400_twin.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Порядок идентификаторов соответствует списку команд, который возвращает help.
enum command {
    CONNECT, QUIT, REZERO, GETDARK, RESETDARK, GE, SWL, GETWL, SA, GA, SETLAMPWL,
    WUON, WUOFF, D2ON, D2OFF, GETTYPE, SETFILTER, SETLAMP, GETLAMPWL, GETSAMPLE,
    GETSLIP, GETD2, GETWU, GETSOFTVER, GETHARDVER, SWM, ADJUSTWL, UD, CAP, HELP, COMPANY,
    COMMAND_COUNT
};

static const char *const command_names[COMMAND_COUNT] = {
    "connect", "quit", "rezero", "getdark", "resetdark", "ge", "swl", "getwl", "sa", "ga",
    "setlampwl", "wuon", "wuoff", "d2on", "d2off", "gettype", "setfilter", "setlamp", "getlampwl",
    "getsample", "getslip", "getd2", "getwu", "getsoftver", "gethardver", "swm", "adjustwl",
    "ud", "cap", "help", "company"
};

// Эти строки идут в UART и участвуют в побайтовой проверке протокола.
static const char bad_argument[] = "Bad Argument\r\n>";
static const char error[] = "Error\r\n>";
static const char okay[] = "\r\n>";

void pe5400_twin_init(struct pe5400_twin *device)
{
    *device = (struct pe5400_twin){
        .tungsten = true, .deuterium = true, .wavelength_tenths = 5460,
        .gain = 8, .slit = 4, .adc = 16000
    };
    pe5400_twin_record_dark(device);
}

bool pe5400_twin_set_adc(struct pe5400_twin *device, unsigned int count)
{
    if (count > UINT16_MAX) {
        return false;
    }
    device->adc = (uint16_t)count;
    return true;
}

void pe5400_twin_record_dark(struct pe5400_twin *device)
{
    // В модели один тестовый отсчёт заполняет таблицу темновых отсчётов по усилениям.
    for (size_t index = 0; index < PE5400_GAIN_COUNT; ++index) {
        device->dark[index] = device->adc;
    }
    device->has_blank = false;
}

bool pe5400_twin_reference(struct pe5400_twin *device)
{
    if (device->fault_mask & PE5400_ADC_FAULT) {
        return false;
    }
    device->blank = device->adc;
    device->blank_gain = device->gain;
    device->has_blank = true;
    return true;
}

bool pe5400_twin_wavelength(struct pe5400_twin *device, unsigned int tenths)
{
    if (tenths < 1900 || tenths > 10000 || (device->fault_mask & PE5400_WAVELENGTH_FAULT)) {
        return false;
    }
    device->wavelength_tenths = tenths;
    device->has_blank = false;
    return true;
}

bool pe5400_twin_measure(const struct pe5400_twin *device, double *transmittance_percent, double *absorbance)
{
    if (!device->has_blank || device->blank_gain != device->gain || (device->fault_mask & PE5400_ADC_FAULT)) {
        return false;
    }
    // Считаем отношение сигналов после вычитания темнового отсчёта на том же усилении.
    const int dark = device->dark[device->gain - 1];
    const double reference = (double)device->blank - dark;
    const double intensity = (double)device->adc - dark;
    if (reference <= 0.0 || intensity <= 0.0) {
        return false;
    }
    const double transmittance = intensity / reference;
    *transmittance_percent = 100.0 * transmittance;
    *absorbance = -log10(transmittance);
    return true;
}

static enum command find_command(const char *line, size_t length)
{
    for (int index = 0; index < COMMAND_COUNT; ++index) {
        if (strlen(command_names[index]) == length && memcmp(line, command_names[index], length) == 0) {
            return (enum command)index;
        }
    }
    return COMMAND_COUNT;
}

static bool integer_arg(const char *argument, long min, long max, unsigned int *parsed)
{
    char *end;
    const long value = strtol(argument, &end, 10);
    if (end == argument || *end != '\0' || value < min || value > max) {
        return false;
    }
    *parsed = (unsigned int)value;
    return true;
}

static bool wavelength_arg(const char *argument, unsigned int *parsed)
{
    char *end;
    const double value = strtod(argument, &end);
    if (end == argument || *end != '\0' || !isfinite(value) || value < 190.0 || value > 1000.0) {
        return false;
    }
    *parsed = (unsigned int)(value * 10.0 + 0.5);
    return true;
}

static const char *dispatch(struct pe5400_twin *device, enum command command, const char *argument, char *body)
{
    unsigned int value;
    if (command == COMMAND_COUNT) {
        return "Invalid Command.\r\n>";
    }
    if (!device->connected && command != CONNECT && command != COMPANY && command != HELP) {
        return error;
    }
    switch (command) {
    case CONNECT:
        device->connected = true;
        return "ok.\r\n>";
    case QUIT:
        device->connected = false;
        return okay;
    case GETTYPE: return "PE-5400UV\r\n>";
    case GETSOFTVER: return "3.17.0\r\n>";
    case GETHARDVER: return "R0B\r\n>";
    case COMPANY: return "Ecros Group\r\n>";
    case HELP: {
        char *cursor = body;
        cursor += sprintf(cursor, "Command List:\r\n");
        for (int index = 0; index < COMMAND_COUNT; ++index) {
            cursor += sprintf(cursor, "%s   ", command_names[index]);
        }
        strcpy(cursor, "\r\n>");
        return body;
    }
    case GETWL:
        snprintf(body, PE5400_REPLY_MAX, "%6.1f\r\n>", device->wavelength_tenths / 10.0);
        return body;
    case SWL:
        if (!wavelength_arg(argument, &value)) {
            return bad_argument;
        }
        if (!pe5400_twin_wavelength(device, value)) {
            return error;
        }
        return okay;
    case SA:
        if (!integer_arg(argument, 1, PE5400_GAIN_COUNT, &value)) {
            return bad_argument;
        }
        device->gain = value;
        return okay;
    case GA:
        snprintf(body, PE5400_REPLY_MAX, "%u\r\n\r\n>", device->gain);
        return body;
    case GE:
        if (!integer_arg(argument, 1, PE5400_GAIN_COUNT, &value)) {
            return bad_argument;
        }
        if (device->fault_mask & PE5400_ADC_FAULT) {
            return error;
        }
        snprintf(body, PE5400_REPLY_MAX, "%u\r\n\r\n>", (unsigned int)device->adc);
        return body;
    case GETDARK: {
        char *cursor = body;
        for (size_t index = 0; index < PE5400_GAIN_COUNT; ++index) {
            cursor += sprintf(cursor, "%u\r\n", (unsigned int)device->dark[index]);
        }
        strcpy(cursor, okay);
        return body;
    }
    case RESETDARK:
        if (device->fault_mask & PE5400_ADC_FAULT) {
            return error;
        }
        pe5400_twin_record_dark(device);
        return okay;
    case REZERO:
        if (!pe5400_twin_reference(device)) {
            return error;
        }
        snprintf(body, PE5400_REPLY_MAX, "%u\r\n%u\r\n\r\n>", (unsigned int)device->blank, device->blank_gain);
        return body;
    case SETFILTER:
        if (!integer_arg(argument, 0, 8, &value)) {
            return bad_argument;
        }
        if (device->fault_mask & PE5400_FILTER_FAULT) {
            return error;
        }
        device->filter = value;
        device->has_blank = false;
        return okay;
    case SETLAMPWL:
        if (!wavelength_arg(argument, &value)) {
            return bad_argument;
        }
        device->lamp_transition_tenths = value;
        return okay;
    case GETLAMPWL:
        snprintf(body, PE5400_REPLY_MAX, "%6.1f\r\n>", device->lamp_transition_tenths / 10.0);
        return body;
    case SETLAMP:
        if (!integer_arg(argument, 1, 2, &value)) {
            return bad_argument;
        }
        device->selected_lamp = value;
        device->has_blank = false;
        return okay;
    case GETSAMPLE:
        snprintf(body, PE5400_REPLY_MAX, "%u\r\n>", device->sample_cell);
        return body;
    case GETSLIP:
        snprintf(body, PE5400_REPLY_MAX, "%u\r\n>", device->slit);
        return body;
    case GETWU: return device->tungsten ? "1\r\n>" : "0\r\n>";
    case GETD2: return device->deuterium ? "1\r\n>" : "0\r\n>";
    case WUON: case WUOFF:
        device->tungsten = command == WUON;
        device->has_blank = false;
        return okay;
    case D2ON: case D2OFF:
        device->deuterium = command == D2ON;
        device->has_blank = false;
        return okay;
    default:
        return error;
    }
}

size_t pe5400_twin_command(struct pe5400_twin *device, const char *line, char reply[PE5400_REPLY_MAX])
{
    // Возвращаем эхо команды и ответ в одном буфере для консоли, панели и COM.
    const size_t length = strcspn(line, "\r\n");
    if (length == 0 || length > PE5400_COMMAND_MAX) {
        return (size_t)snprintf(reply, PE5400_REPLY_MAX, "%s", bad_argument);
    }
    char input[PE5400_COMMAND_MAX + 1];
    memcpy(input, line, length);
    input[length] = '\0';
    const size_t end_of_name = strcspn(input, " \t");
    const enum command command = find_command(input, end_of_name);
    const char *argument = input + end_of_name;
    while (isspace((unsigned char)*argument)) {
        ++argument;
    }
    char body[PE5400_REPLY_MAX];
    const char *answer = dispatch(device, command, argument, body);
    return (size_t)snprintf(reply, PE5400_REPLY_MAX, "%s\r\n%s", input, answer);
}
