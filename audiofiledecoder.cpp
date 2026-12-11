#if defined(__ANDROID__) && !defined(_FILE_OFFSET_BITS)
#define _FILE_OFFSET_BITS 64
#endif
#include "audiofiledecoder.h"
#ifndef _WIN32
#include <cerrno>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "metadata.h"

#include <algorithm>
#include <climits>
#include <codecvt>
#include <cstring>
#include <limits>
#include <locale>

#define DRMP3_DATA_CHUNK_SIZE 16384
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

#ifndef _WIN32
    int fd = -1;
    int64_t start = 0;
    int64_t length = -1;
    int64_t cursor = 0;

    bool sequential = false;
    std::function<bool()> cancelled;
    unsigned char header[12]{};
    size_t headerSize = 0;
    enum class Format { Probe, Flac, Wave, Mp3 };

    size_t ReadPipe(void *buffer, size_t count) {
        auto *out = static_cast<unsigned char *>(buffer);
        size_t done = 0;
        while (done < count && !(cancelled && cancelled())) {
            pollfd ready{fd, POLLIN, 0};
            const int result = poll(&ready, 1, 100);
            if (result == 0 || (result < 0 && errno == EINTR)) continue;
            if (result < 0) break;
            const auto bytes = read(fd, out + done, std::min<size_t>(count - done, INT_MAX));
            if (bytes < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            if (bytes <= 0) break;
            done += bytes;
        }
        return done;
    }

    static size_t ReadBytes(void *user, void *buffer, size_t count) {
        auto &s = *static_cast<Stream *>(user);
        const auto limit = s.length >= 0 ? s.length : INT64_MAX - s.start;
        count = std::min<uint64_t>(count, limit - s.cursor);
        if (s.sequential) {
            size_t replay = 0;
            if (s.cursor < static_cast<int64_t>(s.headerSize)) {
                replay = std::min<size_t>(count, s.headerSize - s.cursor);
                memcpy(buffer, s.header + s.cursor, replay);
            }
            const auto n = replay + s.ReadPipe(static_cast<unsigned char *>(buffer) + replay, count - replay);
            s.cursor += n;
            return n;
        }
        ssize_t n;
        do {
            n = pread(s.fd, buffer, std::min<size_t>(count, INT_MAX), s.start + s.cursor);
        } while (n < 0 && errno == EINTR);
        if (n <= 0) return 0;
        s.cursor += n;
        return static_cast<size_t>(n);
    }

    template<class Origin>
    static unsigned int SeekBytes(void *user, int offset, Origin origin) {
        auto &s = *static_cast<Stream *>(user);
        // The three dr_libs seek enums use the same start/current/end ordering.
        int64_t base;
        switch (static_cast<int>(origin)) {
        case DRWAV_SEEK_SET: base = 0; break;
        case DRWAV_SEEK_CUR: base = s.cursor; break;
        case DRWAV_SEEK_END:
            if (s.length < 0) return false;
            base = s.length;
            break;
        default: return false;
        }
        const auto limit = s.length >= 0 ? s.length : INT64_MAX - s.start;
        if (offset < -base || offset > limit - base) return false;
        if (s.sequential) {
            int64_t remaining = base + offset - s.cursor;
            if (remaining < 0) return false;
            unsigned char discard[4096];
            while (remaining > 0) {
                const size_t chunk = std::min<int64_t>(remaining, sizeof(discard));
                if (ReadBytes(user, discard, chunk) != chunk) return false;
                remaining -= chunk;
            }
            return true;
        }
        s.cursor = base + offset;
        return true;
    }

    template<class Int64>
    static unsigned int TellBytes(void *user, Int64 *cursor) {
        *cursor = static_cast<Stream *>(user)->cursor;
        return true;
    }
#endif

    ~Stream() {
        if (flac)
            drflac_close(flac);
        if (waveOpen)
            drwav_uninit(&wave);
        if (mp3Open)
            drmp3_uninit(&mp3);
    }

    bool Open(const char *filename) {
#ifndef _WIN32
        Format format = Format::Probe;
        if (fd >= 0) {
            if (sequential) {
                headerSize = ReadPipe(header, length < 0 ? sizeof(header) :
                                      std::min<int64_t>(length, sizeof(header)));
                if (headerSize < sizeof(header)) return false;
                if (!memcmp(header, "fLaC", 4) || !memcmp(header, "OggS", 4))
                    format = Format::Flac;
                else if (!memcmp(header + 8, "WAVE", 4) || !memcmp(header, "riff", 4) ||
                         !memcmp(header, "FORM", 4))
                    format = Format::Wave;
                else if (!memcmp(header, "ID3", 3) || (header[0] == 0xff && (header[1] & 0xe0) == 0xe0))
                    format = Format::Mp3;
                else
                    return false;
            }
            if (format == Format::Probe || format == Format::Flac)
                flac = drflac_open_with_metadata(ReadBytes, SeekBytes, TellBytes,
                [](void *user, drflac_metadata *block) {
                    ReadFlacMetadata(static_cast<Stream *>(user)->metadata.get(), block);
                }, this, nullptr);
        } else
#endif
        flac = drflac_open_file_with_metadata(filename, ReadFlacMetadata, metadata.get(), nullptr);
        if (flac) {
            channels = flac->channels;
            sampleRate = flac->sampleRate;
            totalFrames = flac->totalPCMFrameCount;
            return true;
        }

#ifndef _WIN32
        if (fd >= 0) {
            if (format == Format::Flac) return false;
            cursor = 0;
            if (format == Format::Probe || format == Format::Wave) {
                waveOpen = drwav_init_with_metadata(&wave, ReadBytes, SeekBytes, TellBytes, this,
                                                    sequential ? DRWAV_SEQUENTIAL : 0, nullptr);
            }
        } else
#endif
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

#ifndef _WIN32
        if (fd >= 0) {
            if (format == Format::Wave) return false;
            cursor = 0;
            mp3Open = drmp3_init(&mp3, ReadBytes, sequential ? nullptr : &SeekBytes<drmp3_seek_origin>, TellBytes,
                sequential ? nullptr : +[](void *user, const drmp3_metadata *block) {
                    ReadMp3Metadata(static_cast<Stream *>(user)->metadata.get(), block);
                }, this, nullptr);
        } else
#endif
        mp3Open = drmp3_init_file_with_metadata(&mp3, filename, ReadMp3Metadata, metadata.get(), nullptr);
        if (!mp3Open)
            return false;
        channels = mp3.channels;
        sampleRate = mp3.sampleRate;
#ifndef _WIN32
        if (sequential) return true; // A radio stream has no final frame to count.
#endif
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

#ifndef _WIN32
std::unique_ptr<AudioFileDecoder> AudioFileDecoder::CreateFromFd(int fd, int64_t start, int64_t length,
                                                                 std::function<bool()> cancelled) {
    if (fd < 0 || start < 0 || length < -1 || length > INT64_MAX - start)
        return nullptr;
    struct stat info{};
    if (fstat(fd, &info) != 0) return nullptr;
    if (S_ISREG(info.st_mode)) {
        if (start > info.st_size || length > info.st_size - start) return nullptr;
        if (length < 0) length = info.st_size - start;
    }
    auto stream = std::make_unique<Stream>();
    stream->fd = fd;
    stream->start = start;
    stream->length = length;
    if (lseek(fd, 0, SEEK_CUR) < 0) {
        if (errno != ESPIPE || start != 0) return nullptr;
        stream->sequential = true;
        stream->cancelled = std::move(cancelled);
    }
    if (!stream->Open(nullptr) || !stream->channels || !stream->sampleRate ||
        stream->sampleRate > std::numeric_limits<int>::max()) return nullptr;
    auto decoder = std::make_unique<AudioFileDecoder>();
    decoder->_stream = std::move(stream);
    return decoder;
}
#endif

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
    auto seek = _seekInSeconds.exchange(UINT64_MAX);
#ifndef _WIN32
    if (stream.sequential) seek = UINT64_MAX;
#endif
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
