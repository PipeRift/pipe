// Copyright 2015-2026 Piperift. All Rights Reserved.

#pragma once

#include "Pipe/Export.h"

#include <cstddef>
#include <cstdint>

#ifndef P_VERSION
	#define P_VERSION "0.0"
#endif

// Platform Break includes
#ifdef _MSC_VER
#elif defined(__i386__) || defined(__x86_64__)
#elif defined(__thumb__)
#elif defined(__arm__) && !defined(__thumb__)
#elif defined(__aarch64__) && defined(__clang__)
#elif defined(__aarch64__)
#elif defined(__powerpc__)
#elif defined(__riscv)
#else
	#include <signal.h>
#endif


#pragma region Platform Macros
#ifndef P_PLATFORM_WINDOWS
	#if defined(_WIN64) || defined(_WIN32)
		#define P_PLATFORM_WINDOWS 1
	#else
		#define P_PLATFORM_WINDOWS 0
	#endif
#endif
#ifndef P_PLATFORM_LINUX
	#if defined(__linux__)
		#define P_PLATFORM_LINUX 1
	#else
		#define P_PLATFORM_LINUX 0
	#endif
#endif
#ifndef P_PLATFORM_APPLE
	#if defined(__APPLE__) || defined(__APPLE_CC__)
		#define P_PLATFORM_APPLE 1
		#if defined(__IPHONE__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE) \
		    || (defined(TARGET_IPHONE_SIMULATOR) && TARGET_IPHONE_SIMULATOR)
			#define P_PLATFORM_IOS 1
			#define P_PLATFORM_MACOS 0
		#else
			#define P_PLATFORM_MACOS 1
			#define P_PLATFORM_IOS 0
		#endif
	#else
		#define P_PLATFORM_APPLE 0
		#define P_PLATFORM_MACOS 0
		#define P_PLATFORM_IOS 0
	#endif
#endif
#ifndef P_PLATFORM_BSD
	#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) \
	    || defined(__DragonFly__)
		#define P_PLATFORM_BSD 1
	#else
		#define P_PLATFORM_BSD 0
	#endif
#endif
#ifndef P_PLATFORM_ANDROID
	#if defined(__ANDROID__) || defined(ANDROID)
		#define P_PLATFORM_ANDROID 1
	#else
		#define P_PLATFORM_ANDROID 0
	#endif
#endif


#pragma region Compilers
#ifndef P_COMPILER_MSVC
	#if defined(_MSC_VER)
		#define P_COMPILER_MSVC 1
	#else
		#define P_COMPILER_MSVC 0
	#endif
#endif
#ifndef P_COMPILER_CLANG
	#if defined(__clang__)
		#define P_COMPILER_CLANG 1
	#else
		#define P_COMPILER_CLANG 0
	#endif
#endif
#ifndef P_COMPILER_GCC
	#if defined(__GNUC__) && !defined(__clang__)
		#define P_COMPILER_GCC 1
	#else
		#define P_COMPILER_GCC 0
	#endif
#endif
#pragma endregion Compilers


#pragma region Architectures
/** This was originally created for SIMDe: simde/simde-arch.h
 *
 * Different compilers define different preprocessor macros for the
 * same architecture.  This is an attempt to provide a single
 * interface which is usable on any compiler.
 */

/* AMD64 / x86_64 <https://en.wikipedia.org/wiki/X86-64> */
#if defined(__amd64__) || defined(__amd64) || defined(__x86_64__) || defined(__x86_64) \
    || defined(_M_X64) || defined(_M_AMD64)
	#if !defined(_M_ARM64EC)
		#define P_ARCH_X64 1000
	#endif
#endif

/* AArch64 <https://en.wikipedia.org/wiki/ARM_architecture> */
#if defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
	#define P_ARCH_AARCH64 1000
#endif

/* RISC-V <https://en.wikipedia.org/wiki/RISC-V> */
#if (defined(__riscv) || defined(__riscv__))
	#define P_ARCH_RISCV 1
#endif

// WebAssembly
#ifndef P_ARCH_WASM
	#if defined(__wasm__)
		#define P_ARCH_WASM 1
	#endif
#endif
#pragma endregion Architectures


