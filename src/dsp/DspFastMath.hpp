#pragma once

#include <cstdint>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <xmmintrin.h>
#endif

namespace fwt::dsp {

// RAII Hardware Flush-To-Zero / Denormals-Are-Zero guard for real-time audio callbacks.
// Eliminates subnormal microcode stalls on both Apple Silicon (ARM64 FPCR.FZ) and x86_64 (MXCSR FTZ|DAZ)
// with zero audible impact (subnormals are below -758 dBFS).
struct ScopedFlushDenormals {
#if defined(__aarch64__)
    uint64_t prevFpcr = 0;
    ScopedFlushDenormals() noexcept {
        uint64_t fpcr = 0;
        __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
        prevFpcr = fpcr;
        constexpr uint64_t kFzBit = (1ULL << 24);
        if ((fpcr & kFzBit) == 0) {
            fpcr |= kFzBit;
            __asm__ volatile("msr fpcr, %0" : : "r"(fpcr));
        }
    }
    ~ScopedFlushDenormals() noexcept {
        constexpr uint64_t kFzBit = (1ULL << 24);
        if ((prevFpcr & kFzBit) == 0) {
            __asm__ volatile("msr fpcr, %0" : : "r"(prevFpcr));
        }
    }
#elif defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
    unsigned int prevCsr = 0;
    ScopedFlushDenormals() noexcept {
        prevCsr = _mm_getcsr();
        constexpr unsigned int kFtzDaz = 0x8040u; // FTZ (bit 15) | DAZ (bit 6)
        if ((prevCsr & kFtzDaz) != kFtzDaz) {
            _mm_setcsr(prevCsr | kFtzDaz);
        }
    }
    ~ScopedFlushDenormals() noexcept {
        constexpr unsigned int kFtzDaz = 0x8040u;
        if ((prevCsr & kFtzDaz) != kFtzDaz) {
            _mm_setcsr(prevCsr);
        }
    }
#else
    ScopedFlushDenormals() noexcept = default;
    ~ScopedFlushDenormals() noexcept = default;
#endif

    ScopedFlushDenormals(const ScopedFlushDenormals&) = delete;
    ScopedFlushDenormals& operator=(const ScopedFlushDenormals&) = delete;
};

} // namespace fwt::dsp
