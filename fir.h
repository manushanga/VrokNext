/** FIR Filter
 * Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "common.h"
#include "effect.h"
#include "vumeter.h"

namespace vrok {
class EffectFIR : public Effect {
private:
    Property<float> _blend, _drive, _dry_vol, _wet_vol;
    Property<float> _lp_freq, _hp_freq;
    VUMeter _meter;

public:
    EffectFIR();
    bool EffectRun(Buffer *out_buffer, Buffer **in_buffer_set, int buffer_count);
    void PropertyChanged(PropertyBase *property);
    bool BufferConfigChange(BufferConfig *config);
    vrok::ComponentType ComponentType() { return vrok::ComponentType::Effect; }
    std::vector<VUMeter *> GetMeters() {
        std::vector<VUMeter *> meters;
        meters.push_back(&_meter);
        return meters;
    }
    Component *CreateSelf() { return new EffectFIR(); }
    const char *ComponentName() { return "FIR filter"; }
    const char *Description() { return "FIR filter"; }
    const char *Author() { return "Madura A."; }
    const char *License() { return "MIT"; }
};
}
