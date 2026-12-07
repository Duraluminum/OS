#include <stdlib.h>
#include <unistd.h>
#include "functions.h"


int main(void) {
    char *line = NULL;
    int capacity = 0;
    int length = 0;
    int result;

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

            int count = prime_count(a, b);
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
            write_float(STDOUT_FILENO, area(x, y), 6);
            write_text(STDOUT_FILENO, "\n");
        }
    }

    free(line);

    if (result < 0) {
        error_msg("Error: failed to read input\n");
        return 1;
    }

    return 0;
}