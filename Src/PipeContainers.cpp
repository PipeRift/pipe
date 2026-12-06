// Copyright 2015-2026 Piperift. All Rights Reserved.

#include "PipeContainers.h"


namespace p
{
	BitArray::BitArray(i32 newSize) : size(newSize), bits(CalculateDataSize(newSize), 0ull) {}
	BitArray::BitArray(i32 newSize, bool value)
	    : size(newSize), bits(((size - 1) >> 6) + 1, value ? 0xffffffffffffffffull : 0ull)
	{}
	BitArray::BitArray(const u64* data, i32 newSize)
	    : size{newSize}, bits(data, CalculateDataSize(newSize))
	{}

	BitArray::BitArray(const bool* data, i32 newSize)
	    : size{newSize}, bits(CalculateDataSize(newSize))
	{
		SetFromBools(data, newSize);
	}

	BitArray::BitArray(Arena& arena, i32 newSize)
	    : size(newSize), bits(arena, CalculateDataSize(newSize), 0ull)
	{}
	BitArray::BitArray(Arena& arena, i32 newSize, bool value)
	    : size(newSize)
	    , bits(arena, CalculateDataSize(newSize), value ? 0xffffffffffffffffull : 0ull)
	{}
	BitArray::BitArray(Arena& arena, const u64* data, i32 newSize)
	    : size{newSize}, bits(arena, data, CalculateDataSize(newSize))
	{}

	BitArray::BitArray(Arena& arena, const bool* data, i32 newSize)
	    : size{newSize}, bits(arena, CalculateDataSize(newSize))
	{
		SetFromBools(data, newSize);
	}

	BitArray::BitArray(BitArray&& other) noexcept
	{
		size       = other.size;
		other.size = 0;
		bits       = Move(other.bits);
	}
	BitArray::BitArray(const BitArray& other)
	{
		size = other.size;
		bits = other.bits;
	}
	BitArray& BitArray::operator=(BitArray&& other) noexcept
	{
		size       = other.size;
		other.size = 0;
		bits       = Move(other.bits);
		return *this;
	}
	BitArray& BitArray::operator=(const BitArray& other)
	{
		size = other.size;
		bits = other.bits;
		return *this;
	}

	/** @return true if a bit is set */
	bool BitArray::IsTrue(i32 index) const
	{
		return bits[(index >> 6)] >> (index & 0x0000003f) & 0x00000001;
	}

	void BitArray::SetAllTrue()
	{
		FillBitArray(~0ull);
	}

	void BitArray::SetAllFalse()
	{
		FillBitArray(0ull);
	}

	void BitArray::SetAll(bool value)
	{
		FillBitArray(value ? ~0ull : 0ull);
	}

	void BitArray::SetTrue(i32 index)
	{
		const u64 bitOffset = index & 0x0000003f;    // index % 64
		bits[index >> 6] |= 0x00000001ull << bitOffset;
	}

	void BitArray::SetFalse(i32 index)
	{
		const i32 bitOffset = index & 0x0000003f;    // index % 64
		bits[index >> 6] &= ~(0x00000001ull << bitOffset);
	}

	void BitArray::Set(i32 index, bool value)
	{
		const i32 bitOffset = index & 0x0000003f;    // index % 64
		u64& word           = bits[index >> 6];
		word                = (word & ~(1ull << bitOffset)) | (u64(value) << bitOffset);
	}

	void BitArray::FillBitArray(u64 pattern)
	{
		for (i32 i = 0; i < bits.Size(); ++i)
		{
			bits[i] = pattern;
		}
	}

	void BitArray::Resize(i32 newSize, Shrink shouldShrink)
	{
		size = newSize;
		bits.Resize(((newSize - 1) >> 6) + 1, 0ull, shouldShrink);
	}

	void BitArray::Resize(i32 newSize, bool value, Shrink shouldShrink)
	{
		size = newSize;
		bits.Resize(((newSize - 1) >> 6) + 1, value ? 0xffffffffffffffffull : 0ull, shouldShrink);
	}

	void BitArray::Clear()
	{
		size = 0;
		bits.Clear();
	}

	i32 BitArray::CountSetBits() const
	{
		i32 numSetBits = 0;
		for (i32 i = 0; i < bits.Size(); ++i)
		{
			numSetBits += CountBits(bits[i]);
		}
		return numSetBits;
	}

	void BitArray::SetFromBools(const bool* data, i32 count)
	{
		for (i32 i = 0; i < count; ++i)
		{
			if (data[i])
			{
				SetTrue(i);
			}
		}
	}
}    // namespace p
