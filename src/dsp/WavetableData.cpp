#include "WavetableData.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "pocketfft_hdronly.h"

namespace fwt::dsp {

namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

uint16_t readU16LE(const uint8_t* p) noexcept {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t readU32LE(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int32_t readI24LE(const uint8_t* p) noexcept {
    int32_t v = static_cast<int32_t>(p[0]) |
                (static_cast<int32_t>(p[1]) << 8) |
                (static_cast<int32_t>(p[2]) << 16);
    if (v & 0x00800000) {
        v |= ~0x00FFFFFF;
    }
    return v;
}

// Resample an arbitrary single cycle of length srcLen into kFrameSize (2048) via periodic cubic interpolation
void resampleCycleTo2048(const float* src, int srcLen, float* dst) {
    if (srcLen <= 0) {
        std::fill(dst, dst + kFrameSize, 0.0f);
        return;
    }
    if (srcLen == kFrameSize) {
        std::memcpy(dst, src, sizeof(float) * kFrameSize);
        return;
    }
    for (int i = 0; i < kFrameSize; ++i) {
        double pos = (static_cast<double>(i) * static_cast<double>(srcLen)) / static_cast<double>(kFrameSize);
        int idx1 = static_cast<int>(std::floor(pos));
        float frac = static_cast<float>(pos - static_cast<double>(idx1));

        auto wrapIdx = [srcLen](int k) {
            int r = k % srcLen;
            return r < 0 ? r + srcLen : r;
        };

        float y0 = src[wrapIdx(idx1 - 1)];
        float y1 = src[wrapIdx(idx1)];
        float y2 = src[wrapIdx(idx1 + 1)];
        float y3 = src[wrapIdx(idx1 + 2)];

        float c0 = y1;
        float c1 = 0.5f * (y2 - y0);
        float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        dst[i] = ((c3 * frac + c2) * frac + c1) * frac + c0;
    }
}

} // namespace

WavetableData::WavetableData() : m_name("Default"), m_numFrames(1) {
    for (auto& mip : m_mipFrames) {
        mip.assign(kFrameSize, 0.0f);
    }
}

std::shared_ptr<WavetableData> WavetableData::CreateDefaultSaw() {
    auto wt = std::make_shared<WavetableData>();
    wt->m_name = "Default Saw";
    wt->m_numFrames = 1;
    wt->m_mipFrames[0].resize(kFrameSize);
    for (int i = 0; i < kFrameSize; ++i) {
        // Exact Serum-style upward->downward crisp saw: ramps from 0->+1 then -1->0 (matches reference screenshot!)
        double phase = static_cast<double>(i) / static_cast<double>(kFrameSize);
        double val = (phase < 0.5) ? (2.0 * phase) : (2.0 * phase - 2.0);
        wt->m_mipFrames[0][i] = static_cast<float>(val);
    }
    wt->buildMipmapsFromLevel0();
    return wt;
}

std::shared_ptr<WavetableData> WavetableData::CreateDefaultBasicShapes() {
    auto wt = std::make_shared<WavetableData>();
    wt->m_name = "Basic Shapes";
    wt->m_numFrames = 5;
    wt->m_mipFrames[0].resize(5 * kFrameSize);

    for (int i = 0; i < kFrameSize; ++i) {
        double p = static_cast<double>(i) / static_cast<double>(kFrameSize);
        // Frame 0: Sine
        wt->m_mipFrames[0][0 * kFrameSize + i] = static_cast<float>(std::sin(kTwoPi * p));
        // Frame 1: Triangle
        double tri = (p < 0.25) ? (4.0 * p) : ((p < 0.75) ? (2.0 - 4.0 * p) : (4.0 * p - 4.0));
        wt->m_mipFrames[0][1 * kFrameSize + i] = static_cast<float>(tri);
        // Frame 2: Saw
        double saw = (p < 0.5) ? (2.0 * p) : (2.0 * p - 2.0);
        wt->m_mipFrames[0][2 * kFrameSize + i] = static_cast<float>(saw);
        // Frame 3: Square
        wt->m_mipFrames[0][3 * kFrameSize + i] = (p < 0.5) ? 1.0f : -1.0f;
        // Frame 4: Pulse 25%
        wt->m_mipFrames[0][4 * kFrameSize + i] = (p < 0.25) ? 1.0f : -1.0f;
    }

    wt->buildMipmapsFromLevel0();
    return wt;
}

std::shared_ptr<WavetableData> WavetableData::LoadFromWavFile(const std::string& filePath, std::string* outError) {
    std::filesystem::path fsPath = std::filesystem::u8path(filePath);
    std::ifstream file(fsPath, std::ios::binary | std::ios::ate);
    if (!file) {
        if (outError) *outError = "Cannot open file: " + filePath;
        return nullptr;
    }

    std::streamsize fileSize = file.tellg();
    if (fileSize < 44 || fileSize > 128 * 1024 * 1024) {
        if (outError) *outError = "Invalid WAV file size";
        return nullptr;
    }
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> bytes(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), fileSize)) {
        if (outError) *outError = "Failed reading WAV data";
        return nullptr;
    }

