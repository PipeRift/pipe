// Copyright 2015-2026 Piperift. All Rights Reserved.
#pragma once

#include "nanobench.h"

#include <PipeContainers.h>

#include <iostream>
#include <string>
#include <vector>


using namespace ankerl;
using namespace p;


namespace
{
	enum class BitArrayScenario
	{
		Full,
		Random80,
		Random60,
		Random40,
		Random20,
		Empty,
	};

	BitArray MakeScenarioBits(BitArrayScenario scenario, i32 size)
	{
		BitArray bits;
		bits.Resize(size, false);

		switch (scenario)
		{
			case BitArrayScenario::Full: {
				for (i32 i = 0; i < size; ++i)
				{
					bits.SetTrue(i);
				}
				break;
			}
			case BitArrayScenario::Empty: break;
			default: {
				const u32 percent = scenario == BitArrayScenario::Random80 ? 80u
				                  : scenario == BitArrayScenario::Random60 ? 60u
				                  : scenario == BitArrayScenario::Random40 ? 40u
				                                                           : 20u;
				u32 state         = 0x12345678u ^ u32(size);
				for (i32 i = 0; i < size; ++i)
				{
					state = state * 1664525u + 1013904223u;
					if (((state >> 16) % 100u) < percent)
					{
						bits.SetTrue(i);
					}
				}
				break;
			}
		}
		return bits;
	}

	enum class BitArrayIteration
	{
		Original,
		Words64,
		ForEachTrueNone,
#if P_SIMD_X64_AVX2_NATIVE
		ForEachTrueAVX2,
#endif
#if P_SIMD_X64_AVX512_NATIVE
		ForEachTrueAVX512,
#endif
#if P_SIMD_ARM_NEON_NATIVE
		ForEachTrueNEON,
#endif
		ForEachFalseNone,
#if P_SIMD_X64_AVX2_NATIVE
		ForEachFalseAVX2,
#endif
#if P_SIMD_X64_AVX512_NATIVE
		ForEachFalseAVX512,
#endif
#if P_SIMD_ARM_NEON_NATIVE
		ForEachFalseNEON,
#endif
		ForEachBitNone,
#if P_SIMD_X64_AVX2_NATIVE
		ForEachBitAVX2,
#endif
#if P_SIMD_X64_AVX512_NATIVE
		ForEachBitAVX512,
#endif
#if P_SIMD_ARM_NEON_NATIVE
		ForEachBitNEON,
#endif
		GetNext,
		TArrayBool,
		VectorBool,
	};

	/** Opaque consumer: prevents optimisation/vectorisation without a call. */
	template<typename T>
	P_FORCEINLINE void Consume(T const& value)
	{
#if P_COMPILER_CLANG || P_COMPILER_GCC
		asm volatile("" : : "r,m"(value) : "memory");
#else
		ankerl::nanobench::doNotOptimizeAway(value);
#endif
	}

	const char* IterationName(BitArrayIteration method)
	{
		switch (method)
		{
			case BitArrayIteration::Original: return "per-bit";
			case BitArrayIteration::Words64: return "ctz";
			case BitArrayIteration::ForEachTrueNone: return "ForEachTrue (None)";
#if P_SIMD_X64_AVX2_NATIVE
			case BitArrayIteration::ForEachTrueAVX2: return "ForEachTrue (AVX2)";
#endif
#if P_SIMD_X64_AVX512_NATIVE
			case BitArrayIteration::ForEachTrueAVX512: return "ForEachTrue (AVX512)";
#endif
#if P_SIMD_ARM_NEON_NATIVE
			case BitArrayIteration::ForEachTrueNEON: return "ForEachTrue (NEON)";
#endif
			case BitArrayIteration::ForEachFalseNone: return "ForEachFalse (None)";
#if P_SIMD_X64_AVX2_NATIVE
			case BitArrayIteration::ForEachFalseAVX2: return "ForEachFalse (AVX2)";
#endif
#if P_SIMD_X64_AVX512_NATIVE
			case BitArrayIteration::ForEachFalseAVX512: return "ForEachFalse (AVX512)";
#endif
#if P_SIMD_ARM_NEON_NATIVE
			case BitArrayIteration::ForEachFalseNEON: return "ForEachFalse (NEON)";
#endif
			case BitArrayIteration::ForEachBitNone: return "ForEachBit (None)";
#if P_SIMD_X64_AVX2_NATIVE
			case BitArrayIteration::ForEachBitAVX2: return "ForEachBit (AVX2)";
#endif
#if P_SIMD_X64_AVX512_NATIVE
			case BitArrayIteration::ForEachBitAVX512: return "ForEachBit (AVX512)";
#endif
#if P_SIMD_ARM_NEON_NATIVE
			case BitArrayIteration::ForEachBitNEON: return "ForEachBit (NEON)";
#endif
			case BitArrayIteration::GetNext: return "while(GetNext)";
			case BitArrayIteration::TArrayBool: return "TArray<bool>";
			case BitArrayIteration::VectorBool: return "std::vector<bool>";
		}
		return "";
	}

