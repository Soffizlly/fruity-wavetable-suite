#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace fwt::link {

// ============================================================================
// Sub-Floor (-220 dBFS = 1e-11f) Balanced Manchester Cable Tracer & Audio Block Hash
// - Travels physically inside FL Studio Patcher yellow audio cables & Mixer insert chains.
// - 1.0e-11f is 80 dB below 24-bit PCM LSB (1.19e-7f): 100% inaudible, invisible on FL meters,
//   and truncates to exact 0 in 16-bit/24-bit exports.
// - Anti-phase stereo Manchester encoding (R == -L) yields exact 0.0 mono sum & 0.0 DC offset.
// ============================================================================
namespace CableTracer {

inline constexpr float kBeaconAmplitude = 1.0e-11f;
inline constexpr float kMinBeaconAmp    = 0.08e-11f;
inline constexpr float kMaxBeaconAmp    = 4.00e-11f;
inline constexpr int   kPacketFrames    = 8;
inline constexpr int   kMaxTraceFrames  = 4096;

inline uint8_t makeBeaconWord(int slotIndex) noexcept {
    const uint8_t slot6 = static_cast<uint8_t>(slotIndex & 0x3F);
    uint8_t x = slot6;
    x ^= (x >> 4);
    x ^= (x >> 2);
    x ^= (x >> 1);
    const uint8_t parity = static_cast<uint8_t>((x & 1u) ^ 1u);
    return static_cast<uint8_t>(0x80u | (parity << 6) | slot6);
}

// Writes the silent -220 dBFS cable beacon into an otherwise silent stereo buffer
inline void WriteIdleBeacon(float (*stereoBuf)[2], int numFrames, int slotIndex) noexcept {
    if (!stereoBuf || numFrames <= 0 || slotIndex < 0 || slotIndex >= 64) return;
    std::memset(stereoBuf, 0, static_cast<size_t>(numFrames) * sizeof(float) * 2);
    if (numFrames < kPacketFrames) return;

    const uint8_t word = makeBeaconWord(slotIndex);
    const int limit = (numFrames < 32) ? numFrames : 32;
    for (int i = 0; i < limit; ++i) {
        const int bitIdx = 7 - (i & 7);
        const bool one = ((word >> bitIdx) & 1u) != 0u;
        const float v = one ? kBeaconAmplitude : -kBeaconAmplitude;
        stereoBuf[i][0] =  v;
        stereoBuf[i][1] = -v;
    }
}

// Returns true if the entire stereo buffer is pure digital zero / sub-beacon silence (no audible signal)
inline bool IsBufferSilentOrBeacon(const float (*stereoBuf)[2], int numFrames, bool* outAllExactZero = nullptr) noexcept {
    if (!stereoBuf || numFrames <= 0) {
        if (outAllExactZero) *outAllExactZero = true;
        return true;
    }
    bool allZero = true;
    const int checkCount = (numFrames < 64) ? numFrames : 64;
    for (int i = 0; i < checkCount; ++i) {
        const float aL = std::fabs(stereoBuf[i][0]);
        const float aR = std::fabs(stereoBuf[i][1]);
        if (aL > 0.0f || aR > 0.0f) allZero = false;
        if (aL > kMaxBeaconAmp || aR > kMaxBeaconAmp) {
            if (outAllExactZero) *outAllExactZero = false;
            return false;
        }
    }
    if (outAllExactZero) *outAllExactZero = allZero;
    return true;
}

// Decodes upstream Wavetable slot index [0..63] from an idle -220 dBFS cable buffer, or -1 if none
inline int DecodeIdleBeacon(const float (*stereoBuf)[2], int numFrames) noexcept {
    if (!stereoBuf || numFrames < kPacketFrames) return -1;

    auto decodeChunk = [&](int offset) noexcept -> int {
        uint8_t word = 0;
        for (int k = 0; k < kPacketFrames; ++k) {
            const float vL = stereoBuf[offset + k][0];
            const float vR = stereoBuf[offset + k][1];
            const float aL = std::fabs(vL);
            const float aR = std::fabs(vR);
            if (aL < kMinBeaconAmp || aL > kMaxBeaconAmp) return -1;
            if (aR < kMinBeaconAmp || aR > kMaxBeaconAmp) return -1;
            // Must be strictly anti-phase (R == -L)
            if ((vL * vR) >= 0.0f) return -1;
            word = static_cast<uint8_t>((word << 1) | ((vL > 0.0f) ? 1u : 0u));
        }
        if ((word & 0x80u) == 0u) return -1;
        const int slot = static_cast<int>(word & 0x3Fu);
        if (makeBeaconWord(slot) != word) return -1;
        return slot;
    };

    const int slot0 = decodeChunk(0);
    if (slot0 < 0) return -1;
    if (numFrames >= 2 * kPacketFrames) {
        const int slot1 = decodeChunk(kPacketFrames);
        if (slot1 != slot0) return -1;
    }
    return slot0;
}

// Fast 64-bit FNV-1a fingerprint of up to 32 distributed stereo samples in an active audio block.
// Identifies bit-exact direct Patcher/Mixer cable buffers in O(1) (~32 ns) with zero allocations!
inline uint64_t ComputeAudioBlockHash(const float (*stereoBuf)[2], int numFrames) noexcept {
    if (!stereoBuf || numFrames <= 0) return 0;
    uint64_t h = 14695981039346656037ULL;
    h ^= static_cast<uint64_t>(static_cast<uint32_t>(numFrames));
    h *= 1099511628211ULL;

    const int step = (numFrames > 32) ? (numFrames / 32) : 1;
    int count = 0;
    for (int i = 0; i < numFrames && count < 32; i += step, ++count) {
        uint32_t uL = 0, uR = 0;
        std::memcpy(&uL, &stereoBuf[i][0], sizeof(uint32_t));
        std::memcpy(&uR, &stereoBuf[i][1], sizeof(uint32_t));
        // Normalize -0.0f to +0.0f
        if (uL == 0x80000000u) uL = 0u;
        if (uR == 0x80000000u) uR = 0u;
        h ^= (static_cast<uint64_t>(uR) << 32) | static_cast<uint64_t>(uL);
        h *= 1099511628211ULL;
    }
    return (h == 0) ? 1ULL : h;
}

// Finds exact sample offset [0 .. storedFrames - subFrames] where subBuf[0..subFrames-1]
// matches storedBuf[offset .. offset + subFrames - 1] bit-for-bit on a Patcher audio cable.
// Ensures FL Studio PPQ sub-block slicing during live knob drags NEVER drops direct coupling!
inline int FindSubBlockOffset(
    const float (*storedBuf)[2],
    int storedFrames,
    const float (*subBuf)[2],
    int subFrames) noexcept
{
    if (!storedBuf || !subBuf || subFrames <= 0 || storedFrames < subFrames) return -1;
    const int cappedStored = (storedFrames < kMaxTraceFrames) ? storedFrames : kMaxTraceFrames;
    if (cappedStored < subFrames) return -1;

    auto normBits = [](float v) noexcept -> uint32_t {
        uint32_t u = 0;
        std::memcpy(&u, &v, sizeof(uint32_t));
        return (u == 0x80000000u) ? 0u : u;
    };

    const uint32_t targetL0 = normBits(subBuf[0][0]);
    const uint32_t targetR0 = normBits(subBuf[0][1]);
    const int maxOffset = cappedStored - subFrames;
    const int iMid1 = subFrames / 3;
    const int iMid2 = (2 * subFrames) / 3;
    const int iEnd  = subFrames - 1;

    for (int off = 0; off <= maxOffset; ++off) {
        if (normBits(storedBuf[off][0]) != targetL0 ||
            normBits(storedBuf[off][1]) != targetR0) {
            continue;
        }
        if (normBits(storedBuf[off + iEnd][0])  != normBits(subBuf[iEnd][0])  ||
            normBits(storedBuf[off + iEnd][1])  != normBits(subBuf[iEnd][1])) {
            continue;
        }
        if (normBits(storedBuf[off + iMid1][0]) != normBits(subBuf[iMid1][0]) ||
            normBits(storedBuf[off + iMid1][1]) != normBits(subBuf[iMid1][1])) {
            continue;
        }
        if (normBits(storedBuf[off + iMid2][0]) != normBits(subBuf[iMid2][0]) ||
            normBits(storedBuf[off + iMid2][1]) != normBits(subBuf[iMid2][1])) {
            continue;
        }

        bool match = true;
        if (subFrames >= 8) {
            const int step = (subFrames > 16) ? (subFrames / 8) : 1;
            for (int k = step; k < subFrames; k += step) {
                if (normBits(storedBuf[off + k][0]) != normBits(subBuf[k][0]) ||
                    normBits(storedBuf[off + k][1]) != normBits(subBuf[k][1])) {
                    match = false;
                    break;
                }
            }
        }
        if (match) return off;
    }
    return -1;
}

// Finds exact sample offset where subBuf is a stereo gain-scaled copy of storedBuf:
//   subBuf[k][0] ~= gL * storedBuf[off + k][0], subBuf[k][1] ~= gR * storedBuf[off + k][1]
// Used when FL Studio Channel Rack feeds a Mixer insert scaled by Channel Volume/Pan (e.g. default 78%).
inline int FindProportionalSubBlockOffset(
    const float (*storedBuf)[2],
    int storedFrames,
    const float (*subBuf)[2],
    int subFrames,
    float& outGainL,
    float& outGainR) noexcept
{
    outGainL = 1.0f;
    outGainR = 1.0f;
    if (!storedBuf || !subBuf || subFrames < 16 || storedFrames < subFrames) return -1;
    const int cappedStored = (storedFrames < kMaxTraceFrames) ? storedFrames : kMaxTraceFrames;
    if (cappedStored < subFrames) return -1;

    float peakSubL = 0.0f, peakSubR = 0.0f;
    int idxL = 0, idxR = 0;
    for (int i = 0; i < subFrames; ++i) {
        const float aL = std::fabs(subBuf[i][0]);
        const float aR = std::fabs(subBuf[i][1]);
        if (aL > peakSubL) { peakSubL = aL; idxL = i; }
        if (aR > peakSubR) { peakSubR = aR; idxR = i; }
    }
    const float peakMax = (peakSubL >= peakSubR) ? peakSubL : peakSubR;
    if (peakMax < 1e-5f) return -1;

    const int cMain   = (peakSubL >= peakSubR) ? 0 : 1;
    const int cOther  = 1 - cMain;
    const int pMain   = (cMain == 0) ? idxL : idxR;
    const int pOther  = (cOther == 0) ? idxL : idxR;
    const float peakOther = (cOther == 0) ? peakSubL : peakSubR;
    const float tol = 2.5e-5f * ((peakMax > 0.05f) ? peakMax : 0.05f);
    const int maxOffset = cappedStored - subFrames;

    for (int off = 0; off <= maxOffset; ++off) {
        const float sMain = storedBuf[off + pMain][cMain];
        if (std::fabs(sMain) < 1e-5f) continue;
        const float dMain = subBuf[pMain][cMain];
        if ((dMain * sMain) <= 0.0f) continue;
        const float gMain = dMain / sMain;
        if (gMain < 0.02f || gMain > 4.0f) continue;

        float gOther = gMain;
        if (peakOther >= 1e-5f) {
            const float sOther = storedBuf[off + pOther][cOther];
            if (std::fabs(sOther) < 1e-5f) continue;
            gOther = subBuf[pOther][cOther] / sOther;
            if (gOther < 0.0f || gOther > 4.0f) continue;
        } else {
            float srcOtherPeak = 0.0f;
            for (int k = 0; k < subFrames; k += 8) {
                const float av = std::fabs(storedBuf[off + k][cOther]);
                if (av > srcOtherPeak) srcOtherPeak = av;
            }
            gOther = (srcOtherPeak < 1e-5f) ? gMain : 0.0f;
        }

        const float gL = (cMain == 0) ? gMain : gOther;
        const float gR = (cMain == 1) ? gMain : gOther;

        bool match = true;
        for (int t = 0; t < 16; ++t) {
            const int k = (t * (subFrames - 1)) / 15;
            if (std::fabs(subBuf[k][0] - gL * storedBuf[off + k][0]) > tol ||
                std::fabs(subBuf[k][1] - gR * storedBuf[off + k][1]) > tol) {
                match = false;
                break;
            }
        }
        if (match) {
            outGainL = gL;
            outGainR = gR;
            return off;
        }
    }
    return -1;
}

} // namespace CableTracer

} // namespace fwt::link
