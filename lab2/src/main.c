#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <time.h>
#include <limits.h>
#include <unistd.h>
#include "functions.h"

#define EPS 0.00001


static int text_length(const char *text) {
    int cnt = 0;
    while (text[cnt] != '\0')
        cnt++;

    return cnt;
}

static int write_all(int fd, const char *text, int size) {
    int written = 0;
    while (written < size) {
        int result = (int)write(fd, text + written, size - written);
        if (result <= 0) return -1;

        written += result;
    }

    return 0;
}

static void write_text(int fd, const char *text) {
    write_all(fd, text, text_length(text));
}

static void error_msg(const char *msg) {
    write_text(STDERR_FILENO, msg);
}

static int parse_int(const char *text, int *value) {
    int sign = 1;
    unsigned int result = 0;
    unsigned int limit = (unsigned int)INT_MAX;

    if (text == NULL || value == NULL || *text == '\0') return -1;

    if (*text == '-') {
        sign = -1;
        limit = (unsigned int)INT_MAX + 1u;
        text++;
    }
    else if (*text == '+') {
        text++;
    }

    if (*text == '\0') return -1;

    while (*text != '\0') {
        if (*text < '0' || *text > '9') return -1;

        unsigned int digit = (unsigned int)(*text - '0');
        if (result > (limit - digit) / 10u) return -1;

        result = result * 10u + digit;
        text++;
    }

    if (sign < 0) {
        if (result == (unsigned int)INT_MAX + 1u)
            *value = INT_MIN;
        else
            *value = -(int)result;
    }
    else {
        *value = (int)result;
    }

    return 0;
}

static void write_int(int fd, int value) {
    char buffer[32];
    char digits[24];
    int position = 0;
    int digit_count = 0;
    unsigned int number;

    if (value < 0) {
        buffer[position++] = '-';
        number = 0u - (unsigned int)value;
    }
    else {
        number = (unsigned int)value;
    }

    do {
        digits[digit_count++] = (char)('0' + number % 10u);
        number /= 10u;
    } while (number > 0);

    for (int i = digit_count - 1; i >= 0; i--)
        buffer[position++] = digits[i];

    write_all(fd, buffer, position);
}

static void write_double(int fd, double value, int precision) {
    char buffer[64];
    char digits[32];
    int position = 0;
    int digit_count = 0;
    unsigned long long scale = 1;
    unsigned long long whole;
    unsigned long long fraction;
    double absolute_value = value;

    if (absolute_value < 0) {
        buffer[position++] = '-';
        absolute_value = -absolute_value;
    }

    for (int i = 0; i < precision; i++)
        scale *= 10u;

    whole = (unsigned long long)absolute_value;
    fraction = (unsigned long long)((absolute_value - (double)whole) * scale + 0.5);

    if (fraction >= scale) {
        whole++;
        fraction -= scale;
    }

    do {
        digits[digit_count++] = (char)('0' + whole % 10u);
        whole /= 10u;
    } while (whole > 0);

    for (int i = digit_count - 1; i >= 0; i--)
        buffer[position++] = digits[i];

    if (precision > 0) {
        buffer[position++] = '.';
        for (int i = precision - 1; i >= 0; i--) {
            buffer[position + i] = (char)('0' + fraction % 10u);
            fraction /= 10u;
        }
        position += precision;
    }

    write_all(fd, buffer, position);
}

static void free_data(ClustersData *data) {
    free(data->points);
    free(data->point_assignment);
    free(data->centroids);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        error_msg("Usage: ./build/kmeans.out <file> <threads> <clusters>\n");
        return 1;
    }

    int thread_count, cluster_count;
    if (parse_int(argv[2], &thread_count) != 0 || parse_int(argv[3], &cluster_count) != 0 || thread_count < 0 || cluster_count <= 0) {
        error_msg("Error: invalid number of threads or clusters\n");
        return 1;
    }

    ClustersData data;
    data.points = NULL;
    data.point_assignment = NULL;
    data.n = 0;
    data.centroids = NULL;
    data.k = cluster_count;

    if (read_file(&data, argv[1]) != 0) {
        error_msg("Error: failed to read points file\n");
        return 1;
    }

    if (cluster_count > data.n || thread_count > data.n) {
        error_msg("Error: threads and clusters must not exceed point count\n");
        free(data.points);
        return 1;
    }

    data.point_assignment = (int *)malloc(data.n * sizeof(int));
    data.centroids = (Point *)malloc(data.k * sizeof(Point));
    if (data.point_assignment == NULL || data.centroids == NULL) {
        error_msg("Error: memory allocation failed\n");
        free_data(&data);
        return 1;
    }

    srand(1);

    struct timespec start, finish;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        error_msg("Error: failed to start timer\n");
        free_data(&data);
        return 1;
    }

    if (kmeans(&data, thread_count, EPS, MAX_ITER) != 0) {
        error_msg("Error: k-means execution failed\n");
        free_data(&data);
        return 1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &finish) != 0) {
        error_msg("Error: failed to stop timer\n");
        free_data(&data);
        return 1;
    }

    double elapsed = (finish.tv_sec - start.tv_sec) + (finish.tv_nsec - start.tv_nsec) / 1000000000.0;

    write_text(STDOUT_FILENO, "Points: ");
    write_int(STDOUT_FILENO, data.n);
    write_text(STDOUT_FILENO, "\nClusters: ");
    write_int(STDOUT_FILENO, data.k);
    write_text(STDOUT_FILENO, "\nThreads: ");
    write_int(STDOUT_FILENO, thread_count);

    if (thread_count == 0)
        write_text(STDOUT_FILENO, "\nMode: sequential\n");
    else
        write_text(STDOUT_FILENO, "\nMode: parallel\n");

    for (int i = 0; i < data.k; i++) {
        write_text(STDOUT_FILENO, "Cluster ");
        write_int(STDOUT_FILENO, i + 1);
        write_text(STDOUT_FILENO, " centre: (");
        write_double(STDOUT_FILENO, data.centroids[i].x, 6);
        write_text(STDOUT_FILENO, ", ");
        write_double(STDOUT_FILENO, data.centroids[i].y, 6);
        write_text(STDOUT_FILENO, ")\n");
    }

    write_text(STDOUT_FILENO, "WCSS: ");
    write_double(STDOUT_FILENO, calc_wcss(&data), 10);
    write_text(STDOUT_FILENO, "\nExecution time: ");
    write_double(STDOUT_FILENO, elapsed, 6);
    write_text(STDOUT_FILENO, " seconds\n");

    free_data(&data);
    return 0;
}