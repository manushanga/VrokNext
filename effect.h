/** Effect interface
 * Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <atomic>

#include "bgpoint.h"
#include "vumeter.h"

namespace vrok {
class Effect : public BufferGraph::Point, public Component {
private:
    BufferConfig _input_bc;
    bool _first_run;

protected:
    std::atomic<bool> _work;

public:
    Effect();
    virtual ~Effect() { }
    virtual bool EffectRun(Buffer *out_buffer, Buffer **in_buffer_set, int buffer_count) = 0;
    virtual bool BufferConfigChange(BufferConfig *config) { return true; }
    void Run();
    const BufferConfig &GetOldBufferConfig() { return _input_bc; }
    std::vector<VUMeter *> GetMeters() { return std::vector<VUMeter *>(); }
};
}
