/** Audio file decoder
 * Copyright (C) 2013 - 2015 Madura A.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General
 * Public License along with this program; if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02111-1307, USA.
 *
 */

#pragma once

#include <atomic>
#include <memory>
#include "decoder.h"

namespace vrok {
class AudioFileDecoder : public Decoder {
public:
    AudioFileDecoder();
    ~AudioFileDecoder() override;
    static AudioFileDecoder *Create(Resource *resource);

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
