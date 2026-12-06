#ifndef FUNCTIONS_H
#define FUNCTIONS_H

#define MAX_ITER 1000


typedef struct {
    double x, y;
} Point;

typedef struct {
    Point *points;
    int *point_assignment;
    int n;

    Point *centroids;
    int k;
} ClustersData;

typedef struct {
    ClustersData *clusters_data;

    int start, end;
    int *count;

    double *local_sum_x;
    double *local_sum_y;
} ThreadData;

double calc_wcss(ClustersData *data);
void recalc_centres(ThreadData *threads_data, int thread_count, Point *old_centroids, Point *new_centroids, int k);

void *worker_func(void *arg);
int kmeans(ClustersData *data, int thread_count, double eps, int max_iter);
int read_file(ClustersData *data, const char *file);


#endif