#include "audiofiledecoder.h"
#include "metadata.h"

#include <algorithm>
#include <codecvt>
#include <cstring>
#include <limits>
#include <locale>

#define DR_MP3_IMPLEMENTATION
#include "thirdparty/dr_libs/dr_mp3.h"
#define DR_WAV_IMPLEMENTATION
#include "thirdparty/dr_libs/dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#include "thirdparty/dr_libs/dr_flac.h"

namespace vrok {
namespace {

void ReadFlacMetadata(void *userData, drflac_metadata *block) {
    if (block->type != DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT)
        return;

    auto &metadata = *static_cast<Metadata *>(userData);
    const auto &comments = block->data.vorbis_comment;
    drflac_vorbis_comment_iterator iterator;
    drflac_init_vorbis_comment_iterator(&iterator, comments.commentCount, comments.pComments);
    drflac_uint32 length;
    while (const char *text = drflac_next_vorbis_comment(&iterator, &length)) {
        std::string entry(text, length);
        const auto equals = entry.find('=');
        if (equals == std::string::npos || equals == 0)
            continue;
        auto key = entry.substr(0, equals);
        for (char &character : key) {
            if (character >= 'A' && character <= 'Z')
                character += 'a' - 'A';
        }
        metadata.SetMetadata(key, entry.substr(equals + 1));
    }
}

void ReadWaveMetadata(Metadata &metadata, const drwav &wave) {
    const struct {
        drwav_metadata_type type;
        const char *key;
    } tags[] = {
        {drwav_metadata_type_list_info_title, "title"},
        {drwav_metadata_type_list_info_artist, "artist"},
        {drwav_metadata_type_list_info_album, "album"},
        {drwav_metadata_type_list_info_tracknumber, "track"},
        {drwav_metadata_type_list_info_date, "date"},
        {drwav_metadata_type_list_info_genre, "genre"},
        {drwav_metadata_type_list_info_comment, "comment"},
    };
    for (drwav_uint32 index = 0; index < wave.metadataCount; ++index) {
        const auto &entry = wave.pMetadata[index];
        for (const auto &tag : tags) {
            if (entry.type == tag.type && entry.data.infoText.pString) {
                metadata.SetMetadata(tag.key, std::string(entry.data.infoText.pString,
                                                          entry.data.infoText.stringLength));
                break;
            }
        }
    }
}

std::string DecodeId3Text(uint8_t encoding, const uint8_t *text, size_t length) {
    if (encoding == 3) {
        const auto end = std::find(text, text + length, 0);
        return std::string(reinterpret_cast<const char *>(text), end - text);
    }

    std::u16string decoded;
    if (encoding == 0) {
        for (size_t index = 0; index < length && text[index]; ++index)
            decoded.push_back(text[index]);
    } else if (encoding == 1 || encoding == 2) {
        bool littleEndian = false;
        if (encoding == 1) {
            if (length < 2)
                return {};
            littleEndian = text[0] == 0xff && text[1] == 0xfe;
            if (!littleEndian && !(text[0] == 0xfe && text[1] == 0xff))
                return {};
            text += 2;
            length -= 2;
        }
        for (size_t index = 0; index + 1 < length; index += 2) {
            const auto code = littleEndian ? text[index] | (text[index + 1] << 8)
                                           : (text[index] << 8) | text[index + 1];
            if (code == 0)
                break;
            decoded.push_back(static_cast<char16_t>(code));
        }
    }

    try {
        return std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t>().to_bytes(decoded);
    } catch (const std::range_error &) {
        return {};
    }
}

void ReadMp3Metadata(void *userData, const drmp3_metadata *block) {
    if (block->type != DRMP3_METADATA_TYPE_ID3V2 || block->rawDataSize < 10)
        return;

    const auto *data = static_cast<const uint8_t *>(block->pRawData);
    const bool syncSafe = data[3] == 4;
    // Handle ordinary ID3v2.3/v2.4 text frames with no extended header or unsynchronization.
    if ((!syncSafe && data[3] != 3) || (data[5] & 0xc0))
        return;

    auto &metadata = *static_cast<Metadata *>(userData);
    const struct {
        const char *id;
        const char *key;
    } tags[] = {
        {"TIT2", "title"}, {"TPE1", "artist"}, {"TALB", "album"}, {"TRCK", "track"},
        {"TDRC", "date"}, {"TYER", "date"}, {"TCON", "genre"}, {"TPE2", "album_artist"},
    };
    size_t offset = 10;
    while (block->rawDataSize - offset >= 10 && data[offset]) {
        const auto *frame = data + offset;
        uint32_t length = 0;
        for (int index = 4; index < 8; ++index) {
            if (syncSafe && frame[index] > 0x7f)
                return;
            length = (length << (syncSafe ? 7 : 8)) | frame[index];
        }
        offset += 10;
        if (length > block->rawDataSize - offset)
            return;
        if (length > 1 && frame[9] == 0) {
            for (const auto &tag : tags) {
                if (std::memcmp(frame, tag.id, 4) == 0) {
                    const auto value = DecodeId3Text(data[offset], data + offset + 1, length - 1);
                    if (!value.empty())
                        metadata.SetMetadata(tag.key, value);
                    break;
                }
            }
        }
        offset += length;
    }
}

} // namespace

struct AudioFileDecoder::Stream {
    drflac *flac = nullptr;
    drwav wave{};
    drmp3 mp3{};
    bool waveOpen = false;
    bool mp3Open = false;
    uint32_t channels = 0;
    uint32_t sampleRate = 0;
    uint64_t totalFrames = 0;
    uint64_t position = 0;
    std::unique_ptr<Metadata> metadata{Metadata::Create()};