#if P_PLATFORM_WINDOWS
	#define P_FORCEINLINE __forceinline     /* Force code to be inline */
	#define P_NOINLINE __declspec(noinline) /* Force code to not be inlined */
#elif P_PLATFORM_LINUX
	#if P_DEBUG
		#define P_FORCEINLINE inline
	#else
		#define P_FORCEINLINE inline __attribute__((always_inline))
	#endif    // P_DEBUG
	#define P_NOINLINE __attribute__((noinline))
#elif P_PLATFORM_MACOS
	#if P_DEBUG
		#define P_FORCEINLINE inline /* Don't force code to be inline */
	#else
		#define P_FORCEINLINE inline __attribute__((always_inline)) /* Force code to be inline */
	#endif
	#define P_NOINLINE __attribute__((noinline))
#else
	#error Unknown platform
#endif


#ifndef P_LIKELY
	#if (defined(__clang__) || defined(__GNUC__)) && (P_PLATFORM_LINUX)
		#define P_LIKELY(x) __builtin_expect(!!(x), 1)
	#else
		#define P_LIKELY(x) (x)
	#endif
#endif
#ifndef P_UNLIKELY
	#if (defined(__clang__) || defined(__GNUC__)) && (P_PLATFORM_LINUX)
		#define P_UNLIKELY(x) __builtin_expect(!!(x), 0)
	#else
		#define P_UNLIKELY(x) (x)
	#endif
#endif

#undef P_UNIQUE_FUNCTION_ID
#if defined(_MSC_VER)
	#define P_UNIQUE_FUNCTION_ID __FUNCSIG__
#else
	#if defined(__GNUG__)
		#define P_UNIQUE_FUNCTION_ID __PRETTY_FUNCTION__
	#endif
#endif

#ifndef P_FORCEINLINE
	#if defined(_MSC_VER)
		#define P_FORCEINLINE __forceinline
	#else
		#define P_FORCEINLINE inline __attribute__((always_inline))
	#endif
#endif

#if defined(__cplusplus) && (__cplusplus >= 201703)
	#define P_NODISCARD [[nodiscard]]
#elif (defined(__GNUC__) && (__GNUC__ >= 4)) \
    || defined(__clang__)    // includes clang, icc, and clang-cl
	#define P_NODISCARD __attribute__((warn_unused_result))
#elif defined(_HAS_NODISCARD)
	#define P_NODISCARD _NODISCARD
#elif (_MSC_VER >= 1700)
	#define P_NODISCARD _Check_return_
#else
	#define P_NODISCARD
#endif

#if defined(_MSC_VER) || defined(__MINGW32__)
	#if defined(__MINGW32__)
		#define P_RESTRICT
		#define P_ATTR_MALLOC __attribute__((malloc))
	#else
		#if (_MSC_VER >= 1900) && !defined(__EDG__)
			#define P_RESTRICT __declspec(allocator) __declspec(restrict)
		#else
			#define P_RESTRICT __declspec(restrict)
		#endif
		#define P_ATTR_MALLOC
	#endif
#elif defined(__GNUC__)    // includes clang and icc
	#define P_RESTRICT
	#define P_ATTR_MALLOC __attribute__((malloc))
#else
	#define P_RESTRICT
	#define P_ATTR_MALLOC
#endif
#pragma endregion Platform Macros


#pragma region Platform Types
namespace p
{
	//---------------------------------------------------------------------
	// Utility for automatically setting up the pointer-sized integer type
	//---------------------------------------------------------------------

	template<typename T32BITS, typename T64BITS, int PointerSize>
	struct SelectIntPointerType
	{
		// nothing here are is it an error if the partial specializations fail
	};

	template<typename T32BITS, typename T64BITS>
	struct SelectIntPointerType<T32BITS, T64BITS, 8>
	{
		typedef T64BITS TIntPointer;    // select the 64 bit type
	};

	template<typename T32BITS, typename T64BITS>
	struct SelectIntPointerType<T32BITS, T64BITS, 4>
	{
		using TIntPointer = T32BITS;    // select the 32 bit type
	};


