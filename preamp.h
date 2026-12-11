/** Preamp
 * Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <atomic>

#include "delaybuffer.h"
#include "effect.h"

namespace vrok {
class EffectPreamp : public Effect {
private:
    DelayBuffer<double> delay, delay1;

protected:
    std::atomic<bool> _work;

public:
    EffectPreamp();
    virtual ~EffectPreamp() { }
    bool EffectRun(Buffer *out_buffer, Buffer **in_buffer_set, int buffer_count);
};
}