    ~Stream() {
        if (flac)
            drflac_close(flac);
        if (waveOpen)
            drwav_uninit(&wave);
        if (mp3Open)
            drmp3_uninit(&mp3);
    }

    bool Open(const char *filename) {
        flac = drflac_open_file_with_metadata(filename, ReadFlacMetadata, metadata.get(), nullptr);
        if (flac) {
            channels = flac->channels;
            sampleRate = flac->sampleRate;
            totalFrames = flac->totalPCMFrameCount;
            return true;
        }

        waveOpen = drwav_init_file_with_metadata(&wave, filename, 0, nullptr);
        if (waveOpen) {
            switch (wave.translatedFormatTag) {
            case DR_WAVE_FORMAT_PCM:
            case DR_WAVE_FORMAT_IEEE_FLOAT:
            case DR_WAVE_FORMAT_ADPCM:
            case DR_WAVE_FORMAT_DVI_ADPCM:
            case DR_WAVE_FORMAT_ALAW:
            case DR_WAVE_FORMAT_MULAW:
                break;
            default:
                return false;
            }
            channels = wave.channels;
            sampleRate = wave.sampleRate;
            totalFrames = wave.totalPCMFrameCount;
            ReadWaveMetadata(*metadata, wave);
            return true;
        }

        mp3Open = drmp3_init_file_with_metadata(&mp3, filename, ReadMp3Metadata, metadata.get(), nullptr);
        if (!mp3Open)
            return false;
        channels = mp3.channels;
        sampleRate = mp3.sampleRate;
        totalFrames = drmp3_get_pcm_frame_count(&mp3);
        return totalFrames != 0;
    }

    uint64_t Read(uint64_t frames, float *output) {
        if (flac)
            return drflac_read_pcm_frames_f32(flac, frames, output);
        if (waveOpen)
            return drwav_read_pcm_frames_f32(&wave, frames, output);
        return drmp3_read_pcm_frames_f32(&mp3, frames, output);
    }

    bool Seek(uint64_t frame) {
        if (flac)
            return drflac_seek_to_pcm_frame(flac, frame) != 0;
        if (waveOpen)
            return drwav_seek_to_pcm_frame(&wave, frame) != 0;
        return drmp3_seek_to_pcm_frame(&mp3, frame) != 0;
    }
};

AudioFileDecoder::AudioFileDecoder() = default;
AudioFileDecoder::~AudioFileDecoder() = default;

AudioFileDecoder *AudioFileDecoder::Create(Resource *resource) {
    std::unique_ptr<AudioFileDecoder> decoder(new AudioFileDecoder());
    if (!decoder->Open(resource))
        return nullptr;
    return decoder.release();
}

bool AudioFileDecoder::Open(Resource *resource) {
    Close();
    if (!resource || resource->_filename.empty())
        return false;

    std::unique_ptr<Stream> stream(new Stream());
    if (!stream->Open(resource->_filename.c_str()) || !stream->channels || !stream->sampleRate ||
        stream->sampleRate > std::numeric_limits<int>::max()) {
        WARN(9, "Cannot open audio file " << resource->_filename);
        return false;
    }

    _stream = std::move(stream);
    return true;
}

bool AudioFileDecoder::Close() {
    _stream.reset();
    _positionInSeconds = 0;
    _seekInSeconds = UINT64_MAX;
    return true;
}

bool AudioFileDecoder::GetBufferConfig(BufferConfig *config) {
    if (!_stream || !config)
        return false;
    config->channels = _stream->channels;
    config->samplerate = _stream->sampleRate;
    return true;
}

bool AudioFileDecoder::DecoderRun(Buffer *buffer, BufferConfig *config) {
    if (!_stream || !buffer || !config || config->frames <= 0 ||
        config->channels != static_cast<int>(_stream->channels))
        return false;

    auto &stream = *_stream;
    const uint64_t seek = _seekInSeconds.exchange(UINT64_MAX);
    if (seek != UINT64_MAX) {
        const uint64_t frame = seek * stream.sampleRate;
        if (stream.totalFrames && frame >= stream.totalFrames) {
            stream.position = stream.totalFrames;
            _positionInSeconds = stream.position / stream.sampleRate;
            return false;
        }
        if (!stream.Seek(frame))
            return false;
        stream.position = frame;
        _positionInSeconds = frame / stream.sampleRate;
    }
    if (stream.totalFrames && stream.position >= stream.totalFrames)
        return false;

    float *output = buffer->GetData();
    const auto framesRead = stream.Read(config->frames, output);
    if (!framesRead)
        return false;

    std::fill(output + framesRead * stream.channels,
              output + static_cast<size_t>(config->frames) * stream.channels, 0.0f);
    stream.position += framesRead;
    _positionInSeconds = stream.position / stream.sampleRate;
    return true;
}

uint64_t AudioFileDecoder::GetDurationInSeconds() {
    return _stream ? _stream->totalFrames / _stream->sampleRate : 0;
}

uint64_t AudioFileDecoder::GetPositionInSeconds() {
    return _positionInSeconds;
}

void AudioFileDecoder::SetPositionInSeconds(uint64_t seconds) {
    // Keep the request below the sentinel and the multiplication in range for any sample rate.
    _seekInSeconds = std::min(seconds, UINT64_MAX / std::numeric_limits<uint32_t>::max());
}

Metadata *AudioFileDecoder::PopMetadataEvent() {
    if (!_stream || !_stream->metadata || _stream->metadata->begin() == _stream->metadata->end())
        return nullptr;
    return _stream->metadata.release();
}
} // namespace vrok
