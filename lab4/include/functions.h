#ifndef FUNCTIONS_H
#define FUNCTIONS_H


typedef int (*prime_count_func)(int a, int b);
typedef float (*area_func)(float a, float b);

int prime_count(int a, int b);
float area(float a, float b);

int read_line(char **line, int *capacity, int *length);
int parse_command(const char *line, int *command, int *a, int *b, float *x, float *y);
int write_all(int fd, const char *text, int size);
void write_text(int fd, const char *text);
void write_int(int fd, int value);
void write_float(int fd, float value, int precision);
void error_msg(const char *text);

#endif