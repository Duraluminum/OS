#include <stdlib.h>
#include <pthread.h>
#include <fcntl.h>
#include <unistd.h>
#include <limits.h>
#include "functions.h"


static pthread_mutex_t start_mutex = PTHREAD_MUTEX_INITIALIZER;


static double dist(Point a, Point b) {
    double dx = b.x - a.x;
    double dy = b.y - a.y;

    return dx * dx + dy * dy;
}

static int is_space(char c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\v' || c == '\f';
}

static void skip_spaces(const char **text) {
    while (is_space(**text))
        (*text)++;
}

static int parse_double(const char **text, double *value) {
    const char *p = *text;
    int sign = 1;
    int digits = 0;
    double result = 0;

    if (*p == '-') {
        sign = -1;
        p++;
    }
    else if (*p == '+') {
        p++;
    }

    while (*p >= '0' && *p <= '9') {
        result = result * 10 + (*p - '0');
        p++;
        digits++;
    }

    if (*p == '.') {
        double part = 0.1;
        p++;

        while (*p >= '0' && *p <= '9') {
            result += (*p - '0') * part;
            part *= 0.1;
            p++;
            digits++;
        }
    }

    if (digits == 0) return -1;

    if (*p == 'e' || *p == 'E') {
        int exp_sign = 1;
        int exponent = 0;
        int exp_digits = 0;

        p++;
        if (*p == '-') {
            exp_sign = -1;
            p++;
        }
        else if (*p == '+') {
            p++;
        }

        while (*p >= '0' && *p <= '9') {
            if (exponent > 308) return -1;
            exponent = exponent * 10 + (*p - '0');
            p++;
            exp_digits++;
        }

        if (exp_digits == 0 || exponent > 308) return -1;

        for (int i = 0; i < exponent; i++) {
            if (exp_sign > 0)
                result *= 10;
            else
                result /= 10;
        }
    }

    if (*p != '\0' && !is_space(*p)) return -1;

    *value = sign * result;
    *text = p;
    return 0;
}


double calc_wcss(ClustersData *data) {
    Point *centres = data->centroids;
    int n = data->n;

    double res = 0;
    for (int i = 0; i < n; i++) {
        Point p = data->points[i];
        Point centre = centres[data->point_assignment[i]];
        res += dist(p, centre);
    }

    return res;
}

void recalc_centres(ThreadData *threads_data, int thread_count, Point *old_centroids, Point *new_centroids, int k) {
    for (int i = 0; i < k; i++) {
        double total_sum_x = 0, total_sum_y = 0;
        int total_count = 0;

        for (int j = 0; j < thread_count; j++) {
            total_sum_x += threads_data[j].local_sum_x[i];
            total_sum_y += threads_data[j].local_sum_y[i];
            total_count += threads_data[j].count[i];
        }

        if (total_count > 0) {
            new_centroids[i].x = total_sum_x / total_count;
            new_centroids[i].y = total_sum_y / total_count;
        }
        else {
            new_centroids[i] = old_centroids[i];
        }
    }
}

void *worker_func(void *arg) {
    ThreadData *thread_data = (ThreadData *)arg;
    ClustersData *data = thread_data->clusters_data;

    pthread_mutex_lock(&start_mutex);
    pthread_mutex_unlock(&start_mutex);

    for (int i = 0; i < data->k; i++) {
        thread_data->count[i] = 0;
        thread_data->local_sum_x[i] = 0;
        thread_data->local_sum_y[i] = 0;
    }

    for (int i = thread_data->start; i < thread_data->end; i++) {
        Point p = data->points[i];
        int best_idx = 0;
        double min_dist = dist(p, data->centroids[0]);

        for (int j = 1; j < data->k; j++) {
            double curr_dist = dist(p, data->centroids[j]);

            if (curr_dist < min_dist) {
                min_dist = curr_dist;
                best_idx = j;
            }
        }

        data->point_assignment[i] = best_idx;

        thread_data->count[best_idx]++;
        thread_data->local_sum_x[best_idx] += p.x;
        thread_data->local_sum_y[best_idx] += p.y;
    }

    return NULL;
}

static int run_workers(pthread_t *threads, ThreadData *threads_data, int thread_count) {
    if (thread_count == 0) {
        worker_func(&threads_data[0]);
        return 0;
    }

    int created = 0;
    pthread_mutex_lock(&start_mutex);

    for (int i = 0; i < thread_count; i++) {
        if (pthread_create(&threads[i], NULL, worker_func, &threads_data[i]) != 0) {
            pthread_mutex_unlock(&start_mutex);
            for (int j = 0; j < created; j++)
                pthread_join(threads[j], NULL);

            return -1;
        }

        created++;
    }

    pthread_mutex_unlock(&start_mutex);

    int result = 0;
    for (int i = 0; i < thread_count; i++) {
        if (pthread_join(threads[i], NULL) != 0)
            result = -1;
    }

    return result;
}

static int init_centroids(ClustersData *data) {
    int *indices = (int *)malloc(data->n * sizeof(int));
    if (indices == NULL) return -1;

    for (int i = 0; i < data->n; i++)
        indices[i] = i;

    for (int i = 0; i < data->k; i++) {
        int pos = i + rand() % (data->n - i);
        int temp = indices[i];
        indices[i] = indices[pos];
        indices[pos] = temp;

        data->centroids[i] = data->points[indices[i]];
    }

    free(indices);
    return 0;
}

