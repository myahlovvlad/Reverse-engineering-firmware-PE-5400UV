#include "pe5400_twin.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static bool fixture_control(struct pe5400_twin *device, char *line)
{
    // Команды с двоеточием задают входы и неисправности виртуального прибора.
    if (strcmp(line, ":dark") == 0) {
        pe5400_twin_record_dark(device);
        return true;
    }
    if (strcmp(line, ":measure") == 0) {
        double transmittance;
        double absorbance;
        if (pe5400_twin_measure(device, &transmittance, &absorbance)) {
            printf("%.3f %%T, %.6f A\r\n", transmittance, absorbance);
        } else {
            fputs("Error\r\n", stdout);
        }
        return true;
    }
    if (strcmp(line, ":state") == 0) {
        printf("{\"connected\":%s,\"wavelength_nm\":%.1f,\"filter\":%u,\"gain\":%u,"
               "\"selected_lamp\":%u,\"adc\":%u,\"has_blank\":%s,\"fault_mask\":%u}\r\n",
               device->connected ? "true" : "false", device->wavelength_tenths / 10.0,
               device->filter, device->gain, device->selected_lamp, (unsigned int)device->adc,
               device->has_blank ? "true" : "false", device->fault_mask);
        return true;
    }
    const bool adc = strncmp(line, ":adc ", 5) == 0;
    if (adc || strncmp(line, ":fault ", 7) == 0) {
        char *argument = line + (adc ? 5 : 7);
        char *end;
        const unsigned long value = strtoul(argument, &end, 10);
        if (end == argument || *end != '\0' || value > (adc ? UINT16_MAX : 15)) {
            return false;
        }
        if (adc) {
            return pe5400_twin_set_adc(device, (unsigned int)value);
        }
        device->fault_mask = (unsigned int)value;
        return true;
    }
    return false;
}

static void respond(struct pe5400_twin *device, char *line, size_t length, bool invalid)
{
    if (invalid) {
        fputs("Bad Argument\r\n", stdout);
    } else if (length != 0) {
        line[length] = '\0';
        if (line[0] == ':') {
            if (!fixture_control(device, line)) {
                fputs("Bad Argument\r\n", stdout);
            }
        } else {
            char reply[PE5400_REPLY_MAX];
            pe5400_twin_command(device, line, reply);
            fputs(reply, stdout);
        }
    }
    fflush(stdout);
}

int main(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    struct pe5400_twin device;
    pe5400_twin_init(&device);
    char line[256];
    size_t length = 0;
    bool invalid = false;
    for (int byte = fgetc(stdin); byte != EOF; byte = fgetc(stdin)) {
        if (byte == '\r' || byte == '\n') {
            respond(&device, line, length, invalid);
            length = 0;
            invalid = false;
        } else if (byte < 32 || byte > 126 || length == sizeof(line) - 1) {
            invalid = true;
        } else {
            line[length++] = (char)byte;
        }
    }
    respond(&device, line, length, invalid);
    return ferror(stdin) || ferror(stdout) ? 1 : 0;
}
