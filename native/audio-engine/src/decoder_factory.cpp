#include "howl/decoder.h"
#include "howl/flac_decoder.h"
#include "howl/mediacodec_decoder.h"
#include "howl/wav_decoder.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <string>

namespace howl {
namespace {

enum class ContainerKind {
    Wav,
    Flac,
    Mp3,
    Unknown,
};

std::string lowerExt(const char* path) {
    std::string p = path != nullptr ? path : "";
    const auto slash = p.find_last_of("/\\");
    const std::string base = (slash == std::string::npos) ? p : p.substr(slash + 1);
    const auto dot = base.find_last_of('.');
    if (dot == std::string::npos) {
        return {};
    }
    std::string ext = base.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

bool isMpegFrameSync(const uint8_t* bytes, size_t n, size_t i) {
    if (i + 1 >= n) {
        return false;
    }
    // 11-bit sync + MPEG Audio layer bits (not layer reserved = 00).
    return bytes[i] == 0xFF && (bytes[i + 1] & 0xE0) == 0xE0 && (bytes[i + 1] & 0x06) != 0x00;
}

bool hasMpegSyncInPrefix(const uint8_t* bytes, size_t n) {
    // Scan a small prefix — some MP3s put junk or a partial tag before the first frame.
    const size_t limit = std::min(n, size_t{8192});
    for (size_t i = 0; i + 1 < limit; ++i) {
        if (isMpegFrameSync(bytes, n, i)) {
            return true;
        }
    }
    return false;
}

ContainerKind sniffFile(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return ContainerKind::Unknown;
    }
    uint8_t hdr[8192]{};
    in.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
    const auto n = static_cast<size_t>(std::max<std::streamsize>(0, in.gcount()));
    if (n >= 4 && std::memcmp(hdr, "fLaC", 4) == 0) {
        return ContainerKind::Flac;
    }
    if (n >= 12 && std::memcmp(hdr, "RIFF", 4) == 0 && std::memcmp(hdr + 8, "WAVE", 4) == 0) {
        return ContainerKind::Wav;
    }
    if (n >= 3 && std::memcmp(hdr, "ID3", 3) == 0) {
        return ContainerKind::Mp3;
    }
    if (hasMpegSyncInPrefix(hdr, n)) {
        return ContainerKind::Mp3;
    }

    const std::string ext = lowerExt(path);
    if (ext == ".flac") {
        return ContainerKind::Flac;
    }
    if (ext == ".wav" || ext == ".wave") {
        return ContainerKind::Wav;
    }
    if (ext == ".mp3" || ext == ".mp2" || ext == ".mpga") {
        return ContainerKind::Mp3;
    }
    return ContainerKind::Unknown;
}

std::unique_ptr<IDecoder> tryOpen(std::unique_ptr<IDecoder> decoder, const char* path,
                                  Status* statusOut) {
    if (!decoder) {
        if (statusOut != nullptr) {
            *statusOut = Status::UnsupportedFormat;
        }
        return nullptr;
    }
    const Status st = decoder->open(path);
    if (statusOut != nullptr) {
        *statusOut = st;
    }
    if (st != Status::Ok) {
        return nullptr;
    }
    return decoder;
}

}  // namespace

std::unique_ptr<IDecoder> openDecoder(const char* path, Status* statusOut) {
    if (path == nullptr || path[0] == '\0') {
        if (statusOut != nullptr) {
            *statusOut = Status::NullHandle;
        }
        return nullptr;
    }

    const ContainerKind kind = sniffFile(path);
    switch (kind) {
        case ContainerKind::Flac:
            return tryOpen(createFlacDecoder(), path, statusOut);
        case ContainerKind::Wav:
            return tryOpen(createWavDecoder(), path, statusOut);
        case ContainerKind::Mp3:
#if defined(__ANDROID__)
            return tryOpen(createMediaCodecDecoder(), path, statusOut);
#else
            if (statusOut != nullptr) {
                *statusOut = Status::UnsupportedFormat;
            }
            return nullptr;
#endif
        case ContainerKind::Unknown:
            break;
    }

#if defined(__ANDROID__)
    // Try MediaCodec before FLAC: dr_flac returns FileOpenFailed for non-FLAC bytes and
    // used to mask real UnsupportedFormat / MediaCodec failures as "couldn't open".
    Status mp3St = Status::UnsupportedFormat;
    auto mp3 = tryOpen(createMediaCodecDecoder(), path, &mp3St);
    if (mp3) {
        if (statusOut != nullptr) {
            *statusOut = Status::Ok;
        }
        return mp3;
    }
#endif

    // Last resort: try WAV then FLAC so content-type mismatches still work.
    Status wavSt = Status::UnsupportedFormat;
    auto wav = tryOpen(createWavDecoder(), path, &wavSt);
    if (wav) {
        if (statusOut != nullptr) {
            *statusOut = Status::Ok;
        }
        return wav;
    }
    Status flacSt = Status::UnsupportedFormat;
    auto flac = tryOpen(createFlacDecoder(), path, &flacSt);
    if (flac) {
        if (statusOut != nullptr) {
            *statusOut = Status::Ok;
        }
        return flac;
    }

    if (statusOut != nullptr) {
#if defined(__ANDROID__)
        if (mp3St == Status::FileOpenFailed && wavSt == Status::FileOpenFailed) {
            *statusOut = Status::FileOpenFailed;
        } else if (mp3St != Status::UnsupportedFormat) {
            *statusOut = mp3St;
        } else if (wavSt == Status::FileOpenFailed) {
            *statusOut = Status::FileOpenFailed;
        } else {
            *statusOut = Status::UnsupportedFormat;
        }
#else
        *statusOut = (wavSt == Status::FileOpenFailed) ? Status::FileOpenFailed
                                                       : Status::UnsupportedFormat;
#endif
    }
    return nullptr;
}

}  // namespace howl
