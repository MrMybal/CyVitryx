#ifndef CYVITRYX_SHARED_GPU_COMMON_H
#define CYVITRYX_SHARED_GPU_COMMON_H

// Dual-language header: compiled both as C++20 and as Slang (#include from CyVitryxShared.slang).
// Strict ABI rules for every header in include/cyvitryx/shared/:
//   * Only uint, int, float, float4, uint4 fields;
//   * Every struct is a multiple of 16 bytes; float4/uint4 fields start on a 16-byte offset;
//   * C++ side static_asserts sizes and field offsets (re-verified in tests/Contracts.cpp).

#if defined(__SLANG__) || defined(CYV_SLANG)
#define CYV_LANG_SLANG 1
#define CYV_GPU_NAMESPACE_BEGIN
#define CYV_GPU_NAMESPACE_END
#define CYV_STATIC_ASSERT(cond, msg)
#define CYV_CONST(T, name, value) public static const T name = value
#define CYV_STRUCT public struct
#define CYV_FIELD public
#define CYV_OFFSET_CHECK(S, field, off)
#else
#define CYV_LANG_SLANG 0
#include <cstddef>
#include <cstdint>
#define CYV_GPU_NAMESPACE_BEGIN namespace cyvitryx::gpu {
#define CYV_GPU_NAMESPACE_END }
#define CYV_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#define CYV_CONST(T, name, value) inline constexpr T name = value
#define CYV_STRUCT struct
#define CYV_FIELD
#define CYV_OFFSET_CHECK(S, field, off) static_assert(offsetof(S, field) == (off), #S "::" #field " offset mismatch")

namespace cyvitryx::gpu {
using uint = std::uint32_t;
struct alignas(16) float4 {
    float x, y, z, w;
};
struct alignas(16) uint4 {
    uint x, y, z, w;
};
static_assert(sizeof(float4) == 16 && alignof(float4) == 16, "float4 layout mismatch");
static_assert(sizeof(uint4) == 16 && alignof(uint4) == 16, "uint4 layout mismatch");
} // namespace cyvitryx::gpu
#endif

#define CYV_SIZE_CHECK(S, bytes) CYV_STATIC_ASSERT(sizeof(S) == (bytes) && (sizeof(S) % 16) == 0, #S " size mismatch")

CYV_GPU_NAMESPACE_BEGIN

CYV_CONST(uint, CYV_THREAD_GROUP_SIZE_2D, 8u);
CYV_CONST(uint, CYV_INVALID_INDEX, 0xFFFFFFFFu);

CYV_GPU_NAMESPACE_END

#endif // CYVITRYX_SHARED_GPU_COMMON_H
