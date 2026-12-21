#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fwt::dsp {

constexpr int kFrameSize = 2048;
constexpr int kFrameMask = kFrameSize - 1;
constexpr int kMaxFrames = 256;
constexpr int kNumMipLevels = 10; // Level 0: <=1024 harmonics ... Level 9: <=2 harmonics

struct WavetableLibraryEntry {
    std::string category;
    std::string name;
    std::string fullPath;
};

class WavetableData {
public:
    WavetableData();

    static std::shared_ptr<WavetableData> CreateDefaultBasicShapes();
    static std::shared_ptr<WavetableData> CreateDefaultSaw();
    static std::shared_ptr<WavetableData> LoadFromWavFile(const std::string& filePath, std::string* outError = nullptr);

    int numFrames() const noexcept { return m_numFrames; }
    const std::string& name() const noexcept { return m_name; }
    const std::string& sourcePath() const noexcept { return m_sourcePath; }

    // Fast bandlimited lookup:
    // wtPos in [0.0, 1.0], phase in [0.0, 1.0), normalizedFreq = instFreqHz / sampleRate
    float sampleBandlimited(float wtPos, float phase, float normalizedFreq) const noexcept;

    // Raw level-0 lookup for UI 2D/3D display (no high-frequency roll-off)
    float sampleDisplay(float wtPos, float phase) const noexcept;
    const float* rawFrameLevel0(int frameIdx) const noexcept;

    // Rebuild FFT bandlimited mipmaps from m_mipFrames[0]
    void buildMipmapsFromLevel0();

private:
    std::string m_name;
    std::string m_sourcePath;
    int m_numFrames = 1;

    // Flattened layout per mip level: [mip][frame * kFrameSize + sample]
    std::array<std::vector<float>, kNumMipLevels> m_mipFrames;

    float sampleSingleFrameCubic(int mip, int frame, float phase) const noexcept;
};

class WavetableLibrary {
public:
    void scanDirectory(const std::string& rootDir);

    const std::vector<WavetableLibraryEntry>& entries() const noexcept { return m_entries; }
    const std::string& rootDirectory() const noexcept { return m_rootDir; }

    int findIndexByPath(const std::string& path) const noexcept;

private:
    std::string m_rootDir;
    std::vector<WavetableLibraryEntry> m_entries;
};

} // namespace fwt::dsp
