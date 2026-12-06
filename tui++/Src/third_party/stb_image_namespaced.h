#pragma once

// The standard headers stb_image.h includes; pulled in before the namespace so
// their include guards keep their content out of it.
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// stb_image includes its SIMD headers inside the namespace, so pull them in at
// global scope under the same target conditions it enables those paths.
#if !defined(STBI_NO_SIMD)
#if (defined(__x86_64__) || defined(_M_X64)) && !defined(_M_ARM64EC)
#include <emmintrin.h>
#if defined(_MSC_VER) && _MSC_VER >= 1400
#include <intrin.h>
#endif
#elif defined(_M_IX86) || (defined(__i386) && defined(__SSE2__) && (!defined(__MINGW32__) || defined(STBI_MINGW_ENABLE_SSE2)))
#include <emmintrin.h>
#if defined(_MSC_VER) && _MSC_VER >= 1400
#include <intrin.h>
#endif
#endif
#if defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
#include <arm_neon.h>
#endif
#endif

namespace third_party {
#include "stb_image.h"
}