	/**
	 * Generic types for almost all compilers and platforms
	 */
	struct P_API GenericPlatformTypes
	{
		// Character types.
		// An ANSI character - 8-bit fixed-width representation of 7-bit characters.
		using AnsiChar = char;

		// A wide character - In-memory only. ?-bit fixed-width representation of
		// the platform's natural wide character set. Could be different sizes on
		// different platforms.
		using WideChar = wchar_t;

		// An 8-bit character type - In-memory only. 8-bit representation. Should
		// really be char8_t but making this the generic option is easier for
		// compilers which don't fully support C++11 yet (i.e. MSVC).
		using Char8 = char8_t;

		// A 16-bit character type - In-memory only. 16-bit representation. Should
		// really be char16_t but making this the generic option is easier for
		// compilers which don't fully support C++11 yet (i.e. MSVC).
		using Char16 = char16_t;

		// A 32-bit character type - In-memory only.  32-bit representation.  Should
		// really be char32_t but making this the generic option is easier for
		// compilers which don't fully support C++11 yet (i.e. MSVC).
		using Char32 = char32_t;

		// unsigned int the same size as a pointer
		using uPtr = SelectIntPointerType<std::uint32_t, std::uint64_t, sizeof(void*)>::TIntPointer;

		// signed int the same size as a pointer
		using iPtr = SelectIntPointerType<std::int32_t, std::int64_t, sizeof(void*)>::TIntPointer;

		// unsigned int the same size as a pointer
		using sizet = uPtr;

		// signed int the same size as a pointer
		using ssizet = iPtr;

		using TYPE_OF_NULL    = std::int32_t;
		using TYPE_OF_NULLPTR = decltype(nullptr);
	};


	struct P_API PlatformTypes : public GenericPlatformTypes
	{
#if P_PLATFORM_WINDOWS
		using sizet = std::size_t;
#elif P_PLATFORM_LINUX
		using DWORD        = unsigned int;
		using sizet        = __SIZE_TYPE__;
		using TYPE_OF_NULL = decltype(__null);
#elif P_PLATFORM_MACOS
		using DWORD        = unsigned int;
		using sizet        = std::size_t;
		using TYPE_OF_NULL = decltype(nullptr);
		using Char16       = char16_t;
#endif
	};


	/////////////////////////////////////////////////////////////
	// Define platform types as global types

	// Unsigned base types
	// An 8-bit unsigned integer
	using u8 = std::uint8_t;
	// A 16-bit unsigned integer
	using u16 = std::uint16_t;
	// A 32-bit unsigned integer
	using u32 = std::uint32_t;
	// A 64-bit unsigned integer
	using u64 = std::uint64_t;

	// Signed base types
	// An 8-bit signed integer
	using i8 = std::int8_t;
	/// A 16-bit signed integer
	using i16 = std::int16_t;
	/// A 32-bit signed integer
	using i32 = std::int32_t;
	/// A 64-bit signed integer
	using i64 = std::int64_t;
	/// A 32-bit floating point number
	using f32 = float;
	/// A 64-bit floating point number
	using f64 = double;

	//  Character types
	// An ANSI character. Normally a signed type.
	using AnsiChar = PlatformTypes::AnsiChar;
	// A wide character. Normally a signed type.
	using WideChar = PlatformTypes::WideChar;
	// An 8-bit character containing a UTF8 (Unicode, 8-bit, variable-width) code unit.
	using Char8 = PlatformTypes::Char8;
	// A 16-bit character containing a UTF16 (Unicode, 16-bit, variable-width) code unit.
	using Char16 = PlatformTypes::Char16;
	// A 32-bit character containing a UTF32 (Unicode, 32-bit, fixed-width) code unit.
	using Char32 = PlatformTypes::Char32;

	//  Pointer types
	// An unsigned integer the same size as a pointer
	using uPtr = PlatformTypes::uPtr;
	// A signed integer the same size as a pointer
	using iPtr = PlatformTypes::iPtr;
	// An unsigned integer the same size as a pointer, the same as UPTRINT
	using sizet = PlatformTypes::sizet;
	// An integer the same size as a pointer, the same as PTRINT
	using ssizet = PlatformTypes::ssizet;

