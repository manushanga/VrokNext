/** Audio file decoder
 * Copyright (C) 2013 - 2015 Madura A.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <atomic>
#include <memory>
#include <functional>
#include "decoder.h"

namespace vrok {
class AudioFileDecoder : public Decoder {
public:
    AudioFileDecoder();
    ~AudioFileDecoder() override;
    static AudioFileDecoder *Create(Resource *resource);

    // The caller keeps fd open for the lifetime of the decoder. length == -1 means to EOF.
    static std::unique_ptr<AudioFileDecoder> CreateFromFd(int fd, int64_t start, int64_t length,
                                                          std::function<bool()> cancelled = {});

    bool Open(Resource *resource) override;
    bool GetBufferConfig(BufferConfig *config) override;
    bool Close() override;
    bool DecoderRun(Buffer *buffer, BufferConfig *config) override;
    bool Play() override { return true; }
    bool Pause() override { return true; }
    bool Stop() override { return true; }

    uint64_t GetDurationInSeconds() override;
    uint64_t GetPositionInSeconds() override;
    void SetPositionInSeconds(uint64_t seconds) override;
    Metadata *PopMetadataEvent() override;

private:
    struct Stream;
    std::unique_ptr<Stream> _stream;
    std::atomic<uint64_t> _positionInSeconds{0};
    std::atomic<uint64_t> _seekInSeconds{UINT64_MAX};

    vrok::ComponentType ComponentType() override { return vrok::ComponentType::Decoder; }
    Component *CreateSelf() override { return new AudioFileDecoder(); }
    const char *ComponentName() override { return "Audio File Decoder"; }
    const char *Description() override { return "MP3, WAV and FLAC decoder"; }
};
} // namespace vrok
