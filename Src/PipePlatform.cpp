// Copyright 2015-2026 Piperift. All Rights Reserved.

#include "PipePlatform.h"

#include "Pipe/Core/Guid.h"
#include "PipeTime.h"

#if P_ARCH_X64 && P_COMPILER_MSVC
	#include <intrin.h>
#elif P_ARCH_RISCV && P_PLATFORM_LINUX
	#include <sys/auxv.h>
#endif


namespace p
{
	CPUFeature DetectCPUFeatures()
	{
		CPUFeature features = CPUFeature::None;

#if P_ARCH_X64
	#if P_COMPILER_MSVC
		int regs[4];

		__cpuid(regs, 0);
		const u32 maxLeaf = u32(regs[0]);

		__cpuid(regs, 1);
		const u32 ECX1 = u32(regs[2]);
		const u32 EDX1 = u32(regs[3]);

		if (ECX1 & (1u << 0))
		{
			features |= CPUFeature::X64_SSE3;
		}
		if (ECX1 & (1u << 9))
		{
			features |= CPUFeature::X64_SSSE3;
		}
		if (ECX1 & (1u << 19))
		{
			features |= CPUFeature::X64_SSE4_1;
		}
		if (ECX1 & (1u << 20))
		{
			features |= CPUFeature::X64_SSE4_2;
		}
		if (ECX1 & (1u << 23))
		{
			features |= CPUFeature::X64_POPCNT;
		}
		if (ECX1 & (1u << 25))
		{
			features |= CPUFeature::X64_AES;
		}
		if (ECX1 & (1u << 1))
		{
			features |= CPUFeature::X64_PCLMUL;
		}

		const bool bXSAVE   = (ECX1 & (1u << 26)) != 0;
		const bool bOSXSAVE = (ECX1 & (1u << 27)) != 0;
		const bool bAVX     = (ECX1 & (1u << 28)) != 0;
		const u64 XCR0      = (bXSAVE && bOSXSAVE) ? u64(_xgetbv(0)) : 0;
		const bool bYMM     = (XCR0 & 0x6ull) == 0x6ull;
		const bool bZMM     = (XCR0 & 0xE6ull) == 0xE6ull;

		if (bAVX && bYMM)
		{
			features |= CPUFeature::X64_AVX;
			if (ECX1 & (1u << 12))
			{
				features |= CPUFeature::X64_FMA;
			}
		}

		if (maxLeaf >= 7)
		{
			__cpuidex(regs, 7, 0);
			const u32 EBX7 = u32(regs[1]);
			const u32 ECX7 = u32(regs[2]);

			if (EBX7 & (1u << 3))
			{
				features |= CPUFeature::X64_BMI1;
			}
			if (EBX7 & (1u << 8))
			{
				features |= CPUFeature::X64_BMI2;
			}
			if (EBX7 & (1u << 29))
			{
				features |= CPUFeature::X64_SHA;
			}
			if (bYMM && (EBX7 & (1u << 5)))
			{
				features |= CPUFeature::X64_AVX2;
			}

			if (ECX7 & (1u << 8))
			{
				features |= CPUFeature::X64_GFNI;
			}
			if (ECX7 & (1u << 9))
			{
				features |= CPUFeature::X64_VAES;
			}
			if (ECX7 & (1u << 10))
			{
				features |= CPUFeature::X64_VPCLMULQDQ;
			}

			// AVX-512 baseline: F + CD + BW + DQ + VL, gated by OS ZMM support.
			if (bZMM && (EBX7 & (1u << 16))    // F
			    && (EBX7 & (1u << 17))         // DQ
			    && (EBX7 & (1u << 28))         // CD
			    && (EBX7 & (1u << 30))         // BW
			    && (EBX7 & (1u << 31)))        // VL
			{
				features |= CPUFeature::X64_AVX512;

				// Ice Lake set: baseline + VNNI, IFMA, VBMI, VBMI2,
				// VPOPCNTDQ, BITALG, GFNI, VAES, VPCLMULQDQ.
				if ((ECX7 & (1u << 1))         // VBMI
				    && (ECX7 & (1u << 6))      // VBMI2
				    && (ECX7 & (1u << 11))     // VNNI
				    && (ECX7 & (1u << 12))     // BITALG
				    && (ECX7 & (1u << 14))     // VPOPCNTDQ
				    && (ECX7 & (1u << 8))      // GFNI
				    && (ECX7 & (1u << 9))      // VAES
				    && (ECX7 & (1u << 10))     // VPCLMULQDQ
				    && (EBX7 & (1u << 21)))    // IFMA
				{
					features |= CPUFeature::X64_AVX512ICL;
				}
			}
		}

		__cpuid(regs, int(0x80000000u));
		const u32 maxExtLeaf = u32(regs[0]);
		if (maxExtLeaf >= 0x80000001u)
		{
			__cpuidex(regs, int(0x80000001u), 0);
			const u32 ecxExt = u32(regs[2]);
			if (ecxExt & (1u << 5))
			{
				features |= CPUFeature::X64_LZCNT;
			}
		}
	#else
		if (__builtin_cpu_supports("sse3"))
		{
			features |= CPUFeature::X64_SSE3;
		}
		if (__builtin_cpu_supports("ssse3"))
		{
			features |= CPUFeature::X64_SSSE3;
		}
		if (__builtin_cpu_supports("sse4.1"))
		{
			features |= CPUFeature::X64_SSE4_1;
		}
		if (__builtin_cpu_supports("sse4.2"))
		{
			features |= CPUFeature::X64_SSE4_2;
		}
		if (__builtin_cpu_supports("avx"))
		{
			features |= CPUFeature::X64_AVX;
		}
		if (__builtin_cpu_supports("avx2"))
		{
			features |= CPUFeature::X64_AVX2;
		}
		if (__builtin_cpu_supports("fma"))
		{
			features |= CPUFeature::X64_FMA;
		}
		if (__builtin_cpu_supports("bmi"))
		{
			features |= CPUFeature::X64_BMI1;
		}
		if (__builtin_cpu_supports("bmi2"))
		{
			features |= CPUFeature::X64_BMI2;
		}
		if (__builtin_cpu_supports("popcnt"))
		{
			features |= CPUFeature::X64_POPCNT;
		}
		if (__builtin_cpu_supports("lzcnt"))
		{
			features |= CPUFeature::X64_LZCNT;
		}
		if (__builtin_cpu_supports("aes"))
		{
			features |= CPUFeature::X64_AES;
		}
		if (__builtin_cpu_supports("pclmul"))
		{
			features |= CPUFeature::X64_PCLMUL;
		}
		if (__builtin_cpu_supports("gfni"))
		{
			features |= CPUFeature::X64_GFNI;
		}
		if (__builtin_cpu_supports("vaes"))
		{
			features |= CPUFeature::X64_VAES;
		}
		if (__builtin_cpu_supports("vpclmulqdq"))
		{
			features |= CPUFeature::X64_VPCLMULQDQ;
		}
		if (__builtin_cpu_supports("sha"))
		{
			features |= CPUFeature::X64_SHA;
		}
		if (__builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512cd")
		    && __builtin_cpu_supports("avx512bw") && __builtin_cpu_supports("avx512dq")
		    && __builtin_cpu_supports("avx512vl"))
		{
			features |= CPUFeature::X64_AVX512;

			if (__builtin_cpu_supports("avx512vnni") && __builtin_cpu_supports("avx512ifma")
			    && __builtin_cpu_supports("avx512vbmi") && __builtin_cpu_supports("avx512vbmi2")
			    && __builtin_cpu_supports("avx512vpopcntdq")
			    && __builtin_cpu_supports("avx512bitalg") && __builtin_cpu_supports("gfni")
			    && __builtin_cpu_supports("vaes") && __builtin_cpu_supports("vpclmulqdq"))
			{
				features |= CPUFeature::X64_AVX512ICL;
			}
		}
	#endif
#elif P_ARCH_AARCH64
		features |= CPUFeature::ARM_NEON;
#elif P_ARCH_RISCV
	#if defined(P_SIMD_RISCV_V)
		// No portable runtime probe here; fall back to the compile-time target.
		features |= CPUFeature::RISCV_V;
	#elif P_PLATFORM_LINUX
		// Linux reports the 'V' extension in AT_HWCAP bit ('V' - 'A') = 21.
		if (getauxval(AT_HWCAP) & (1ul << 21))
		{
			features |= CPUFeature::RISCV_V;
		}
	#endif
#endif
		return features;
	}
}    // namespace p


#pragma region Platform Misc
namespace p
{
	void PlatformMisc::CreateGuid(Guid& guid)
	{
		static u16 incrementCounter = 0;
		static DateTime initialDateTime;

		DateTime estimatedCurrentDateTime = DateTime::Now();
		if (incrementCounter == 0)
		{
			initialDateTime = estimatedCurrentDateTime;
		}

		// Add sequential bits to ensure sequentially generated guids
		// are unique even if Cycles is wrong
		u32 sequentialBits = static_cast<u32>(incrementCounter);
		++incrementCounter;

		// Add randomness to improve uniqueness across machines
		u32 randBits = Rand() & 0xFFFF;

		guid = Guid(randBits | (sequentialBits << 16), estimatedCurrentDateTime.GetTicks() >> 32,
		    estimatedCurrentDateTime.GetTicks() & 0xffffffff, PlatformMisc::GetCycles());
	}

	u64 PlatformMisc::GetCycles64()
	{
		return Chrono::floor<Chrono::microseconds>(DateTime::Now().GetTime().time_since_epoch())
		    .count();
	}
}    // namespace p
#pragma endregion Platform Misc