	// The type of the NULL constant.
	using TYPE_OF_NULL = PlatformTypes::TYPE_OF_NULL;
	// The type of the C++ nullptr keyword.
	using TYPE_OF_NULLPTR = PlatformTypes::TYPE_OF_NULLPTR;

	constexpr i32 NO_INDEX = -1;
}    // namespace p
#pragma endregion Platform Types


#pragma region Platform Break
namespace p
{
	P_FORCEINLINE static void PlatformBreak()
	{
#ifdef _MSC_VER    // MSVC
		__debugbreak();
#elif defined(__i386__) || defined(__x86_64__)
		__asm__ volatile("int $0x03");
#elif defined(__thumb__)
		// See 'arm-linux-tdep.c' in GDB source, 'eabi_linux_thumb_le_breakpoint'
		__asm__ volatile(".inst 0xde01");
#elif defined(__arm__) && !defined(__thumb__)
		// See 'arm-linux-tdep.c' in GDB source, 'eabi_linux_arm_le_breakpoint'
		__asm__ volatile(".inst 0xe7f001f0");
#elif defined(__aarch64__) && defined(__clang__)
		__builtin_debugtrap();
#elif defined(__aarch64__)
		// See 'aarch64-tdep.c' in GDB source, 'aarch64_default_breakpoint'
		__asm__ volatile(".inst 0xd4200000");
#elif defined(__powerpc__)
		// See 'rs6000-tdep.c' in GDB source, 'rs6000_breakpoint'
		__asm__ volatile(".4byte 0x7d821008");
#elif defined(__riscv)
		// See 'riscv-tdep.c' in GDB source, 'riscv_sw_breakpoint_from_kind'
		__asm__ volatile(".4byte 0x00100073");
#else
		raise(SIGTRAP);
#endif
	}

#if P_DEBUG
	P_FORCEINLINE static void PlatformDebugBreak()
	{
		PlatformBreak();
	}
#else
	P_FORCEINLINE static void PlatformDebugBreak() {}
#endif
}    // namespace p

#pragma endregion Platform Break

#pragma region Platform Misc
namespace p
{
	struct Guid;

	struct P_API PlatformMisc
	{
		static void CreateGuid(struct Guid& guid);

		static u64 GetCycles64();

		static u32 GetCycles()
		{
			return u32(GetCycles64());
		}
	};
}    // namespace p
#pragma endregion Platform Misc


#pragma region Platform SIMD

#pragma region SIMD Extensions
// x86 SIMD extensions
#if defined(P_ARCH_X64)
     // MMX, SSE and SSE2 are guaranteed by the x86-64 baseline.

	#define P_SIMD_X86_MMX 1
	#define P_SIMD_X86_SSE 1
	#define P_SIMD_X86_SSE2 1
	#if defined(__SSE3__)
		#define P_SIMD_X64_SSE3 1
	#endif
	#if defined(__SSSE3__)
		#define P_SIMD_X64_SSSE3 1
	#endif
	#if defined(__SSE4_1__)
		#define P_SIMD_X64_SSE4_1 1
	#endif
	#if defined(__SSE4_2__)
		#define P_SIMD_X64_SSE4_2 1
	#endif
	#if defined(__AVX__)
		#define P_SIMD_X64_AVX 1
		#if !defined(P_SIMD_X64_SSE3)
			#define P_SIMD_X64_SSE3 1
		#endif
		#ifndef P_SIMD_X64_SSE4_1
			#define P_SIMD_X64_SSE4_1 1
		#endif
		#ifndef P_SIMD_X64_SSE4_2
			#define P_SIMD_X64_SSE4_2 1
		#endif
	#endif
	#if defined(__AVX2__)
		#define P_SIMD_X64_AVX2 1
		#if defined(_MSC_VER)
			#define P_SIMD_X64_FMA 1
		#endif
	#endif
	#if defined(__FMA__)
		#define P_SIMD_X64_FMA 1
		#if !defined(P_SIMD_X64_AVX)
			#define P_SIMD_X64_AVX 1
		#endif
	#endif
    // AVX-512 baseline: F + CD + BW + DQ + VL.
	#if defined(__AVX512F__) && defined(__AVX512CD__) && defined(__AVX512BW__) \
	    && defined(__AVX512DQ__) && defined(__AVX512VL__)
		#define P_SIMD_X64_AVX512 1
	#endif

    // Ice Lake set: baseline + VNNI, IFMA, VBMI, VBMI2, VPOPCNTDQ,
    // BITALG, GFNI, VAES, VPCLMULQDQ.
	#if defined(P_SIMD_X64_AVX512)                                                          \
	    && (defined(__AVX512VNNI__) || (defined(__AVX10_VER__) && __AVX10_VER__ >= 1))      \
	    && (defined(__AVX512IFMA__) || (defined(__AVX10_VER__) && __AVX10_VER__ >= 1))      \
	    && (defined(__AVX512VBMI__) || (defined(__AVX10_VER__) && __AVX10_VER__ >= 1))      \
	    && (defined(__AVX512VBMI2__) || (defined(__AVX10_VER__) && __AVX10_VER__ >= 1))     \
	    && (defined(__AVX512VPOPCNTDQ__) || (defined(__AVX10_VER__) && __AVX10_VER__ >= 1)) \
	    && (defined(__AVX512BITALG__) || (defined(__AVX10_VER__) && __AVX10_VER__ >= 1))    \
	    && defined(__GFNI__) && defined(__VAES__) && defined(__VPCLMULQDQ__)
		#define P_SIMD_X64_AVX512ICL 1
	#endif
