#ifndef CONTRACTS_H
#define CONTRACTS_H

float cos_derivative(float a, float dx);

float area(float a, float b);

typedef float cos_derivative_func(float a, float dx);
typedef float area_func(float a, float b);

#endif
