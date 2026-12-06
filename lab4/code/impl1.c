#include <math.h>
#include "contracts.h"

float cos_derivative(float a, float dx) {
    return (cosf(a + dx) - cosf(a)) / dx;
}

float area(float a, float b) {
    return a * b;
}