    if (std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        if (outError) *outError = "Not a valid RIFF WAVE file";
        return nullptr;
    }

    uint16_t audioFormat = 0;
    uint16_t numChannels = 0;
    uint16_t bitsPerSample = 0;
    int clmFrameSize = 0;
    const uint8_t* dataPtr = nullptr;
    uint32_t dataBytes = 0;

    size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        char chunkId[5] = {};
        std::memcpy(chunkId, bytes.data() + pos, 4);
        uint32_t chunkSize = readU32LE(bytes.data() + pos + 4);
        size_t payloadOffset = pos + 8;

        if (payloadOffset + chunkSize > bytes.size()) {
            // Handle slightly truncated trailing metadata chunks gracefully if data was already found
            if (std::memcmp(chunkId, "data", 4) == 0 && payloadOffset < bytes.size()) {
                chunkSize = static_cast<uint32_t>(bytes.size() - payloadOffset);
            } else {
                break;
            }
        }

        if (std::memcmp(chunkId, "fmt ", 4) == 0 && chunkSize >= 16) {
            audioFormat = readU16LE(bytes.data() + payloadOffset);
            numChannels = readU16LE(bytes.data() + payloadOffset + 2);
            bitsPerSample = readU16LE(bytes.data() + payloadOffset + 14);
            if (audioFormat == 0xFFFE && chunkSize >= 40) {
                // WAVE_FORMAT_EXTENSIBLE: subformat GUID first 2 bytes hold real format tag (1 = PCM, 3 = IEEE Float)
                audioFormat = readU16LE(bytes.data() + payloadOffset + 24);
            }
        } else if (std::memcmp(chunkId, "clm ", 4) == 0 && chunkSize >= 7) {
            // Xfer Serum wavetable metadata: e.g. "<!>2048 11000000 wavetable..."
            std::string clm(reinterpret_cast<const char*>(bytes.data() + payloadOffset),
                            std::min<size_t>(chunkSize, 32));
            size_t bang = clm.find("<!>");
            if (bang != std::string::npos && bang + 3 < clm.size()) {
                int parsed = std::atoi(clm.c_str() + bang + 3);
                if (parsed >= 64 && parsed <= 8192) {
                    clmFrameSize = parsed;
                }
            }
        } else if (std::memcmp(chunkId, "data", 4) == 0) {
            dataPtr = bytes.data() + payloadOffset;
            dataBytes = chunkSize;
        }

