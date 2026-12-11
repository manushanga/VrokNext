/** 17-band biquad equalizer
 * Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef SSEQ_H
#define SSEQ_H

#include "common.h"
#include "effect.h"
#include "biquad.h"
#include <array>
#include "util/sharedmem.h"

#define EQ_BAND_COUNT 17

namespace vrok {
class EffectSSEQ : public Effect {
private:
    Property<float> _bands[EQ_BAND_COUNT];
    Property<float> _preamp;
    std::mutex _eq_setting_guard;
    std::vector<std::array<Biquad, EQ_BAND_COUNT>> _filters;
    double _mix[EQ_BAND_COUNT]{};
    double _gain = 1.0;
    int _sampleRate = 0;
    int _activeBands = 0;
    shared_memory *_shm;
    void UpdateFilters();

public:
    EffectSSEQ();
    ~EffectSSEQ();
    bool EffectRun(Buffer *out_buffer, Buffer **in_buffer_set, int buffer_count);
    void PropertyChanged(PropertyBase *property);
    bool BufferConfigChange(BufferConfig *config);

    shared_memory *GetSharedMem() { return _shm; }

    vrok::ComponentType ComponentType() { return vrok::ComponentType::Effect; }
    Component *CreateSelf() { return new EffectSSEQ(); }
    const char *ComponentName() { return "ShibatchSuperEQ"; }

    const char *Description();

    const char *Author() { return "Madura A."; }
    const char *License() { return "MIT"; }
};
}

#endif // SSEQ_H