	template<bool Expected, details::EBitArraySIMD SIMD>
	i32 SumForEachVariant(const BitArray& bits)
	{
		details::ForEachImpl<Expected, SIMD>(bits.Data(), bits.Size(), [](i32 index)
		{
			Consume(index);
		});
		return 0;
	}

	template<details::EBitArraySIMD SIMD>
	i32 SumForEachBitVariant(const BitArray& bits)
	{
		details::ForEachBitImpl<SIMD, false>(bits.Data(), bits.Size(), [](i32 index, bool value)
		{
			Consume(index + i32(value));
		});
		return 0;
	}

	/** Next set bit strictly after `index`, or NO_INDEX. */
	i32 GetNextTrue(const BitArray& bits, i32 index)
	{
		for (i32 i = index + 1; i < bits.Size(); ++i)
		{
			if (bits.IsTrue(i))
			{
				return i;
			}
		}
		return NO_INDEX;
	}

	i32 SumGetNext(const BitArray& bits)
	{
		for (i32 i = GetNextTrue(bits, NO_INDEX); i != NO_INDEX; i = GetNextTrue(bits, i))
		{
			Consume(i);
		}
		return 0;
	}

	i32 SumOriginal(const BitArray& bits)
	{
		const u64* words = bits.Data();
		for (i32 i = 0; i < bits.Size(); ++i)
		{
			if (((words[i >> 6] >> (i & 63)) & 1ull) != 0)
			{
				Consume(i);
			}
		}
		return 0;
	}

	i32 SumWords64(const BitArray& bits)
	{
		const u64* words    = bits.Data();
		const i32 wordCount = (bits.Size() + 63) >> 6;
		for (i32 word = 0; word < wordCount; ++word)
		{
			u64 wordBits = words[word];
			while (wordBits != 0)
			{
				Consume((word << 6) + CountTrailingZeros(wordBits));
				wordBits &= wordBits - 1;
			}
		}
		return 0;
	}


	const char* DensityLabel(BitArrayScenario scenario)
	{
		switch (scenario)
		{
			case BitArrayScenario::Full: return "100%";
			case BitArrayScenario::Random80: return "80%";
			case BitArrayScenario::Random60: return "60%";
			case BitArrayScenario::Random40: return "40%";
			case BitArrayScenario::Random20: return "20%";
			case BitArrayScenario::Empty: return "0%";
		}
		return "";
	}

	std::string FormatNanos(double ns)
	{
		std::ostringstream stream;
		stream << std::fixed << std::setprecision(1) << ns;
		std::string text = stream.str();

		const size_t dot = text.find('.');
		for (i32 i = i32(dot) - 3; i > 0; i -= 3)
		{
			text.insert(size_t(i), ",");
		}
		return text;
	}

	std::string FormatRelativeSpeed(double value, double base)
	{
		std::ostringstream stream;
		stream << std::fixed << std::setprecision(2) << (base / value) << "x";
		return stream.str();
	}

	std::string PadRight(const std::string& text, size_t width)
	{
		return text + std::string(width - text.size(), ' ');
	}

	std::string PadLeft(const std::string& text, size_t width)
	{
		return std::string(width - text.size(), ' ') + text;
	}

}    // namespace


