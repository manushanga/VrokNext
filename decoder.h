/**
 * Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "buffer.h"
#include "bufferconfig.h"
#include "common.h"
#include "resource.h"

namespace vrok {
class Metadata;
class Decoder : public Component {
public:
    virtual ~Decoder() { }
    virtual Metadata *PopMetadataEvent() { return nullptr; }
    virtual bool Open(Resource *resource) = 0;
    virtual bool GetBufferConfig(BufferConfig *config) = 0;
    virtual bool Close() = 0;
    virtual bool Play() = 0;
    virtual bool Pause() = 0;
    virtual bool Stop() = 0;
    virtual bool DecoderRun(Buffer *buffer, BufferConfig *config) = 0;
    virtual uint64_t GetDurationInSeconds() = 0;
    virtual uint64_t GetPositionInSeconds() = 0;
    virtual void SetPositionInSeconds(uint64_t seconds) = 0;
};
}
