#include <stdlib.h>
#include <limits.h>
#include <float.h>
#include <unistd.h>
#include "functions.h"


static size_t text_length(const char *text) {
    size_t cnt = 0;
    while (text[cnt] != '\0')
        cnt++;

    return cnt;
}

int write_all(int fd, const char *text, int size) {
    int written = 0;

    while (written < size) {
        ssize_t result = write(fd, text + written, (size_t)(size - written));
        if (result <= 0) return -1;

        written += (int)result;
    }

    return 0;
}

void write_text(int fd, const char *text) {
    write_all(fd, text, (int)text_length(text));
}

void error_msg(const char *text) {
    write_text(STDERR_FILENO, text);
}

int read_line(char **line, int *capacity, int *length) {
    int position = 0;

    if (*line == NULL) {
        *capacity = 128;
        *line = (char *)malloc((size_t)*capacity);
        if (*line == NULL) return -1;
    }

    while (1) {
        char c;
        ssize_t result = read(STDIN_FILENO, &c, 1);

        if (result < 0) return -1;
        if (result == 0) {
            if (position == 0) return 0;
            break;
        }
        if (c == '\n') break;

        if (position >= *capacity - 1) {
            int new_capacity = *capacity * 2;
            char *new_line = (char *)realloc(*line, (size_t)new_capacity);
            if (new_line == NULL) return -1;

            *line = new_line;
            *capacity = new_capacity;
        }

        (*line)[position] = c;
        position++;
    }

    (*line)[position] = '\0';
    *length = position;
    return 1;
}

static int is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
}

static void skip_spaces(const char **text) {
    while (is_space(**text))
        (*text)++;
}

static int parse_int_token(const char **text, int *value) {
    const char *p = *text;
    int sign = 1;
    unsigned int result = 0;
    unsigned int limit = (unsigned int)INT_MAX;
    int digits = 0;

    skip_spaces(&p);

    if (*p == '-') {
        sign = -1;
        limit = (unsigned int)INT_MAX + 1u;
        p++;
    }
    else if (*p == '+') {
        p++;
    }

    while (*p >= '0' && *p <= '9') {
        unsigned int digit = (unsigned int)(*p - '0');
        if (result > (limit - digit) / 10u) return -1;

        result = result * 10u + digit;
        p++;
        digits++;
    }

    if (digits == 0) return -1;

    if (sign < 0) {
        if (result == (unsigned int)INT_MAX + 1u)
            *value = INT_MIN;
        else
            *value = -(int)result;
    }
    else {
        *value = (int)result;
    }

    *text = p;
    return 0;
}

static int parse_float_token(const char **text, float *value) {
    const char *p = *text;
    int sign = 1;
    int digits = 0;
    double result = 0.0;

    skip_spaces(&p);

    if (*p == '-') {
        sign = -1;
        p++;
    }
    else if (*p == '+') {
        p++;
    }

    while (*p >= '0' && *p <= '9') {
        result = result * 10.0 + (double)(*p - '0');
        if (result > FLT_MAX) return -1;

        p++;
        digits++;
    }

    if (*p == '.') {
        double part = 0.1;
        p++;

        while (*p >= '0' && *p <= '9') {
            result += (double)(*p - '0') * part;
            part *= 0.1;
            p++;
            digits++;
        }
    }

    if (digits == 0 || result > FLT_MAX) return -1;

    *value = (float)(sign * result);
    *text = p;
    return 0;
}

int parse_command(const char *line, int *command, int *a, int *b, float *x, float *y) {
    const char *p = line;

    if (parse_int_token(&p, command) != 0)
        return -1;

    if (*command == 1) {
        if (parse_int_token(&p, a) != 0 || parse_int_token(&p, b) != 0)
            return -1;
    }
    else if (*command == 2) {
        if (parse_float_token(&p, x) != 0 || parse_float_token(&p, y) != 0)
            return -1;
    }
    else {
        return -1;
    }

    skip_spaces(&p);
    if (*p != '\0') return -1;

    return 0;
}

void write_int(int fd, int value) {
    char digits[24];
    int count = 0;
    unsigned int number;

    if (value < 0) {
        write_text(fd, "-");
        number = 0u - (unsigned int)value;
    }
    else {
        number = (unsigned int)value;
    }

    do {
        digits[count] = (char)('0' + number % 10u);
        count++;
        number /= 10u;
    } while (number > 0);

    for (int i = count - 1; i >= 0; i--)
        write_all(fd, &digits[i], 1);
}

static void write_fixed_float(int fd, double value, int precision) {
    unsigned long long scale = 1;
    unsigned long long whole;
    unsigned long long fraction;
    char digits[24];
    int count = 0;

    for (int i = 0; i < precision; i++)
        scale *= 10u;

    whole = (unsigned long long)value;
    fraction = (unsigned long long)((value - (double)whole) * (double)scale + 0.5);

    if (fraction >= scale) {
        whole++;
        fraction -= scale;
    }

    do {
        digits[count] = (char)('0' + whole % 10u);
        count++;
        whole /= 10u;
    } while (whole > 0);

    for (int i = count - 1; i >= 0; i--)
        write_all(fd, &digits[i], 1);

    if (precision > 0) {
        write_text(fd, ".");
        for (int i = precision - 1; i >= 0; i--) {
            char digit = (char)('0' + fraction % 10u);
            fraction /= 10u;
            digits[i] = digit;
        }
        write_all(fd, digits, precision);
    }
}

void write_float(int fd, float value, int precision) {
    double absolute_value = (double)value;
    int exponent = 0;

    if (absolute_value < 0.0) {
        write_text(fd, "-");
        absolute_value = -absolute_value;
    }

    if (absolute_value > (double)FLT_MAX) {
        write_text(fd, "inf");
        return;
    }

    if (absolute_value > 9000000000000000000.0) {
        while (absolute_value >= 10.0) {
            absolute_value /= 10.0;
            exponent++;
        }

        write_fixed_float(fd, absolute_value, precision);
        write_text(fd, "e+");
        write_int(fd, exponent);
        return;
    }

    write_fixed_float(fd, absolute_value, precision);
}