#endif
#if P_ARCH_X64 && (P_COMPILER_CLANG || P_COMPILER_GCC)
	#define P_SIMD_X64_TARGET(name) __attribute__((target(name)))
	#define P_SIMD_X64_NATIVE(compiled) 1
#else
	#define P_SIMD_X64_TARGET(name)
	#define P_SIMD_X64_NATIVE(compiled) (compiled)
#endif
#define P_SIMD_X64_SSE3_TARGET P_SIMD_X64_TARGET("sse3")
#define P_SIMD_X64_SSE3_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_SSE3)
#define P_SIMD_X64_SSSE3_TARGET P_SIMD_X64_TARGET("ssse3")
#define P_SIMD_X64_SSSE3_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_SSSE3)
#define P_SIMD_X64_SSE4_1_TARGET P_SIMD_X64_TARGET("sse4.1")
#define P_SIMD_X64_SSE4_1_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_SSE4_1)
#define P_SIMD_X64_SSE4_2_TARGET P_SIMD_X64_TARGET("sse4.2")
#define P_SIMD_X64_SSE4_2_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_SSE4_2)
#define P_SIMD_X64_AVX_TARGET P_SIMD_X64_TARGET("avx")
#define P_SIMD_X64_AVX_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_AVX)
#define P_SIMD_X64_AVX2_TARGET P_SIMD_X64_TARGET("avx2")
#define P_SIMD_X64_AVX2_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_AVX2)
#define P_SIMD_X64_FMA_TARGET P_SIMD_X64_TARGET("fma")
#define P_SIMD_X64_FMA_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_FMA)
#define P_SIMD_X64_AVX512_TARGET P_SIMD_X64_TARGET("avx512f,avx512cd,avx512bw,avx512dq,avx512vl")
#define P_SIMD_X64_AVX512_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_AVX512)
#define P_SIMD_X64_AVX512ICL_TARGET                     \
	P_SIMD_X64_TARGET(                                  \
	    "avx512f,avx512cd,avx512bw,avx512dq,avx512vl,"  \
	    "avx512vnni,avx512ifma,avx512vbmi,avx512vbmi2," \
	    "avx512vpopcntdq,avx512bitalg,gfni,vaes,vpclmulqdq")
#define P_SIMD_X64_AVX512ICL_NATIVE P_SIMD_X64_NATIVE(P_SIMD_X64_AVX512ICL)

// ARM SIMD extensions
#if defined(__ARM_NEON)
	#define P_SIMD_ARM_NEON 1
#endif
#if defined(__ARM_FEATURE_SVE) && __ARM_FEATURE_SVE
	#define P_SIMD_ARM_SVE 1
#endif
#if defined(__ARM_FEATURE_SVE2) && __ARM_FEATURE_SVE2
	#define P_SIMD_ARM_SVE2 1
