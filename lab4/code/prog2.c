#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <dlfcn.h>
#include "contracts.h"


static cos_derivative_func *cos_ptr = NULL;
static area_func *area_ptr = NULL;

static void *current_lib = NULL;
static int current_lib_num = 0;


static int load_library(const char *path) {
    current_lib = dlopen(path, RTLD_NOW);
    if (current_lib == NULL) {
        char msg[] = "failed to load library\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        return -1;
    }

    cos_ptr = (cos_derivative_func *)dlsym(current_lib, "cos_derivative");
    if (cos_ptr == NULL) {
        char msg[] = "failed to find cos_derivative\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        dlclose(current_lib);
        current_lib = NULL;
        return -1;
    }

    area_ptr = (area_func *)dlsym(current_lib, "area");
    if (area_ptr == NULL) {
        char msg[] = "failed to find area\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        dlclose(current_lib);
        current_lib = NULL;
        return -1;
    }

    return 0;
}

static void unload_library(void) {
    if (current_lib != NULL) {
        dlclose(current_lib);
        current_lib = NULL;
        cos_ptr = NULL;
        area_ptr = NULL;
    }
}

static void switch_library(void) {
    unload_library();

    if (current_lib_num == 1) {
        if (load_library("./lib2.so") == 0) {
            current_lib_num = 2;
            char msg[] = "Switched to lib2.so\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        }
    } 
    else {
        if (load_library("./lib1.so") == 0) {
            current_lib_num = 1;
            char msg[] = "Switched to lib1.so\n";
            write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        }
    }
}


static void process_line(char *buf) {
    if (buf[0] == '\0') return;
            
    int cmd = 0;
    char *endptr = buf;
    cmd = (int)strtol(buf, &endptr, 10);

    if (cmd == 0) {
        switch_library();
        return;
    }

    if (cos_ptr == NULL || area_ptr == NULL) {
        char msg[] = "no library loaded\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        return;
    }

    else if (cmd == 1) {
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

        float result = cos_ptr(a, dx);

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

        float result = area_ptr(a, b);

        char out[128];
        int len = snprintf(out, sizeof(out), "%.6f\n", result);
        write(STDOUT_FILENO, out, len);
    }

    else {
        char msg[] = "Unknown command\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    }
}


int main() {
    if (load_library("./lib1.so") != 0) return 1;
    current_lib_num = 1;

    char msg[] = "Loaded lib1.so\n";
    write(STDOUT_FILENO, msg, sizeof(msg) - 1);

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

    unload_library();

    return 0;
}