        pos = payloadOffset + chunkSize + (chunkSize & 1u);
    }

    if (!dataPtr || dataBytes == 0 || numChannels == 0 || bitsPerSample == 0) {
        if (outError) *outError = "Missing fmt or data chunk in WAV";
        return nullptr;
    }

    if (audioFormat != 1 && audioFormat != 3) {
        if (outError) *outError = "Unsupported WAV audio encoding (expected PCM or IEEE Float)";
        return nullptr;
    }

    size_t bytesPerChannelSample = bitsPerSample / 8;
    size_t frameStride = bytesPerChannelSample * numChannels;
    if (frameStride == 0) {
        if (outError) *outError = "Invalid sample stride";
        return nullptr;
    }

    size_t totalFramesMono = dataBytes / frameStride;
    if (totalFramesMono < 32) {
        if (outError) *outError = "WAV file too short to form a waveform";
        return nullptr;
    }

    std::vector<float> mono(totalFramesMono, 0.0f);
    for (size_t i = 0; i < totalFramesMono; ++i) {
        double sum = 0.0;
        for (uint16_t ch = 0; ch < numChannels; ++ch) {
            const uint8_t* sp = dataPtr + i * frameStride + ch * bytesPerChannelSample;
            float s = 0.0f;
            if (audioFormat == 3 && bitsPerSample == 32) {
                std::memcpy(&s, sp, sizeof(float));
                if ((std::bit_cast<uint32_t>(s) & 0x7F800000u) == 0x7F800000u) s = 0.0f;
            } else if (audioFormat == 3 && bitsPerSample == 64) {
                double d = 0.0;
                std::memcpy(&d, sp, sizeof(double));
                s = ((std::bit_cast<uint64_t>(d) & 0x7FF0000000000000ULL) != 0x7FF0000000000000ULL) ? static_cast<float>(d) : 0.0f;
            } else if (audioFormat == 1) {
                if (bitsPerSample == 8) {
                    s = (static_cast<int>(sp[0]) - 128) / 128.0f;
                } else if (bitsPerSample == 16) {
                    int16_t v = static_cast<int16_t>(readU16LE(sp));
                    s = static_cast<float>(v) / 32768.0f;
                } else if (bitsPerSample == 24) {
                    int32_t v = readI24LE(sp);
                    s = static_cast<float>(v) / 8388608.0f;
                } else if (bitsPerSample == 32) {
                    int32_t v = static_cast<int32_t>(readU32LE(sp));
                    s = static_cast<float>(static_cast<double>(v) / 2147483648.0);
                }
            }
            sum += s;
        }
        mono[i] = static_cast<float>(sum / static_cast<double>(numChannels));
    }

    // Determine source cycle size and frame count
    int srcCycleSize = (clmFrameSize > 0) ? clmFrameSize : kFrameSize;
    int numCycles = 1;

    if (clmFrameSize > 0) {
        numCycles = std::max(1, static_cast<int>(mono.size()) / srcCycleSize);
    } else if (mono.size() >= static_cast<size_t>(kFrameSize) && (mono.size() % kFrameSize == 0)) {
        srcCycleSize = kFrameSize;
        numCycles = static_cast<int>(mono.size() / kFrameSize);
    } else if (mono.size() <= 4096) {
        srcCycleSize = static_cast<int>(mono.size());
        numCycles = 1;
    } else {
        srcCycleSize = kFrameSize;
        numCycles = static_cast<int>(mono.size() / kFrameSize);
    }

    numCycles = std::clamp(numCycles, 1, kMaxFrames);

    auto wt = std::make_shared<WavetableData>();
    wt->m_sourcePath = filePath;
    wt->m_name = fsPath.stem().u8string();
    wt->m_numFrames = numCycles;
    wt->m_mipFrames[0].assign(static_cast<size_t>(numCycles) * kFrameSize, 0.0f);

    float globalPeak = 0.0f;
    for (int f = 0; f < numCycles; ++f) {
        const float* srcFrame = mono.data() + static_cast<size_t>(f) * srcCycleSize;
        float* dstFrame = wt->m_mipFrames[0].data() + static_cast<size_t>(f) * kFrameSize;
        resampleCycleTo2048(srcFrame, srcCycleSize, dstFrame);

        // Remove DC offset per frame for clean FM/RM/Warp behavior
        double mean = 0.0;
        for (int i = 0; i < kFrameSize; ++i) {
            mean += dstFrame[i];
        }
        mean /= static_cast<double>(kFrameSize);
        for (int i = 0; i < kFrameSize; ++i) {
            dstFrame[i] -= static_cast<float>(mean);
            globalPeak = std::max(globalPeak, std::fabs(dstFrame[i]));
        }
    }

    // Normalize overall table safely if excessively quiet or clipping (>1.0) while preserving inter-frame dynamics
    if (globalPeak > 1.001f || (globalPeak > 1e-5f && globalPeak < 0.25f)) {
        float gain = 1.0f / globalPeak;
        for (float& s : wt->m_mipFrames[0]) {
            s *= gain;
        }
    }

    wt->buildMipmapsFromLevel0();
    return wt;
}

