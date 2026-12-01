#pragma once

#include <cstdint>

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include <xmmintrin.h>
#define HOWL_DENORMAL_X86 1
#endif

namespace howl {

/**
 * Flush denormals to zero for the scope, then restore the previous mode.
 * This is the platform FTZ/DAZ switch. It does not pull JUCE into the build.
 * Setting the control register does not allocate or take a lock.
 */
class ScopedNoDenormals {
public:
    ScopedNoDenormals() noexcept;
    ~ScopedNoDenormals() noexcept;

    ScopedNoDenormals(const ScopedNoDenormals&) = delete;
    ScopedNoDenormals& operator=(const ScopedNoDenormals&) = delete;

private:
#if defined(HOWL_DENORMAL_X86)
    unsigned int previous_ = 0;
#elif defined(__aarch64__)
    std::uint64_t previous_ = 0;
#endif
};

}  // namespace howl
