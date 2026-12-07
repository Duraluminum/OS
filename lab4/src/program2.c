#include <stdlib.h>
#include <unistd.h>
#include <dlfcn.h>
#include "functions.h"


typedef union {
    void *object;
    prime_count_func function;
} PrimeSymbol;

typedef union {
    void *object;
    area_func function;
} AreaSymbol;


int main(int argc, char *argv[]) {
    const char *library_path = "./build/libfirst.so";
    void *library;
    PrimeSymbol prime_symbol;
    AreaSymbol area_symbol;
    char *line = NULL;
    int capacity = 0;
    int length = 0;
    int result;

    if (argc > 2) {
        error_msg("Usage: ./build/program2 [relative_library_path]\n");
        return 1;
    }

    if (argc == 2)
        library_path = argv[1];

    if (library_path[0] == '/' || library_path[0] == '\0') {
        error_msg("Error: library path must be relative\n");
        return 1;
    }

    library = dlopen(library_path, RTLD_NOW);
    if (library == NULL) {
        error_msg("Error: failed to load library\n");
        return 1;
    }

    prime_symbol.object = dlsym(library, "prime_count");
    area_symbol.object = dlsym(library, "area");

    if (prime_symbol.object == NULL || area_symbol.object == NULL) {
        error_msg("Error: required functions were not found in library\n");
        dlclose(library);
        return 1;
    }

    write_text(STDOUT_FILENO, "Loaded library: ");
    write_text(STDOUT_FILENO, library_path);
    write_text(STDOUT_FILENO, "\n");
    write_text(STDOUT_FILENO, "Commands:\n");
    write_text(STDOUT_FILENO, "1 <a> <b> - count prime numbers on [a, b]\n");
    write_text(STDOUT_FILENO, "2 <a> <b> - calculate area\n");

    while ((result = read_line(&line, &capacity, &length)) > 0) {
        int command, a, b;
        float x, y;

        (void)length;

        if (parse_command(line, &command, &a, &b, &x, &y) != 0) {
            error_msg("Error: invalid command or arguments\n");
            continue;
        }

        if (command == 1) {
            if (a < 1 || b < a) {
                error_msg("Error: a and b must be natural numbers and a <= b\n");
                continue;
            }

            int count = prime_symbol.function(a, b);
            if (count < 0) {
                error_msg("Error: failed to count prime numbers\n");
                continue;
            }

            write_text(STDOUT_FILENO, "Prime count: ");
            write_int(STDOUT_FILENO, count);
            write_text(STDOUT_FILENO, "\n");
        }
        else {
            if (x <= 0.0f || y <= 0.0f) {
                error_msg("Error: a and b must be positive\n");
                continue;
            }

            write_text(STDOUT_FILENO, "Area: ");
            write_float(STDOUT_FILENO, area_symbol.function(x, y), 6);
            write_text(STDOUT_FILENO, "\n");
        }
    }

    free(line);
    dlclose(library);

    if (result < 0) {
        error_msg("Error: failed to read input\n");
        return 1;
    }

    return 0;
}