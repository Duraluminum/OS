#include "functions.h"


int prime_count(int a, int b) {
    if (a < 1 || b < a) return -1;

    int count = 0;
    int first = a < 2 ? 2 : a;

    for (long long number = first; number <= b; number++) {
        int prime = 1;

        for (long long divisor = 2; divisor < number; divisor++) {
            if (number % divisor == 0) {
                prime = 0;
                break;
            }
        }

        if (prime)
            count++;
    }

    return count;
}

float area(float a, float b) {
    return a * b;
}