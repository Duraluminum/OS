#include <stdlib.h>
#include "functions.h"


int prime_count(int a, int b) {
    if (a < 1 || b < a) return -1;

    size_t size = (size_t)b + 1;
    char *is_prime = (char *)malloc(size);
    int count = 0;

    if (is_prime == NULL) return -1;

    for (size_t i = 0; i < size; i++)
        is_prime[i] = 1;

    is_prime[0] = 0;
    if (b >= 1)
        is_prime[1] = 0;

    for (int number = 2; number <= b / number; number++) {
        if (is_prime[number]) {
            for (long long multiple = (long long)number * number; multiple <= b; multiple += number)
                is_prime[multiple] = 0;
        }
    }

    int first = a < 2 ? 2 : a;
    for (long long number = first; number <= b; number++) {
        if (is_prime[number])
            count++;
    }

    free(is_prime);
    return count;
}

float area(float a, float b) {
    return a * b / 2.0f;
}