#ifndef _NOVA_QJS_MATH_H
#define _NOVA_QJS_MATH_H
#include "../duktape/compat/math.h"
double scalbn(double x, int n);
double copysign(double x, double y);
double frexp(double x, int *exp);
long   lrint(double x);
double expm1(double x);
double log1p(double x);
double sinh(double x);
double cosh(double x);
double tanh(double x);
double asinh(double x);
double acosh(double x);
double atanh(double x);
float  fabsf(float x);
float  floorf(float x);
float  ceilf(float x);
float  truncf(float x);
float  roundf(float x);
float  fmodf(float x, float y);
float  sqrtf(float x);
double fmin(double x, double y);
double fmax(double x, double y);
#endif