static void free_thread_data(ThreadData *threads_data, int thread_count) {
    if (threads_data == NULL) return;

    for (int i = 0; i < thread_count; i++) {
        free(threads_data[i].count);
        free(threads_data[i].local_sum_x);
        free(threads_data[i].local_sum_y);
    }

    free(threads_data);
}

int kmeans(ClustersData *data, int thread_count, double eps, int max_iter) {
    if (data == NULL || data->points == NULL || data->point_assignment == NULL || data->centroids == NULL)
        return -1;
    if (data->n <= 0 || data->k <= 0 || data->k > data->n || thread_count < 0 || eps <= 0 || max_iter <= 0)
        return -1;

    int worker_count = thread_count == 0 ? 1 : thread_count;

    pthread_t *threads = NULL;
    if (thread_count > 0) {
        threads = (pthread_t *)malloc(thread_count * sizeof(pthread_t));
        if (threads == NULL) return -1;
    }

    ThreadData *threads_data = (ThreadData *)calloc(worker_count, sizeof(ThreadData));
    Point *new_centroids = (Point *)malloc(data->k * sizeof(Point));
    if (threads_data == NULL || new_centroids == NULL) {
        free(threads);
        free(threads_data);
        free(new_centroids);
        return -1;
    }

    for (int i = 0; i < worker_count; i++) {
        threads_data[i].clusters_data = data;

        threads_data[i].start = (data->n * i) / worker_count;
        threads_data[i].end = (data->n * (i + 1)) / worker_count;

        threads_data[i].count = (int *)calloc(data->k, sizeof(int));
        threads_data[i].local_sum_x = (double *)calloc(data->k, sizeof(double));
        threads_data[i].local_sum_y = (double *)calloc(data->k, sizeof(double));

        if (threads_data[i].count == NULL || threads_data[i].local_sum_x == NULL || threads_data[i].local_sum_y == NULL) {
            free_thread_data(threads_data, worker_count);
            free(threads);
            free(new_centroids);
            return -1;
        }
    }

    if (init_centroids(data) != 0) {
        free_thread_data(threads_data, worker_count);
        free(threads);
        free(new_centroids);
        return -1;
    }

    for (int iter = 0; iter < max_iter; iter++) {
        if (run_workers(threads, threads_data, thread_count) != 0) {
            free_thread_data(threads_data, worker_count);
            free(threads);
            free(new_centroids);
            return -1;
        }

        recalc_centres(threads_data, worker_count, data->centroids, new_centroids, data->k);

        double max_shift = 0;
        for (int i = 0; i < data->k; i++) {
            double shift = dist(data->centroids[i], new_centroids[i]);
            if (shift > max_shift)
                max_shift = shift;

            data->centroids[i] = new_centroids[i];
        }

        if (max_shift <= eps * eps)
            break;
    }

    if (run_workers(threads, threads_data, thread_count) != 0) {
        free_thread_data(threads_data, worker_count);
        free(threads);
        free(new_centroids);
        return -1;
    }

    free_thread_data(threads_data, worker_count);
    free(threads);
    free(new_centroids);

    return 0;
}

int read_file(ClustersData *data, const char *file) {
    if (data == NULL || file == NULL) return -1;

    int fd = open(file, O_RDONLY);
    if (fd == -1) return -1;

    size_t capacity = 4096;
    size_t size = 0;
    char *text = (char *)malloc(capacity);
    if (text == NULL) {
        close(fd);
        return -1;
    }

    char buffer[4096];
    while (1) {
        ssize_t result = read(fd, buffer, sizeof(buffer));
        if (result < 0) {
            free(text);
            close(fd);
            return -1;
        }
        if (result == 0) break;

        if (size + (size_t)result + 1 > capacity) {
            size_t new_capacity = capacity;
            while (size + (size_t)result + 1 > new_capacity) {
                if (new_capacity > (size_t)-1 / 2) {
                    free(text);
                    close(fd);
                    return -1;
                }
                new_capacity *= 2;
            }

            char *new_text = (char *)realloc(text, new_capacity);
            if (new_text == NULL) {
                free(text);
                close(fd);
                return -1;
            }
            text = new_text;
            capacity = new_capacity;
        }

        for (ssize_t i = 0; i < result; i++)
            text[size + (size_t)i] = buffer[i];

        size += (size_t)result;
    }

    close(fd);
    if (size == 0) {
        free(text);
        return -1;
    }

    text[size] = '\0';

    int point_capacity = 128;
    int point_count = 0;
    Point *points = (Point *)malloc(point_capacity * sizeof(Point));
    if (points == NULL) {
        free(text);
        return -1;
    }

    const char *position = text;
    while (1) {
        double x, y;
        skip_spaces(&position);
        if (*position == '\0') break;

        if (parse_double(&position, &x) != 0) {
            free(points);
            free(text);
            return -1;
        }

        skip_spaces(&position);
        if (parse_double(&position, &y) != 0) {
            free(points);
            free(text);
            return -1;
        }

        if (point_count == point_capacity) {
            if (point_capacity > INT_MAX / 2) {
                free(points);
                free(text);
                return -1;
            }

            int new_capacity = point_capacity * 2;
            Point *new_points = (Point *)realloc(points, new_capacity * sizeof(Point));
            if (new_points == NULL) {
                free(points);
                free(text);
                return -1;
            }
            points = new_points;
            point_capacity = new_capacity;
        }

        points[point_count].x = x;
        points[point_count].y = y;
        point_count++;
    }

    free(text);
    if (point_count == 0) {
        free(points);
        return -1;
    }

    data->points = points;
    data->n = point_count;
    return 0;
}