void RunBitArrayIterationBenchmarks()
{
	constexpr i32 size               = 1048576;
	constexpr size_t benchmarkEpochs = 21;

	const BitArrayScenario scenarios[] = {
	    BitArrayScenario::Full,
	    BitArrayScenario::Random80,
	    BitArrayScenario::Random60,
	    BitArrayScenario::Random40,
	    BitArrayScenario::Random20,
	    BitArrayScenario::Empty,
	};

	std::vector<BitArrayIteration> methods = {
	    BitArrayIteration::Original,
	    BitArrayIteration::Words64,
	    BitArrayIteration::ForEachTrueNone,
	    BitArrayIteration::ForEachFalseNone,
	    BitArrayIteration::ForEachBitNone,
	};
#if P_SIMD_X64_AVX2_NATIVE
	if (HasCPUFeature(CPUFeature::X64_AVX2))
	{
		methods.push_back(BitArrayIteration::ForEachTrueAVX2);
		methods.push_back(BitArrayIteration::ForEachFalseAVX2);
		methods.push_back(BitArrayIteration::ForEachBitAVX2);
	}
#endif
#if P_SIMD_X64_AVX512_NATIVE
	if (HasCPUFeature(CPUFeature::X64_AVX512))
	{
		methods.push_back(BitArrayIteration::ForEachTrueAVX512);
		methods.push_back(BitArrayIteration::ForEachFalseAVX512);
		methods.push_back(BitArrayIteration::ForEachBitAVX512);
	}
#endif
#if P_SIMD_ARM_NEON_NATIVE
	methods.push_back(BitArrayIteration::ForEachTrueNEON);
	methods.push_back(BitArrayIteration::ForEachFalseNEON);
	methods.push_back(BitArrayIteration::ForEachBitNEON);
#endif
	methods.push_back(BitArrayIteration::GetNext);
	methods.push_back(BitArrayIteration::TArrayBool);
	methods.push_back(BitArrayIteration::VectorBool);

	constexpr i32 scenarioCount = sizeof(scenarios) / sizeof(scenarios[0]);
	const i32 methodCount       = i32(methods.size());

	std::vector<i64> results(size_t(scenarioCount) * size_t(methodCount), 0);

	ankerl::nanobench::Bench bench;
	bench.title("Iterate - 1M bits - density sweep").epochs(benchmarkEpochs).output(nullptr);

	for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
	{
		const BitArray bits = MakeScenarioBits(scenarios[scenarioIndex], size);
		std::vector<bool> booleans(size);
		for (i32 i = 0; i < size; ++i)
		{
			booleans[size_t(i)] = bits.IsTrue(i);
		}

		TArray<bool> boolArray;
		boolArray.Resize(size, false);
		for (i32 i = 0; i < size; ++i)
		{
			boolArray[i] = booleans[size_t(i)];
		}

		for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
		{
			const BitArrayIteration method = methods[methodIndex];
			bench.run(IterationName(method), [&bits, &booleans, &boolArray, method]
			{
				switch (method)
				{
					case BitArrayIteration::Original:
						ankerl::nanobench::doNotOptimizeAway(SumOriginal(bits));
						break;
					case BitArrayIteration::Words64:
						ankerl::nanobench::doNotOptimizeAway(SumWords64(bits));
						break;
					case BitArrayIteration::ForEachTrueNone:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<true, details::EBitArraySIMD::None>(bits));
						break;
#if P_SIMD_X64_AVX2_NATIVE
					case BitArrayIteration::ForEachTrueAVX2:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<true, details::EBitArraySIMD::AVX2>(bits));
						break;
#endif
#if P_SIMD_X64_AVX512_NATIVE
					case BitArrayIteration::ForEachTrueAVX512:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<true, details::EBitArraySIMD::AVX512>(bits));
						break;
#endif
#if P_SIMD_ARM_NEON_NATIVE
					case BitArrayIteration::ForEachTrueNEON:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<true, details::EBitArraySIMD::NEON>(bits));
						break;
#endif
					case BitArrayIteration::ForEachFalseNone:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<false, details::EBitArraySIMD::None>(bits));
						break;
#if P_SIMD_X64_AVX2_NATIVE
					case BitArrayIteration::ForEachFalseAVX2:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<false, details::EBitArraySIMD::AVX2>(bits));
						break;
#endif
#if P_SIMD_X64_AVX512_NATIVE
					case BitArrayIteration::ForEachFalseAVX512:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<false, details::EBitArraySIMD::AVX512>(bits));
						break;
#endif
#if P_SIMD_ARM_NEON_NATIVE
					case BitArrayIteration::ForEachFalseNEON:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachVariant<false, details::EBitArraySIMD::NEON>(bits));
						break;
#endif
					case BitArrayIteration::ForEachBitNone:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachBitVariant<details::EBitArraySIMD::None>(bits));
						break;
#if P_SIMD_X64_AVX2_NATIVE
					case BitArrayIteration::ForEachBitAVX2:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachBitVariant<details::EBitArraySIMD::AVX2>(bits));
						break;
#endif
#if P_SIMD_X64_AVX512_NATIVE
					case BitArrayIteration::ForEachBitAVX512:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachBitVariant<details::EBitArraySIMD::AVX512>(bits));
						break;
#endif
#if P_SIMD_ARM_NEON_NATIVE
					case BitArrayIteration::ForEachBitNEON:
						ankerl::nanobench::doNotOptimizeAway(
						    SumForEachBitVariant<details::EBitArraySIMD::NEON>(bits));
						break;
