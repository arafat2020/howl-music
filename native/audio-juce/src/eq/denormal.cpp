#include "howl/dsp/eq/denormal.h"

namespace howl {

ScopedNoDenormals::ScopedNoDenormals() noexcept {
#if defined(HOWL_DENORMAL_X86)
    previous_ = _mm_getcsr();
    // FTZ (bit 15) and DAZ (bit 6).
    _mm_setcsr(previous_ | 0x8040u);
#elif defined(__aarch64__)
    std::uint64_t current = 0;
    asm volatile("mrs %0, fpcr" : "=r"(current));
    previous_ = current;
    // FZ, bit 24. AArch64 flushes denormal inputs and outputs together.
    current |= (std::uint64_t{1} << 24);
    asm volatile("msr fpcr, %0" :: "r"(current));
#else
    // No portable flush-to-zero bit. The per-band state flush still runs.
#endif
}

ScopedNoDenormals::~ScopedNoDenormals() noexcept {
#if defined(HOWL_DENORMAL_X86)
    _mm_setcsr(previous_);
#elif defined(__aarch64__)
    const std::uint64_t previous = previous_;
    asm volatile("msr fpcr, %0" :: "r"(previous));
#endif
}

}  // namespace howl