void WavetableData::buildMipmapsFromLevel0() {
    const size_t totalSamples = static_cast<size_t>(m_numFrames) * kFrameSize;
    for (int m = 1; m < kNumMipLevels; ++m) {
        m_mipFrames[m].assign(totalSamples, 0.0f);
    }

    const pocketfft::shape_t shape{static_cast<size_t>(kFrameSize)};
    const pocketfft::stride_t strideR{sizeof(float)};
    const pocketfft::stride_t strideC{sizeof(std::complex<float>)};
    const size_t numBins = kFrameSize / 2 + 1; // 1025 bins (0..1024)

    std::vector<std::complex<float>> spectrum(numBins);
    std::vector<std::complex<float>> filtered(numBins);

    for (int f = 0; f < m_numFrames; ++f) {
        float* baseFrame = m_mipFrames[0].data() + static_cast<size_t>(f) * kFrameSize;

        // Forward real-to-complex FFT
        pocketfft::r2c(shape, strideR, strideC, 0, pocketfft::FORWARD,
                       baseFrame, spectrum.data(), 1.0f / static_cast<float>(kFrameSize));

        // Ensure DC bin and Nyquist bin are zeroed even at Level 0
        spectrum[0] = {0.0f, 0.0f};
        spectrum[numBins - 1] = {0.0f, 0.0f};

        // Reconstruct clean bandlimited Level 0 (max 1023 harmonics) and Levels 1..9
        for (int m = 0; m < kNumMipLevels; ++m) {
            int maxHarmonic = std::max(1, (kFrameSize / 2 - 1) >> m);
            std::fill(filtered.begin(), filtered.end(), std::complex<float>{0.0f, 0.0f});
            int limit = std::min<int>(maxHarmonic, static_cast<int>(numBins) - 1);
            for (int h = 1; h <= limit; ++h) {
                filtered[h] = spectrum[h];
            }

            float* target = m_mipFrames[m].data() + static_cast<size_t>(f) * kFrameSize;
            pocketfft::c2r(shape, strideC, strideR, 0, pocketfft::BACKWARD,
                           filtered.data(), target, 1.0f);
        }
    }
}