#endif
					case BitArrayIteration::GetNext:
						ankerl::nanobench::doNotOptimizeAway(SumGetNext(bits));
						break;
					case BitArrayIteration::TArrayBool: {
						i32 index = 0;
						for (bool value : boolArray)
						{
							if (value)
							{
								Consume(index);
							}
							++index;
						}
						break;
					}
					case BitArrayIteration::VectorBool: {
						i32 index = 0;
						for (bool value : booleans)
						{
							if (value)
							{
								Consume(index);
							}
							++index;
						}
						break;
					}
				}
			});

			const double ns =
			    bench.results().back().average(ankerl::nanobench::Result::Measure::elapsed) * 1e9;
			results[size_t(scenarioIndex) * size_t(methodCount) + size_t(methodIndex)] =
			    i64(ns + 0.5);
		}
	}

	std::vector<std::string> densityLabels;
	for (BitArrayScenario scenario : scenarios)
	{
		densityLabels.push_back(DensityLabel(scenario));
	}

	auto cells = std::vector<std::vector<std::string>>(
	    size_t(methodCount), std::vector<std::string>(size_t(scenarioCount)));
	auto deltas = std::vector<std::vector<std::string>>(
	    size_t(methodCount), std::vector<std::string>(size_t(scenarioCount)));

	size_t methodWidth = std::string("method").size();
	for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
	{
		methodWidth =
		    std::max(methodWidth, std::string(IterationName(methods[methodIndex])).size());
	}

	std::vector<size_t> columnWidths(static_cast<size_t>(scenarioCount), 0);
	for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
	{
		columnWidths[size_t(scenarioIndex)] = densityLabels[size_t(scenarioIndex)].size();
	}

	std::vector<double> values(
	    static_cast<size_t>(methodCount) * static_cast<size_t>(scenarioCount));
	for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
	{
		for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
		{
			const i64 ns =
			    results[size_t(scenarioIndex) * size_t(methodCount) + size_t(methodIndex)];
			values[size_t(methodIndex) * size_t(scenarioCount) + size_t(scenarioIndex)] =
			    double(ns);

			cells[size_t(methodIndex)][size_t(scenarioIndex)] = FormatNanos(double(ns));
			columnWidths[size_t(scenarioIndex)] = std::max(columnWidths[size_t(scenarioIndex)],
			    cells[size_t(methodIndex)][size_t(scenarioIndex)].size());
		}
	}

	// The while(GetNext) loop is the original API and the reference speed.
	i32 referenceIndex = 0;
	for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
	{
		if (methods[methodIndex] == BitArrayIteration::GetNext)
		{
			referenceIndex = methodIndex;
			break;
		}
	}

	for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
	{
		for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
		{
			const double base =
			    values[size_t(referenceIndex) * size_t(scenarioCount) + size_t(scenarioIndex)];
			const double value =
			    values[size_t(methodIndex) * size_t(scenarioCount) + size_t(scenarioIndex)];
			deltas[size_t(methodIndex)][size_t(scenarioIndex)] = FormatRelativeSpeed(value, base);
			columnWidths[size_t(scenarioIndex)] = std::max(columnWidths[size_t(scenarioIndex)],
			    deltas[size_t(methodIndex)][size_t(scenarioIndex)].size());
		}
	}

	std::cout << "\n| " << PadRight("method", methodWidth) << " |";
	for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
	{
		std::cout << " "
		          << PadLeft(
		                 densityLabels[size_t(scenarioIndex)], columnWidths[size_t(scenarioIndex)])
		          << " |";
	}
	std::cout << "\n| " << std::string(methodWidth, '-') << " |";
	for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
	{
		std::cout << " " << std::string(columnWidths[size_t(scenarioIndex)], '-') << ":|";
	}
	std::cout << "\n";

	for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
	{
		std::cout << "| " << PadRight(IterationName(methods[methodIndex]), methodWidth) << " |";
		for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
		{
			std::cout << " "
			          << PadLeft(cells[size_t(methodIndex)][size_t(scenarioIndex)],
			                 columnWidths[size_t(scenarioIndex)])
			          << " |";
		}
		std::cout << "\n";
	}

	methodWidth = std::max(methodWidth, std::string("original speed").size());
	std::cout << "\n| " << PadRight("original speed", methodWidth) << " |";
	for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
	{
		std::cout << " "
		          << PadLeft(
		                 densityLabels[size_t(scenarioIndex)], columnWidths[size_t(scenarioIndex)])
		          << " |";
	}
	std::cout << "\n| " << std::string(methodWidth, '-') << " |";
	for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
	{
		std::cout << " " << std::string(columnWidths[size_t(scenarioIndex)], '-') << ":|";
	}
	std::cout << "\n";

	for (i32 methodIndex = 0; methodIndex < methodCount; ++methodIndex)
	{
		std::cout << "| " << PadRight(IterationName(methods[methodIndex]), methodWidth) << " |";
		for (i32 scenarioIndex = 0; scenarioIndex < scenarioCount; ++scenarioIndex)
		{
			std::cout << " "
			          << PadLeft(deltas[size_t(methodIndex)][size_t(scenarioIndex)],
			                 columnWidths[size_t(scenarioIndex)])
			          << " |";
		}
		std::cout << "\n";
	}
}