#endif
#if P_ARCH_AARCH64
	#define P_SIMD_ARM_NEON_NATIVE 1
	#define P_SIMD_ARM_NEON_TARGET
#else
	#define P_SIMD_ARM_NEON_NATIVE (P_SIMD_ARM_NEON)
	#define P_SIMD_ARM_NEON_TARGET
#endif

// RISC-V SIMD extensions
#if defined(__riscv_v) || (defined(__riscv_zve64d) && defined(__riscv_zvl128b))
	#define P_SIMD_RISCV_V 1
#endif
#if P_ARCH_RISCV && (P_COMPILER_CLANG || P_COMPILER_GCC)
	#define P_SIMD_RISCV_V_TARGET __attribute__((target("arch=+v")))
	#define P_SIMD_RISCV_V_NATIVE 1
#else
	#define P_SIMD_RISCV_V_TARGET
	#define P_SIMD_RISCV_V_NATIVE (P_SIMD_RISCV_V)
#endif

// WebAssembly SIMD extensions
#if defined(P_ARCH_WASM)
	#if defined(__wasm_simd128__)
		#define P_SIMD_WASM_SIMD128 1
	#endif
	#if defined(__wasm_relaxed_simd__)
		#define P_SIMD_WASM_RELAXED_SIMD 1
	#endif
#endif
#pragma endregion SIMD Extensions


namespace p
{
	/**
	 * CPU/SIMD feature flags, modelled after FFmpeg's AV_CPU_FLAG_*.
	 * Values overlap between architectures: only query features belonging to the
	 * active target platform.
	 */
	enum class CPUFeature : u32
	{
		None = 0,

		// x86-64
		// MMX, SSE and SSE2 are guaranteed by the x86-64 baseline.
		X64_SSE3       = 1u << 0,
		X64_SSSE3      = 1u << 1,
		X64_SSE4_1     = 1u << 2,
		X64_SSE4_2     = 1u << 3,
		X64_AVX        = 1u << 4,
		X64_AVX2       = 1u << 5,
		X64_FMA        = 1u << 6,
		X64_BMI1       = 1u << 7,
		X64_BMI2       = 1u << 8,
		X64_POPCNT     = 1u << 9,
		X64_LZCNT      = 1u << 10,
		X64_AES        = 1u << 11,
		X64_PCLMUL     = 1u << 12,
		X64_SHA        = 1u << 13,
		X64_GFNI       = 1u << 14,
		X64_VAES       = 1u << 15,
		X64_VPCLMULQDQ = 1u << 16,
		X64_AVX512     = 1u << 17,
		X64_AVX512ICL  = 1u << 18,

		// ARM
		ARM_NEON = 1u << 0,

		// RISC-V
		RISCV_V = 1u << 0,
	};

	constexpr CPUFeature operator|(CPUFeature lhs, CPUFeature rhs)
	{
		return CPUFeature(u32(lhs) | u32(rhs));
	}
	constexpr CPUFeature operator&(CPUFeature lhs, CPUFeature rhs)
	{
		return CPUFeature(u32(lhs) & u32(rhs));
	}
	constexpr CPUFeature operator~(CPUFeature value)
	{
		return CPUFeature(~u32(value));
	}
	constexpr CPUFeature& operator|=(CPUFeature& lhs, CPUFeature rhs)
	{
		return lhs = lhs | rhs;
	}
	constexpr CPUFeature& operator&=(CPUFeature& lhs, CPUFeature rhs)
	{
		return lhs = lhs & rhs;
	}

	/** Detects every CPU/SIMD feature supported by the CPU and the OS. */
	P_API CPUFeature DetectCPUFeatures();

	/** @return all supported CPU/SIMD features, detected once per process. */
	inline CPUFeature GetCPUFeatures()
	{
		static const CPUFeature features = DetectCPUFeatures();
		return features;
	}

	/** @return true if every bit in feature is present in the cached mask. */
	inline bool HasCPUFeature(CPUFeature feature)
	{
		return (GetCPUFeatures() & feature) == feature;
	}
}    // namespace p
#pragma endregion Platform SIMD