float WavetableData::sampleSingleFrameCubic(int mip, int frame, float phase) const noexcept {
    const float* tbl = m_mipFrames[mip].data() + static_cast<size_t>(frame) * kFrameSize;

    float p = phase - std::floor(phase);
    float fPos = p * static_cast<float>(kFrameSize);
    int idx1 = static_cast<int>(fPos) & kFrameMask;
    float frac = fPos - std::floor(fPos);

    float y0 = tbl[(idx1 - 1) & kFrameMask];
    float y1 = tbl[idx1];
    float y2 = tbl[(idx1 + 1) & kFrameMask];
    float y3 = tbl[(idx1 + 2) & kFrameMask];

    float c0 = y1;
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

float WavetableData::sampleBandlimited(float wtPos, float phase, float normalizedFreq) const noexcept {
    // Select mipmap octave based on instantaneous phase increment
    float cyclesPerTable = std::max(1.0f, std::fabs(normalizedFreq) * static_cast<float>(kFrameSize));
    float mipFloat = std::clamp(std::log2(cyclesPerTable), 0.0f, static_cast<float>(kNumMipLevels - 1));
    int mip0 = static_cast<int>(mipFloat);
    int mip1 = std::min(mip0 + 1, kNumMipLevels - 1);
    float mipFrac = mipFloat - static_cast<float>(mip0);

    float clampedPos = std::clamp(wtPos, 0.0f, 1.0f);
    float frameFloat = clampedPos * static_cast<float>(m_numFrames - 1);
    int f0 = static_cast<int>(frameFloat);
    int f1 = std::min(f0 + 1, m_numFrames - 1);
    float fFrac = frameFloat - static_cast<float>(f0);

    auto evalMip = [&](int mip) noexcept {
        float s0 = sampleSingleFrameCubic(mip, f0, phase);
        if (f0 == f1 || fFrac < 1e-6f) return s0;
        float s1 = sampleSingleFrameCubic(mip, f1, phase);
        return s0 + (s1 - s0) * fFrac;
    };

    float v0 = evalMip(mip0);
    if (mip0 == mip1 || mipFrac < 1e-5f) return v0;
    float v1 = evalMip(mip1);
    return v0 + (v1 - v0) * mipFrac;
}

float WavetableData::sampleDisplay(float wtPos, float phase) const noexcept {
    float clampedPos = std::clamp(wtPos, 0.0f, 1.0f);
    float frameFloat = clampedPos * static_cast<float>(m_numFrames - 1);
    int f0 = static_cast<int>(frameFloat);
    int f1 = std::min(f0 + 1, m_numFrames - 1);
    float fFrac = frameFloat - static_cast<float>(f0);

    float s0 = sampleSingleFrameCubic(0, f0, phase);
    if (f0 == f1 || fFrac < 1e-6f) return s0;
    float s1 = sampleSingleFrameCubic(0, f1, phase);
    return s0 + (s1 - s0) * fFrac;
}

const float* WavetableData::rawFrameLevel0(int frameIdx) const noexcept {
    int clamped = std::clamp(frameIdx, 0, m_numFrames - 1);
    return m_mipFrames[0].data() + static_cast<size_t>(clamped) * kFrameSize;
}

void WavetableLibrary::scanDirectory(const std::string& rootDir) {
    m_rootDir = rootDir;
    m_entries.clear();

    std::error_code ec;
    std::filesystem::path rootPath = std::filesystem::u8path(rootDir);
    if (!std::filesystem::exists(rootPath, ec)) {
        return;
    }

    for (const auto& entry : std::filesystem::recursive_directory_iterator(rootPath, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (ext != ".wav") continue; // Automatically ignores .asd and non-audio files

        std::filesystem::path rel = std::filesystem::relative(entry.path(), rootPath, ec);
        std::string category;
        if (rel.has_parent_path() && !rel.parent_path().empty()) {
            category = rel.parent_path().generic_u8string(); // normalized '/' separator for nested folders
        }

        m_entries.push_back(WavetableLibraryEntry{
            category,
            entry.path().stem().u8string(),
            entry.path().u8string()
        });
    }

    auto toLowerKey = [](const std::string& s) {
        std::string out = s;
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return out;
    };

    // Sort folders first (case-insensitively), root files after folders (just like Sytrus!), and names case-insensitively
    std::sort(m_entries.begin(), m_entries.end(),
              [&](const WavetableLibraryEntry& a, const WavetableLibraryEntry& b) {
                  bool aInFolder = !a.category.empty();
                  bool bInFolder = !b.category.empty();
                  if (aInFolder != bInFolder) return aInFolder > bInFolder;

                  std::string ca = toLowerKey(a.category);
                  std::string cb = toLowerKey(b.category);
                  if (ca != cb) return ca < cb;

                  std::string na = toLowerKey(a.name);
                  std::string nb = toLowerKey(b.name);
                  if (na != nb) return na < nb;
                  return a.name < b.name;
              });
}

int WavetableLibrary::findIndexByPath(const std::string& path) const noexcept {
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].fullPath == path) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace fwt::dsp
