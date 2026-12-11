/**
 * 2026 Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

namespace vrok {
class Biquad {
public:
    Biquad ();
    void setParams(double fc, double fs, double Q);
    double process(double x);
private:
    double coeffs[5];
    double x_1;
    double x_2;
    double y_1;
    double y_2;
};
}
