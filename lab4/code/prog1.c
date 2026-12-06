#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include "contracts.h"


static void process_line(char *buf) {
    if (buf[0] == '\0') return;
            
    int cmd = 0;
    char *endptr = buf;
    cmd = (int)strtol(buf, &endptr, 10);

    if (cmd == 1) {
        char *before = endptr;
        float a = strtof(endptr, &endptr);
        if (endptr == before) {
            char msg[] = "missing argument 'a'\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
            return;
        }

        before = endptr;
        float dx = strtof(endptr, &endptr);
        if (endptr == before) {
            char msg[] = "missing argument 'dx'\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
            return;
        }

        if (dx == 0.0f) {
            char msg[] = "dx cannot be zero\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
            return;
        }

        float result = cos_derivative(a, dx);

        char out[128];
        int len = snprintf(out, sizeof(out), "%.6f\n", result);
        write(STDOUT_FILENO, out, len);
    }

    else if (cmd == 2) {
        char *before = endptr;
        float a = strtof(endptr, &endptr);
        if (endptr == before) {
            char msg[] = "missing argument 'a'\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
            return;
        }

        before = endptr;
        float b = strtof(endptr, &endptr);
        if (endptr == before) {
            char msg[] = "missing argument 'b'\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
            return;
        }

        float result = area(a, b);

        char out[128];
        int len = snprintf(out, sizeof(out), "%.6f\n", result);
        write(STDOUT_FILENO, out, len);
    }

    else if (cmd == 0) {
        char msg[] = "Command 0 is not supported in prog1\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    }

    else {
        char msg[] = "Unknown command\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    }
}


int main() {
    char buf[256];
    int pos = 0;
    char c;

    while (read(STDIN_FILENO, &c, 1) > 0) {
        if (c == '\n') {
            buf[pos] = '\0';
            process_line(buf);
            pos = 0;
        }

        else if (pos < (int)(sizeof(buf) - 1)) {
            buf[pos] = c;
            pos++;
        }
    }

    if (pos > 0) {
        buf[pos] = '\0';
        process_line(buf);
    }

    return 0;
}
