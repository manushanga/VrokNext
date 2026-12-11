/**
 * 2026 Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */

#include <math.h>
#include "biquad.h"
namespace vrok {
// https://www.w3.org/TR/audio-eq-cookbook/
Biquad::Biquad() {
    coeffs[0] = 1.0;
    coeffs[1] = 0.0;
    coeffs[2] = 0.0;
    coeffs[3] = 0.0;
    coeffs[4] = 0.0;
    y_1 = 0;
    y_2 = 0;
    x_1 = 0;
    x_2 = 0;
}
void Biquad::setParams(double fc, double fs, double Q) {
    double w0 = 2 * M_PI * fc / fs;
    double alpha =  sin(w0) / (2 * Q);
    double b0 = alpha;
    double b1 = 0;
    double b2 = -b0;
    double a0 = 1 + alpha;
    double a1 = -2.0*cos(w0);
    double a2 = 1 - alpha;

    coeffs[0] = b0 / a0;
    coeffs[1] = b1 / a0;
    coeffs[2] = b2 / a0;
    coeffs[3] = - a1 / a0;
    coeffs[4] = - a2 / a0;
}
double Biquad::process(double x) {
    
    double y = coeffs[0] * x + coeffs[1] * x_1 +  
        coeffs[2] * x_2 + coeffs[3] * y_1 + coeffs[4] * y_2;
    y_2 = y_1;
    y_1 = y;
    x_2 = x_1;
    x_1 = x;
    return y;
}
}
