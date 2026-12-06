// Copyright 2015-2026 Piperift. All Rights Reserved.

#pragma once

#include "Fwd/PipeContainers.h"
#include "Pipe/Core/Checks.h"
#include "Pipe/Core/Function.h"
#include "Pipe/Core/Hash.h"
#include "Pipe/Core/Utility.h"
#include "PipeAlgorithms.h"
#include "PipeMath.h"
#include "PipeMemory.h"
#include "PipePlatform.h"

#include <initializer_list>
#include <iterator>

#if P_SIMD_X64_AVX2_NATIVE
	#include <immintrin.h>
#endif

#if P_SIMD_ARM_NEON_NATIVE
	#include <arm_neon.h>
#endif


namespace p
{
	enum class Shrink
	{
		No  = 0,
		Yes = 1
	};


	////////////////////////////////
	// RANGES
	//

	template<typename Type>
	struct TArrayIterator
	{
		using iterator_concept  = std::contiguous_iterator_tag;
		using iterator_category = std::random_access_iterator_tag;
		using value_type        = Type;
		using difference_type   = i32;
		using pointer           = Type*;
		using reference         = Type&;

		using ContainerType = IArray<Type>;

		template<typename OtherType>
		friend struct TArrayIterator;


	private:
		Type* ptr = nullptr;
#if P_DEBUG
		const ContainerType* range = nullptr;
#endif

	public:
		constexpr TArrayIterator() = default;
		constexpr TArrayIterator(Type* ptr, const ContainerType* range) noexcept
		    : ptr(ptr)
#if P_DEBUG
		    , range(range)
#endif
		{}

		constexpr TArrayIterator(const TArrayIterator& other)
		    : ptr(other.ptr)
#if P_DEBUG
		    , range(other.range)
#endif
		{}
		TArrayIterator& operator=(const TArrayIterator& other)
		{
			ptr = other.ptr;
#if P_DEBUG
			range = other.range;
#endif
			return *this;
		}

		constexpr Type* GetPtr() const
		{
			return ptr;
		}

		constexpr Type& operator*() const noexcept
		{
			Verify();
			return *ptr;
		}

		constexpr Type* operator->() const noexcept
		{
			Verify();
			return ptr;
		}

		constexpr TArrayIterator& operator++() noexcept
		{
			VerifyOffset(1);
			++ptr;
			return *this;
		}

		constexpr TArrayIterator operator++(int) noexcept
		{
			TArrayIterator tmp = *this;
			++*this;
			return tmp;
		}

		constexpr TArrayIterator& operator--() noexcept
		{
			VerifyOffset(-1);
			--ptr;
			return *this;
		}

		constexpr TArrayIterator operator--(int) noexcept
		{
			TArrayIterator tmp = *this;
			--*this;
			return tmp;
		}

		constexpr TArrayIterator& operator+=(const i32 offset) noexcept
		{
			VerifyOffset(offset);
			ptr += offset;
			return *this;
		}

		constexpr TArrayIterator operator+(const i32 offset) const noexcept
		{
			TArrayIterator tmp = *this;
			tmp += offset;
			return tmp;
		}

		friend constexpr TArrayIterator operator+(const i32 offset, TArrayIterator next) noexcept
		{
			next += offset;
			return next;
		}

		constexpr TArrayIterator& operator-=(const i32 offset) noexcept
		{
			return *this += -offset;
		}

		constexpr TArrayIterator operator-(const i32 offset) const noexcept
		{
			TArrayIterator tmp = *this;
			tmp -= offset;
			return tmp;
		}

		constexpr i32 operator-(const TArrayIterator& rhs) const noexcept
		{
			VerifyRange(rhs);
			return ptr - rhs.ptr;
		}

		constexpr Type& operator[](const i32 offset) const noexcept
		{
			return ptr[offset];
		}

		constexpr bool operator==(const TArrayIterator& rhs) const noexcept
		{
			VerifyRange(rhs);
			return ptr == rhs.ptr;
		}

		constexpr auto operator<=>(const TArrayIterator& rhs) const noexcept
		{
			VerifyRange(rhs);
			return ptr <=> rhs.ptr;
		}

		constexpr operator TArrayIterator<const Type>&() requires IsMutable<Type>
		{
			return *reinterpret_cast<TArrayIterator<const Type>*>(this);
		}
		constexpr operator const TArrayIterator<const Type>&() const requires IsMutable<Type>
		{
			return *reinterpret_cast<TArrayIterator<const Type>*>(this);
		}

		constexpr operator Type*() const
		{
			return ptr;
		}


	private:
		constexpr void Verify() const
		{
#if P_DEBUG
			P_CheckMsg(ptr, "Iterator is null");
			P_CheckMsg(range->Data() <= ptr && ptr <= (range->Data() + range->Size()),
			    "Iterator is out of range");
#endif
		}

		constexpr void VerifyOffset(const i32 offset) const noexcept
		{
#if P_DEBUG
			P_CheckMsg(offset == 0 || ptr, "Can not seek value-initialized iterator");
			if (offset < 0)
			{
				P_CheckMsg(
				    offset >= range->Data() - ptr, "Can not seek iterator before range begin");
			}
			else if (offset > 0)
			{
				P_CheckMsg(offset <= (range->Data() + range->Size()) - ptr,
				    "Can not seek iterator after range end");
			}
#else
			(void)offset;
#endif
		}

		constexpr void VerifyRange(const TArrayIterator& rhs) const noexcept
		{
#if P_DEBUG
			P_CheckMsg(range == rhs.range, "Iterators dont share the same range");
#else
			(void)rhs;
#endif
		}
	};

	template<typename Type>
	struct TReverseArrayIterator : public TArrayIterator<Type>
	{
	public:
		using Super = TArrayIterator<Type>;
		using Super::Super;    // Get constructors from ArrayIterator


		constexpr TReverseArrayIterator& operator++() noexcept
		{
			return Super::operator--();
		}

		constexpr TReverseArrayIterator operator++(int) noexcept
		{
			TReverseArrayIterator tmp = *this;
			++*this;
			return tmp;
		}

		constexpr TReverseArrayIterator& operator--() noexcept
		{
			return Super::operator++();
		}

		constexpr TReverseArrayIterator operator--(int) noexcept
		{
			TReverseArrayIterator tmp = *this;
			--*this;
			return tmp;
		}

		constexpr TReverseArrayIterator& operator+=(const i32 offset) noexcept
		{
			return Super::operator-=(offset);
		}

		constexpr TReverseArrayIterator operator+(const i32 offset) const noexcept
		{
			return Super::operator-(offset);
		}

		friend constexpr TReverseArrayIterator operator+(
		    const i32 offset, TReverseArrayIterator next) noexcept
		{
			return Super::operator-(offset, next);
		}

		constexpr TReverseArrayIterator& operator-=(const i32 offset) noexcept
		{
			return Super::operator+=(offset);
		}

		constexpr TReverseArrayIterator operator-(const i32 offset) const noexcept
		{
			return Super::operator+(offset);
		}

		constexpr i32 operator-(const TReverseArrayIterator& rhs) const noexcept
		{
			return Super::operator+(rhs);
		}
	};


	/** Containers inheriting IArray point to a contiguous list of elements of a type.
	 * NOTE: Memory might or might not be owned depending on the container itself.
	 */
	template<typename Type>
	struct IArray
	{
		using Iterator             = TArrayIterator<Type>;
		using ConstIterator        = TArrayIterator<const Type>;
		using ReverseIterator      = TReverseArrayIterator<Type>;
		using ConstReverseIterator = TReverseArrayIterator<const Type>;

		using ItemType = Type;

	protected:
		Type* data = nullptr;
		i32 size   = 0;


		// Do not use IArray as a container itself. See TView, TArray and TArray.
		constexpr IArray() = default;

	public:
		constexpr Type* Data() const
		{
			return data;
		}

		constexpr i32 Size() const
		{
			return size;
		}

		constexpr Type* EndData() const
		{
			return data + size;
		}

		constexpr bool IsEmpty() const
		{
			return size == 0;
		}

		constexpr bool IsValidIndex(i32 index) const
		{
			return index >= 0 && index < size;
		}
		constexpr bool IsValidIndex(u32 index) const
		{
			return index < u32(size);
		}
		constexpr bool IsValidIndexRange(i32 index, i32 count) const
		{
			return index >= 0 && (index + count) <= size;
		}

		constexpr i32 GetMemorySize() const
		{
			return size * sizeof(Type);
		}

		/// @returns a pointer to an element given a valid index, otherwise null
		constexpr Type* At(i32 index) const
		{
			return IsValidIndex(index) ? data + index : nullptr;
		}

		/**
		 * Array bracket operator. Returns reference to element at give index.
		 * @returns reference to indexed element.
		 */
		constexpr Type& operator[](i32 index) const
		{
			P_Check(IsValidIndex(index));
			return data[index];
		}

		constexpr operator IArray<const Type>&() requires(IsMutable<Type>)
		{
			return *reinterpret_cast<IArray<const Type>*>(this);
		}
		constexpr operator const IArray<const Type>&() const requires(IsMutable<Type>)
		{
			return *reinterpret_cast<const IArray<const Type>*>(this);
		}


#pragma region Sort
		void Swap(i32 firstIdx, i32 secondIdx)
		{
			if (IsValidIndex(firstIdx) && IsValidIndex(secondIdx) && firstIdx != secondIdx)
			{
				SwapUnsafe(firstIdx, secondIdx);
			}
		}

		void Swap(i32 firstIdx, i32 secondIdx, i32 count)
		{
			// Check that ranges fit inside the array and don't overlap
			if (IsValidIndexRange(firstIdx, count) && IsValidIndexRange(secondIdx, count)
			    && (firstIdx >= (secondIdx + count) || secondIdx >= (firstIdx + count)))
			{
				SwapUnsafe(firstIdx, secondIdx, count);
			}
		}

		void SwapUnsafe(i32 firstIdx, i32 secondIdx)
		{
			p::Swap(data[firstIdx], data[secondIdx]);
		}

		void SwapUnsafe(i32 firstIdx, i32 secondIdx, i32 count)
		{
			for (i32 i = 0; i < count; ++i)
			{
				p::Swap(data[firstIdx + i], data[secondIdx + i]);
			}
		}

		constexpr i32 Rotate(i32 num)
		{
			if (IsEmpty())
			{
				return 0;
			}
			num %= Size();
			if (num == 0)
			{
				return num;
			}
			else if (num < 0)
			{
				num += Size();
			}

			auto mid = begin() + num;
			std::reverse(begin(), mid);
			std::reverse(mid, end());
			std::reverse(begin(), end());
			return num;
		}

		template<typename Predicate>
		void Sort(Predicate predicate)
		{
			p::Sort(data, size, predicate);
		}

		void Sort()
		{
			Sort(TLess<Type>());
		}

		template<typename Predicate>
		void SortRange(i32 firstIdx, i32 count, Predicate predicate)
		{
			const i32 maxSize = Size() - firstIdx;
			p::Sort(data + firstIdx, Min(count, maxSize), TLess<Type>());
		}

		void SortRange(i32 firstIdx, i32 count)
		{
			SortRange(firstIdx, count, TLess<Type>());
		}

		void Shuffle()
		{
			const i32 LastIndex = Size() - 1;
			for (i32 i = 0; i <= LastIndex; ++i)
			{
				const i32 Index = Random(i, LastIndex);
				if (i != Index)
				{
					Swap(i, Index);
				}
			}
		}

		void ShuffleRange(i32 firstIdx, i32 count)
		{
			count               = Min(count, Size() - firstIdx);    // Make sure count is in bounds
			const i32 LastIndex = firstIdx + count;
			for (i32 i = firstIdx; i <= LastIndex; ++i)
			{
				const i32 Index = Random(i, LastIndex);
				if (i != Index)
				{
					Swap(i, Index);
				}
			}
		}
#pragma endregion Sort


#pragma region Search
		template<typename T = Type>
		Iterator FindIt(const T& value) const
		{
			for (Type *p = data, *end = data + size; p != end; ++p)
			{
				if (*p == value)
				{
					return {p, this};
				}
			}
			return end();
		}

		Iterator FindItIf(TFunction<bool(const Type&)> cb) const
		{
			for (Type *p = data, *end = data + size; p != end; ++p)
			{
				if (cb(*p))
				{
					return {p, this};
				}
			}
			return end();
		}

		template<typename T = Type>
		i32 FindIndex(const T& value) const
		{
			ConstIterator found = FindIt(value);
			if (found != end())
			{
				return i32(found - begin());
			}
			return NO_INDEX;
		}

		i32 FindIndexIf(TFunction<bool(const Type&)> cb) const
		{
			ConstIterator found = FindItIf(Move(cb));
			if (found != end())
			{
				return i32(found - begin());
			}
			return NO_INDEX;
		}

		template<typename T = Type>
		Type* Find(const T& value) const
		{
			Iterator it = FindIt(value);
			return it != end() ? &*it : nullptr;
		}

		Type* FindIf(TFunction<bool(const Type&)> cb) const
		{
			Iterator it = FindItIf(Move(cb));
			return it != end() ? &*it : nullptr;
		}

		template<typename T = Type>
		Type& FindRef(const T& value) const
		{
			Iterator it = FindIt(value);
			P_Check(it != end());
			return *it;
		}

		Type& FindRefIf(TFunction<bool(const Type&)> cb) const
		{
			Iterator it = FindItIf(Move(cb));
			P_Check(it != end());
			return *it;
		}

		/**
		 * Finds the index of the first element that has a value greater than or equivalent to a
		 * specified value.
		 *
		 * @param sortPredicate used to sort the array. Default: a < b
		 * @return the furthermost iterator i in the range [first, last) such that
		 * for any iterator j in the range [first, i) the following corresponding
		 * condition holds: sortPredicate(*j, value) == false.
		 *
		 * Complexity: worst O(log(n)) | best O(1)
		 */
		template<typename Value, typename SortPredicate = TLess<>>
		i32 LowerBound(const Value& value, SortPredicate sortPredicate = {}) const
		{
			return p::LowerBound(Data(), 0, Size(), value, sortPredicate);
		}

		/**
		 * Finds the index of the first element that has a value that is greater than a
		 * specified value.
		 *
		 * @param sortPredicate used to sort the array. Default: a < b
		 * @return the furthermost iterator i in the range [first, last) such that
		 * for any iterator j in the range [first, i) the following corresponding
		 * condition holds: sortPredicate(value, *j) == false.
		 *
		 * Complexity: worst O(log(n)) | best O(1)
		 */
		template<typename Value, typename SortPredicate = TLess<>>
		i32 UpperBound(const Value& value, SortPredicate sortPredicate = {}) const
		{
			return p::UpperBound(Data(), 0, Size(), value, sortPredicate);
		}

		template<typename Value, typename SortPredicate = TLess<>>
		i32 FindSorted(const Value& value, SortPredicate sortPredicate = {}) const
		{
			return p::BinarySearch(Data(), 0, Size(), value, sortPredicate);
		}

		template<typename Value>
		i32 FindSortedMax(const Value& max, bool included = false) const
		{
			return p::FindSortedMax(Data(), 0, Size(), max, included);
		}

		template<typename Value>
		i32 FindSortedMin(const Value& min, bool included = false) const
		{
			return p::FindSortedMin(Data(), 0, Size(), min, included);
		}

		bool Contains(const Type& value) const
		{
			return FindIt(value) != end();
		}

		bool ContainsIf(TFunction<bool(const Type&)> cb) const
		{
			return FindItIf(Move(cb)) != end();
		}

		template<typename Value, typename SortPredicate = TLess<>>
		bool ContainsSorted(const Value& value, SortPredicate sortPredicate = {}) const
		{
			return FindSorted(value, sortPredicate) != NO_INDEX;
		}

		constexpr const Type* Max()
		{
			const Type* latestMax = nullptr;
			if (size > 0)
			{
				latestMax = &data[0];
				for (i32 i = 1; i < size; ++i)
				{
					const Type& value = data[i];
					if (value > *latestMax)
					{
						latestMax = &value;
					}
				}
			}
			return latestMax;
		}

		constexpr const Type* Min()
		{
			const Type* latestMin = nullptr;
			if (size > 0)
			{
				latestMin = &data[0];
				for (i32 i = 1; i < size; ++i)
				{
					const Type& value = data[i];
					if (value < *latestMin)
					{
						latestMin = &value;
					}
				}
			}
			return latestMin;
		}
#pragma endregion Search


#pragma region Subviews
		constexpr Type& First() const;
		constexpr Type& Last() const;

		constexpr TView<Type> FirstUnsafe(i32 n) const;
		constexpr TView<Type> First(i32 n) const;
		constexpr TView<Type> LastUnsafe(i32 n) const;
		constexpr TView<Type> Last(i32 n) const;
		constexpr TView<Type> SliceUnsafe(i32 offset, i32 n) const;
		constexpr TView<Type> Slice(i32 offset, i32 n) const;
#pragma endregion Subviews


		template<typename OtherType>
		bool operator==(const IArray<OtherType>& other) const
		{
			if (size != other.size || IsEmpty())
			{
				return false;
			}

			for (i32 i = 0; i < size; ++i)
			{
				if (data[i] != other[i])
				{
					return false;
				}
			}
			return true;
		}


		template<typename Callback>
		void Each(Callback cb) const
		{
			for (i32 i = 0; i < size; ++i)
			{
				cb(data[i]);
			}
		}

		template<typename Callback>
		void EachReverse(Callback cb) const
		{
			for (i32 i = size - 1; i >= 0; --i)
			{
				cb(data[i]);
			}
		}

		constexpr Iterator begin() const
		{
			return Iterator(data, this);
		};
		constexpr Iterator end() const
		{
			return Iterator(data + size, this);
		};

		constexpr ReverseIterator rbegin() const
		{
			return ReverseIterator(end());
		};
		constexpr ReverseIterator rend() const
		{
			return ReverseIterator(begin());
		};

		constexpr ConstIterator cbegin() const
		{
			return begin();
		};
		constexpr ConstIterator cend() const
		{
			return end();
		};
		constexpr ConstReverseIterator crbegin() const
		{
			return rbegin();
		};
		constexpr ConstReverseIterator crend() const
		{
			return rend();
		};
	};


	////////////////////////////////
	// ARRAYS
	//

	/** An Array contains a dynamic list of elements stored in a single block of memory.
	 * @param Type of the elements stored in the array
	 * @param InlineCapacity (default 0) refers to the maximum size to which data will be stored
	 * inside the array itself (instead of allocated)
	 */
	template<typename Type, u32 InlineCapacity>
	struct TArray : public IArray<Type>
	{
		using Super = IArray<Type>;

	public:
		template<typename OtherType, u32 OtherInlineCapacity>
		friend struct TArray;

		static constexpr i32 inlineCapacity = InlineCapacity;

		i32 capacity = 0;
		Arena* arena = &p::GetCurrentArena();
		mutable TTypeAsBytesArray<Type, InlineCapacity>
		    inlineBuffer;    // Unused with 0 InlineCapacity


#pragma region Constructors
	public:
		constexpr TArray() = default;
		constexpr TArray(i32 initialSize)
		{
			Assign(initialSize);
		}
		constexpr TArray(i32 initialSize, const Type& value)
		{
			Assign(initialSize, value);
		}
		constexpr TArray(std::initializer_list<Type> initList)
		{
			Assign(Move(initList));
		}
		template<typename It>
		constexpr TArray(const It& beginIt, const It& endIt)
		{
			Append(beginIt, endIt);
		}
		TArray(const Type* data, i32 sizeNum)
		{
			Assign(data, sizeNum);
		}
		TArray(const Type* first, const Type* last)
		{
			Assign(first, std::distance(first, last));
		}

		explicit constexpr TArray(Arena& arena) : arena{&arena} {}
		constexpr TArray(Arena& arena, i32 initialSize) : arena{&arena}
		{
			Assign(initialSize);
		}
		constexpr TArray(Arena& arena, i32 initialSize, const Type& value) : arena{&arena}
		{
			Assign(initialSize, value);
		}
		constexpr TArray(Arena& arena, std::initializer_list<Type> initList) : arena{&arena}
		{
			Assign(Move(initList));
		}
		template<typename It>
		constexpr TArray(Arena& arena, const It& beginIt, const It& endIt) : arena{&arena}
		{
			Append(beginIt, endIt);
		}
		TArray(Arena& arena, const Type* data, i32 sizeNum) : arena{&arena}
		{
			Assign(data, sizeNum);
		}
		TArray(Arena& arena, const Type* first, const Type* last) : arena{&arena}
		{
			Assign(first, std::distance(first, last));
		}

		template<u32 OtherInlineCapacity>
		TArray(TArray<Type, OtherInlineCapacity>&& other)
		{
			MoveFrom(p::Fwd<TArray<Type, OtherInlineCapacity>>(other));
		}
		template<u32 OtherInlineCapacity>
		TArray<Type, InlineCapacity>& operator=(TArray<Type, OtherInlineCapacity>&& other)
		{
			if (this != (void*)&other)
			{
				MoveFrom(p::Fwd<TArray<Type, OtherInlineCapacity>>(other));
			}
			return *this;
		}
		TArray(const TArray& other)
		{
			CopyFrom(other);
		}
		TArray& operator=(const TArray& other)
		{
			if (this != (void*)&other)
			{
				CopyFrom(other);
			}
			return *this;
		}
		TArray(const IArray<const Type>& other)
		{
			CopyFrom(other);
		}
		TArray& operator=(const IArray<const Type>& other)
		{
			if (this != (void*)&other)
			{
				CopyFrom(other);
			}
			return *this;
		}
		~TArray()
		{
			Clear(Shrink::Yes);
		}
#pragma endregion Constructors


#pragma region Insertions
	public:
		i32 Add()
		{
			const i32 firstIdx = Super::size;
			AddUninitialized(1);
			new (Super::data + firstIdx) Type();
			return firstIdx;
		}
		i32 Add(Type&& value)
		{
			const i32 firstIdx = Super::size;
			AddUninitialized(1);
			new (Super::data + firstIdx) Type(p::Fwd<Type>(value));
			return firstIdx;
		}
		i32 Add(const Type& value)
		{
			const i32 firstIdx = Super::size;
			AddUninitialized(1);
			new (Super::data + firstIdx) Type(value);
			return firstIdx;
		}
		inline Type& AddRef()
		{
			const i32 idx = Add();
			return Super::data[idx];
		}
		inline Type& AddRef(Type&& value)
		{
			const i32 idx = Add(p::Fwd<Type>(value));
			return Super::data[idx];
		}
		inline Type& AddRef(const Type& value)
		{
			const i32 idx = Add(value);
			return Super::data[idx];
		}

		template<typename SortPredicate = TLess<Type>>
		i32 AddSorted(Type&& item, SortPredicate sortPredicate = {})
		{
			const i32 index = Super::LowerBound(item, sortPredicate);
			if (index != NO_INDEX)
			{
				Insert(index, Move(item));
				return index;
			}
			return Add(Move(item));
		}

		template<typename SortPredicate = TLess<Type>>
		i32 AddSorted(const Type& item, SortPredicate sortPredicate = {})
		{
			const i32 index = Super::LowerBound(item, sortPredicate);
			if (index != NO_INDEX)
			{
				Insert(index, item);
				return index;
			}
			return Add(item);
		}

		i32 AddUnique(const Type& value)
		{
			const i32 found = Super::FindIndex(value);
			if (found == NO_INDEX)
			{
				return Add(value);
			}
			return found;
		}

		/** Finds or adds an element in a sorted array.
		 * Much more efficient that AddUnique (but must be sorted).
		 * NOTE: Undefined behavior on unsorted arrays!
		 * @param value to find or add
		 * @param sortPredicate used to sort the array
		 * @param insertSorted when true(default) inserts element sorted
		 * @return index, added
		 */
		template<typename SortPredicate = TLess<Type>>
		i32 AddUniqueSorted(const Type& value, SortPredicate sortPredicate = {},
		    bool* outAdded = nullptr, bool insertSorted = true)
		{
			const i32 index = Super::LowerBound(value, sortPredicate);
			if (index != NO_INDEX)
			{
				if (!sortPredicate(value, Super::data[index]))    // Equal check, found element
				{
					if (outAdded)
					{
						*outAdded = false;
					}
					return index;
				}
				else if (insertSorted)
				{
					Insert(index, value);
					if (outAdded)
					{
						*outAdded = true;
					}
					return index;
				}
			}

			if (outAdded)
			{
				*outAdded = true;
			}
			return Add(value);
		}

		template<typename SortPredicate = TLess<Type>>
		i32 AddUniqueSorted(Type&& value, SortPredicate sortPredicate = {},
		    bool* outAdded = nullptr, bool insertSorted = true) requires(Hashable<Type>)
		{
			const i32 index = Super::LowerBound(value, sortPredicate);
			if (index != NO_INDEX)
			{
				if (!sortPredicate(value, Super::data[index]))    // Equal check, found element
				{
					if (outAdded)
					{
						*outAdded = false;
					}
					return index;
				}
				else if (insertSorted)
				{
					Insert(index, p::Fwd<Type>(value));
					if (outAdded)
					{
						*outAdded = true;
					}
					return index;
				}
			}

			if (outAdded)
			{
				*outAdded = true;
			}
			return Add(p::Fwd<Type>(value));
		}

		void Append(i32 count)
		{
			const i32 firstIdx = Super::size;
			AddUninitialized(count);
			ConstructItems(Super::data + firstIdx, count);
		}
		void Append(i32 count, const Type& value)
		{
			const i32 firstIdx = Super::size;
			AddUninitialized(count);
			ConstructItems(Super::data + firstIdx, count, value);
		}
		void Append(const Type* values, i32 count)
		{
			const i32 firstIdx = Super::size;
			AddUninitialized(count);
			CopyConstructItems(Super::data + firstIdx, count, values);
		}
		void Append(const IArray<const Type>& values)
		{
			Append(values.Data(), values.Size());
		}
		void Append(std::initializer_list<Type> initList)
		{
			const i32 count    = i32(initList.size());
			const i32 firstIdx = Super::size;
			AddUninitialized(count);
			MoveOrCopyConstructItems(Super::data + firstIdx, count, initList.begin());
		}
		template<typename It>
		void Append(const It& beginIt, const It& endIt)
		{
			ReserveMore(std::distance(beginIt, endIt));
			for (It it = beginIt; it != endIt; ++it)
			{
				Add(*it);
			}
		}

		void Assign(i32 count)
		{
			Clear(Shrink::No);
			Reserve(count);
			Super::size = count;
			ConstructItems(Super::data, count);
		}
		void Assign(i32 count, const Type& value)
		{
			Clear(Shrink::No);
			Reserve(count);
			Super::size = count;
			ConstructItems(Super::data, count, value);
		}
		void Assign(const Type* values, i32 count)
		{
			Clear(Shrink::No);
			Reserve(count);
			Super::size = count;
			CopyConstructItems(Super::data, count, values);
		}
		void Assign(const IArray<const Type>& values)
		{
			CopyFrom(values);
		}
		template<i32 OtherInlineCapacity>
		void Assign(TArray<Type, OtherInlineCapacity>&& values) requires(IsMutable<Type>)
		{
			MoveFrom(p::Fwd<TArray<Type, OtherInlineCapacity>>(values));
		}
		void Assign(std::initializer_list<Type> initList)
		{
			Assign(initList.begin(), i32(initList.size()));
		}

		void Insert(i32 atIndex)
		{
			InsertUninitialized(atIndex, 1);
			new (Super::data + atIndex) Type();
		}
		void Insert(i32 atIndex, Type&& value)
		{
			InsertUninitialized(atIndex, 1);
			new (Super::data + atIndex) Type(p::Fwd<Type>(value));
		}
		void Insert(i32 atIndex, const Type& value)
		{
			InsertUninitialized(atIndex, 1);
			new (Super::data + atIndex) Type(value);
		}
		void Insert(i32 atIndex, i32 count, const Type& value)
		{
			InsertUninitialized(atIndex, count);
			ConstructItems(Super::data + atIndex, count, value);
		}
		void Insert(i32 atIndex, const Type* values, i32 count)
		{
			InsertUninitialized(atIndex, count);
			CopyConstructItems(Super::data + atIndex, count, values);
		}
		void Insert(i32 atIndex, const IArray<Type>& values)
		{
			Insert(atIndex, values.Data(), values.Size());
		}

		Type& InsertRef(i32 atIndex)
		{
			Insert(atIndex);
			return Super::data[atIndex];
		}
		Type& InsertRef(i32 atIndex, Type&& value)
		{
			Insert(atIndex, p::Fwd<Type>(value));
			return Super::data[atIndex];
		}
		Type& InsertRef(i32 atIndex, const Type& value)
		{
			Insert(atIndex, value);
			return Super::data[atIndex];
		}

		void AddUninitialized(i32 count);
		void InsertUninitialized(i32 atIndex, i32 count);

#pragma endregion Insertions


#pragma region Removals
	public:
		/**
		 * Delete the first item that matches another item
		 * @return number of deleted items
		 */
		i32 Remove(const Type& item, Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAt(Super::FindIndex(item), shouldShrink);
		}

		/**
		 * Delete the first item that matches another item by swapping with the last.
		 * Doesn't preserve order.
		 * @return number of deleted items
		 */
		i32 RemoveSwap(const Type& item, Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAtSwap(Super::FindIndex(item), shouldShrink);
		}

		/**
		 * Delete the first items that match another list of items.
		 * NOTE: Make sure you need this behavior instead of RemoveAll().
		 * @return number of deleted items
		 */
		i32 Remove(const IArray<const Type>& items, Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (const auto& item : items)
			{
				RemoveAt(Super::FindIndex(item), Shrink::No);
			}
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}
		i32 Remove(const IArray<Mut<Type>>& items, Shrink shouldShrink = Shrink::Yes)
		{
			return Remove(reinterpret_cast<const IArray<const Type>&>(items), shouldShrink);
		}

		/**
		 * Delete the first items that match another list of items by swapping with the last.
		 * Doesn't preserve order.
		 * NOTE: Make sure you need this behavior instead of RemoveAll().
		 * @return number of deleted items
		 */
		i32 RemoveSwap(const IArray<const Type>& items, Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (const auto& item : items)
			{
				RemoveAtSwap(Super::FindIndex(item), Shrink::No);
			}
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}
		i32 RemoveSwap(const IArray<Mut<Type>>& items, Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveSwap(reinterpret_cast<const IArray<const Type>&>(items), shouldShrink);
		}

		/**
		 * Delete all items that match another item
		 * @return number of deleted items
		 */
		i32 RemoveAll(const Type& item, Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (i32 i = 0; i < Super::size; ++i)
			{
				if (item == Super::data[i])
				{
					RemoveAtUnsafe(i, Shrink::No);
					--i;    // Repeat same index
				}
			}
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}

		/**
		 * Delete all items that match another item by swapping with the last.
		 * Doesn't preserve order.
		 * @return number of deleted items
		 */
		i32 RemoveAllSwap(const Type& item, Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (i32 i = 0; i < Super::size; ++i)
			{
				if (item == Super::data[i])
				{
					RemoveAtSwapUnsafe(i, Shrink::No);
					--i;    // Repeat same index
				}
			}
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}

		/**
		 * Delete all items that match another list of items.
		 * @return number of deleted items
		 */
		i32 RemoveAll(const IArray<const Type>& items, Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (i32 i = 0; i < Super::size; ++i)
			{
				if (items.Contains(Super::data[i]))
				{
					RemoveAtUnsafe(i, Shrink::No);
					--i;    // Repeat same index
				}
			}
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}
		i32 RemoveAll(const IArray<Mut<Type>>& items, Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAll(reinterpret_cast<const IArray<const Type>&>(items), shouldShrink);
		}

		/**
		 * Delete all items that match another list of items by swapping with the last.
		 * Doesn't preserve order.
		 * @return number of deleted items
		 */
		i32 RemoveAllSwap(const IArray<const Type>& items, Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (i32 i = 0; i < Super::size; ++i)
			{
				if (items.Contains(Super::data[i]))
				{
					RemoveAtSwapUnsafe(i, Shrink::No);
					--i;    // Repeat same index
				}
			}
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}
		i32 RemoveAllSwap(const IArray<Mut<Type>>& items, Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAllSwap(reinterpret_cast<const IArray<const Type>&>(items), shouldShrink);
		}


		// Removes an item assuming the array is sorted
		template<typename OtherType, typename SortPredicate = TLess<>>
		bool RemoveSorted(const OtherType& value, SortPredicate sortPredicate = {},
		    const Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAt(Super::FindSorted(value, sortPredicate));
		}

		/**
		 * Delete item at index
		 * @return true if removed
		 */
		bool RemoveAt(i32 index, const Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAt(index, 1, shouldShrink);
		}

		/**
		 * Delete N items at index
		 * @return true if removed
		 */
		bool RemoveAt(i32 index, i32 count, const Shrink shouldShrink = Shrink::Yes)
		{
			if (Super::IsValidIndexRange(index, count))
			{
				RemoveAtUnsafe(index, count, shouldShrink);
				return true;
			}
			return false;
		}

		/**
		 * Delete item at an index by swapping with the last element. Doesn't preserve order.
		 * Faster than RemoveAt since it doesnt push all remaining elements 1 position forward.
		 * @return true if removed
		 */
		bool RemoveAtSwap(i32 index, const Shrink shouldShrink = Shrink::Yes)
		{
			return RemoveAtSwap(index, 1, shouldShrink);
		}

		/**
		 * Delete N items at an index by swapping with the last elements. Doesn't preserve order.
		 * Faster than RemoveAt since it doesnt push all remaining elements N positions forward.
		 * @return true if removed
		 */
		bool RemoveAtSwap(i32 index, i32 count, const Shrink shouldShrink = Shrink::Yes)
		{
			if (Super::IsValidIndexRange(index, count))
			{
				RemoveAtSwapUnsafe(index, count, shouldShrink);
				return true;
			}
			return false;
		}

		/**
		 * Delete item at index.
		 * Unsafe version. Doesn't make sure index is valid.
		 * @return true if removed
		 */
		void RemoveAtUnsafe(i32 index, const Shrink shouldShrink = Shrink::Yes)
		{
			RemoveAtUnsafe(index, 1, shouldShrink);
		}

		/**
		 * Delete N items at index.
		 * Unsafe version. Doesn't make sure index is valid.
		 * @return true if removed
		 */
		void RemoveAtUnsafe(i32 index, i32 count, const Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastIndex   = index + count;
			const i32 countToPull = Super::size - lastIndex;
			MoveItems(Super::data + index, countToPull, Super::data + lastIndex);
			DestroyItems(Super::data + Super::size - count, count);
			Super::size -= count;

			/// @OPTIMIZE: Shrinking can be combined to avoid moving trailing elements twice
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
		}

		/**
		 * Delete item at an index by swapping with the last element. Doesn't preserve order.
		 * Faster than RemoveAt since it doesnt push all remaining elements 1 position left.
		 * Unsafe version. Doesn't make sure index is valid!
		 * @return true if removed
		 */
		void RemoveAtSwapUnsafe(i32 index, const Shrink shouldShrink = Shrink::Yes)
		{
			RemoveAtSwapUnsafe(index, 1, shouldShrink);
		}

		/**
		 * Delete item at an index by swapping with the last element. Doesn't preserve order.
		 * Faster than RemoveAt since it doesnt push all remaining elements 1 position left.
		 * Unsafe version. Doesn't make sure index is valid!
		 * @return true if removed
		 */
		void RemoveAtSwapUnsafe(i32 index, i32 count, const Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastIndex   = Super::size - count;
			const i32 countToSwap = Min(count, lastIndex - index);
			Super::SwapUnsafe(
			    index, Super::size - countToSwap, countToSwap);    // Dont swap more than those left
			RemoveAtUnsafe(lastIndex, count, shouldShrink);
		}

		/**
		 * Delete all items that match a delegate
		 * @return number of deleted items
		 */
		i32 RemoveIf(
		    TFunction<bool(const Type&)>&& callback, const Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			// We remove from the back so that there are less elements to move when removing an
			// element
			for (i32 i = lastSize - 1; i >= 0; --i)
			{
				if (callback(Super::data[i]))
				{
					RemoveAtUnsafe(i, Shrink::No);
				}
			}

			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}

		/**
		 * Delete all items that match a delegate
		 * @return number of deleted items
		 */
		i32 RemoveIfSwap(
		    TFunction<bool(const Type&)>&& callback, const Shrink shouldShrink = Shrink::Yes)
		{
			const i32 lastSize = Super::size;
			for (i32 i = lastSize - 1; i >= 0; --i)
			{
				if (callback(Super::data[i]))
				{
					RemoveAtSwapUnsafe(i);
				}
			}

			// First item is checked last to prevent invalid swap
			if (Super::size > 0 && callback(Super::data[0]))
			{
				if (Super::size > 1)
				{
					Super::SwapUnsafe(0, Super::size - 1);
				}
				RemoveLast();
			}

			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
			return lastSize - Super::size;
		}

		/**
		 * Remove N last elements from the array
		 * @param count
		 * @param shrouldShrink
		 */
		void RemoveLast(i32 count, const Shrink shouldShrink = Shrink::Yes)
		{
			if (count <= Super::size)
			{
				RemoveAtUnsafe(Super::size - count, count, shouldShrink);
			}
		}

		/**
		 * Remove last element from the array
		 * @param shrouldShrink
		 */
		inline void RemoveLast(const Shrink shouldShrink = Shrink::Yes)
		{
			RemoveLast(1, shouldShrink);
		}

		/** Remove all elements from the array and optionally free memory
		 * @param shouldShrink true will free used memory
		 */
		void Clear(Shrink shouldShrink = Shrink::Yes)
		{
			DestroyItems(Super::data, Super::size);
			Super::size = 0;
			if (shouldShrink == Shrink::Yes)
			{
				Shrink();
			}
		}
#pragma endregion Removals


#pragma region Storage
	public:

		void Reserve(i32 newCapacity)
		{
			if (capacity < newCapacity)
			{
				Reallocate(newCapacity);
			}
		}
		void ReserveMore(i32 extraCapacity)
		{
			Reserve(Super::size + extraCapacity);
		}

		void Resize(i32 newSize, const Shrink shouldShrink = Shrink::Yes)
		{
			if (newSize < Super::size)    // Trim
			{
				RemoveLast(Super::size - newSize, shouldShrink);
			}
			else if (newSize > Super::size)    // Append
			{
				Append(newSize - Super::size);
			}
			// If size doens't change, do nothing
		}

		void Resize(i32 newSize, const Type& value, const Shrink shouldShrink = Shrink::Yes)
		{
			if (newSize < Super::size)    // Trim
			{
				RemoveLast(Super::size - newSize, shouldShrink);
			}
			else if (newSize > Super::size)    // Append
			{
				Append(newSize - Super::size, value);
			}
			// If size doens't change, do nothing
		}

		void Shrink(i32 minCapacity = 0)
		{
			// Reallocate will take care of not shrinking under size for us
			if (capacity > minCapacity)
			{
				Reallocate(minCapacity);
			}
		}

		i32 Capacity() const
		{
			return capacity;
		}


		/** @return true if this array has any capacity for inline data */
		static consteval bool HasInlineBuffer()
		{
			return inlineCapacity > 0;
		}

		/** @return true is inline data is being used as the buffer */
		constexpr bool UsesInlineBuffer() const
		{
			if constexpr (HasInlineBuffer())
			{
				return Super::data == inlineBuffer.Data();
			}
			else
			{
				return false;
			}
		}

		constexpr Type* GetInlineBuffer() const
		{
			if constexpr (HasInlineBuffer())
			{
				return inlineBuffer.Data();
			}
			else
			{
				return nullptr;
			}
		}

	protected:

		constexpr i32 GetGrownCapacity(i32 newSize)
		{
			constexpr double exponentialFactor = 1.6;
			const i32 desiredCapacity          = i32(capacity * exponentialFactor);
			return Max(desiredCapacity, newSize);
		}

		/** @return true if element data needs to be moved */
		bool AllocNewBuffer(i32 newCapacity)
		{
			P_Check(capacity != newCapacity);

			// Can never reallocate to under our used size
			if (Super::size > newCapacity) [[unlikely]]
			{
				newCapacity = Super::size;
			}

			if (newCapacity > InlineCapacity)
			{
				Super::data = p::Alloc<Type>(*arena, newCapacity);
				capacity    = newCapacity;
				return true;
			}

			if constexpr (HasInlineBuffer())
			{
				if (newCapacity > 0)
				{
					Type* oldData = Super::data;
					Super::data   = inlineBuffer.Data();
					capacity      = InlineCapacity;
					return oldData != inlineBuffer.Data();
				}
			}

			Super::data = nullptr;
			capacity    = 0;
			return false;
		}

		void FreeOldBuffer(Type* oldData, const i32 oldCapacity)
		{
			if (oldData && (!HasInlineBuffer() || oldData != inlineBuffer.Data()))
			{
				// Only free memory if we were not using the inline array
				Free(*arena, oldData, oldCapacity);
			}
		}

		void Reallocate(i32 newCapacity)
		{
			Type* oldData         = Super::data;
			const i32 oldCapacity = capacity;
			if (AllocNewBuffer(newCapacity))    // Buffer changed
			{
				MoveOrCopyConstructItems<Type, true>(Super::data, Super::size, oldData);
			}
			FreeOldBuffer(oldData, oldCapacity);
		}

		Arena& GetArena() const
		{
			return *arena;
		}

	public:
#pragma endregion Storage


	protected:
		void CopyFrom(const IArray<const Type>& other);

		template<u32 OtherInlineCapacity>
		void MoveFrom(TArray<Type, OtherInlineCapacity>&& other);
	};


	/** A View points to one or more elements contiguous in memory, usually from an array.
	 * References may also become views of size 1.
	 * Elements can't be added or removed, but they can be read, modified, sorted, searched, etc.
	 * @param Type of the elements stored in the view
	 */
	template<typename Type>
	struct TView : public IArray<Type>
	{
		using Super = IArray<Type>;

		constexpr TView() = default;
		constexpr TView(Type& value)
		{
			Super::data = &value;
			Super::size = 1;
		}
		constexpr TView(Type* first, Type* last)
		{
			Super::data = first;
			Super::size = i32(last - first);
		}
		constexpr TView(Type* inData, i32 inSize)
		{
			Super::data = inData;
			Super::size = inSize;
		}

		template<i32 N>
		constexpr TView(Type (&value)[N])
		{
			Super::data = value;
			Super::size = N;
		}
		constexpr TView(std::initializer_list<Type> value)
		{
			Super::data = value.begin();
			Super::size = i32(value.size());
		}

		constexpr TView(const IArray<Type>& other)
		{
			Super::data = other.Data();
			Super::size = other.Size();
		}
		constexpr TView(const IArray<Mut<Type>>& other) requires(IsConst<Type>)
		{
			Super::data = other.Data();
			Super::size = other.Size();
		}
		constexpr TView(const IArray<Type>& value, i32 firstN)
		{
			Super::data = value.Data();
			Super::size = Min(value.Size(), firstN);
		}
		constexpr TView(const IArray<Mut<Type>>& value, i32 firstN) requires(IsConst<Type>)
		{
			Super::data = value.Data();
			Super::size = Min(value.Size(), firstN);
		}
		constexpr TView& operator=(const IArray<Type>& other)
		{
			Super::data = other.Data();
			Super::size = other.Size();
			return *this;
		}
		constexpr TView& operator=(const IArray<Mut<Type>>& other) requires(IsConst<Type>)
		{
			Super::data = other.Data();
			Super::size = other.Size();
			return *this;
		}
	};


	////////////////////////////////
	// IArray Implementation
#pragma region IArray Implementation

	template<typename Type>
	constexpr Type& IArray<Type>::First() const
	{
		P_Check(size != 0);
		return data[0];
	}
	template<typename Type>
	constexpr Type& IArray<Type>::Last() const
	{
		P_Check(size != 0);
		return data[size - 1];
	}

	template<typename Type>
	constexpr TView<Type> IArray<Type>::FirstUnsafe(i32 n) const
	{
		return {data, n};
	}
	template<typename Type>
	constexpr TView<Type> IArray<Type>::First(i32 n) const
	{
		n = Clamp(n, 0, size);
		return FirstUnsafe(n);
	}

	template<typename Type>
	constexpr TView<Type> IArray<Type>::LastUnsafe(i32 n) const
	{
		return {data + (size - n), n};
	}
	template<typename Type>
	constexpr TView<Type> IArray<Type>::Last(i32 n) const
	{
		n = Clamp(n, 0, size);
		return LastUnsafe(n);
	}

	template<typename Type>
	constexpr TView<Type> IArray<Type>::SliceUnsafe(i32 offset, i32 n) const
	{
		return {data + offset, n};
	}
	template<typename Type>
	constexpr TView<Type> IArray<Type>::Slice(i32 offset, i32 n) const
	{
		offset = Clamp(offset, 0, size);
		n      = Clamp(n, 0, size - offset);
		return SliceUnsafe(offset, n);
	}

#pragma endregion IArray Implementation


#pragma region BitArray
	namespace details
	{
		/** Per-byte popcount and in-byte bit positions packed as consecutive bytes. */
		struct FByteLUT
		{
			u64 positions[256];
		};

		inline constexpr FByteLUT byteLUT = []()
		{
			FByteLUT table{};
			for (i32 value = 0; value < 256; ++value)
			{
				u64 packed = 0;
				u8 count   = 0;
				for (i32 bit = 0; bit < 8; ++bit)
				{
					if ((value & (1 << bit)) != 0)
					{
						packed |= u64(bit) << (8 * count);
						++count;
					}
				}
				table.positions[value] = packed;
			}
			return table;
		}();

		/** Adds a byte index to all eight packed position bytes without carries. */
		inline constexpr u64 byteOffsets[8] = {
		    0x0000000000000000ull,
		    0x0808080808080808ull,
		    0x1010101010101010ull,
		    0x1818181818181818ull,
		    0x2020202020202020ull,
		    0x2828282828282828ull,
		    0x3030303030303030ull,
		    0x3838383838383838ull,
		};

		/** Word-relative byte positions; an 8-byte store compacts them. */
		inline i32 DecodeChunkPacked(u64 chunk, u8* out)
		{
			i32 written = 0;
			for (i32 byteIndex = 0; byteIndex < 8; ++byteIndex)
			{
				const u32 byte   = u32(chunk >> (byteIndex * 8)) & 0xFFu;
				const u64 packed = byteLUT.positions[byte] + byteOffsets[byteIndex];
				memcpy(out + written, &packed, sizeof(packed));
				written += CountBits(byte);
			}
			return written;
		}

#if P_SIMD_X64_AVX2_NATIVE
		P_SIMD_X64_AVX2_TARGET inline i32 DecodeChunkAVX2(u64 chunk, i32 base, i32* out)
		{
			const __m256i baseVec = _mm256_set1_epi32(base);
			i32 written           = 0;
			for (i32 byteIndex = 0; byteIndex < 8; ++byteIndex)
			{
				const u32 byte = u32(chunk >> (byteIndex * 8)) & 0xFFu;
				const __m128i packed =
				    _mm_cvtsi64_si128(static_cast<long long>(byteLUT.positions[byte]));
				const __m256i expanded =
				    _mm256_add_epi32(_mm256_add_epi32(_mm256_cvtepu8_epi32(packed), baseVec),
				        _mm256_set1_epi32(byteIndex * 8));
				_mm256_storeu_si256(reinterpret_cast<__m256i*>(out + written), expanded);
				written += CountBits(byte);
			}
			return written;
		}
#endif

#if P_SIMD_X64_AVX512_NATIVE
		P_SIMD_X64_AVX512_TARGET inline i32 DecodeChunkAVX512(u64 chunk, i32 base, i32* out)
		{
			const __m512i lanes =
			    _mm512_set_epi32(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0);
			const __m512i baseVec = _mm512_set1_epi32(base);
			i32 written           = 0;
			for (i32 quarter = 0; quarter < 4; ++quarter)
			{
				const u32 bits = u32(chunk >> (quarter * 16)) & 0xFFFFu;
				if (bits != 0)
				{
					const __m512i indices =
					    _mm512_add_epi32(lanes, _mm512_set1_epi32(quarter * 16));
					const __m512i packed = _mm512_maskz_compress_epi32(
					    __mmask16(bits), _mm512_add_epi32(indices, baseVec));
					_mm512_storeu_si512(reinterpret_cast<__m512i*>(out + written), packed);
					written += CountBits(bits);
				}
			}
			return written;
		}
#endif

		enum class EBitArraySIMD : u8
		{
			None,
			AVX2,
			AVX512,
			NEON,
		};

		/** Emits the matching indices of one masked word, either order. */
		template<EBitArraySIMD SIMD, bool Reverse, typename Fn>
		P_FORCEINLINE void EmitChunk(u64 chunk, i32 base, Fn& fn)
		{
			if (chunk == 0)
			{
				return;
			}

			if (chunk == ~0ull)
			{
				if constexpr (Reverse)
				{
					for (i32 offset = 63; offset >= 0; --offset)
					{
						fn(base + offset);
					}
				}
				else
				{
					for (i32 offset = 0; offset < 64; ++offset)
					{
						fn(base + offset);
					}
				}
				return;
			}

#if P_SIMD_X64_AVX2_NATIVE
			if constexpr (SIMD == EBitArraySIMD::AVX2)
			{
				alignas(16) i32 decoded[64];
				const i32 written = DecodeChunkAVX2(chunk, base, decoded);
				if constexpr (Reverse)
				{
					for (i32 i = written - 1; i >= 0; --i)
					{
						fn(decoded[i]);
					}
				}
				else
				{
					for (i32 i = 0; i < written; ++i)
					{
						fn(decoded[i]);
					}
				}
			}
			else
#endif
#if P_SIMD_X64_AVX512_NATIVE
			    if constexpr (SIMD == EBitArraySIMD::AVX512)
			{
				alignas(16) i32 decoded[64];
				const i32 written = DecodeChunkAVX512(chunk, base, decoded);
				if constexpr (Reverse)
				{
					for (i32 i = written - 1; i >= 0; --i)
					{
						fn(decoded[i]);
					}
				}
				else
				{
					for (i32 i = 0; i < written; ++i)
					{
						fn(decoded[i]);
					}
				}
			}
			else
#endif
			{
				alignas(16) u8 relative[64];
				const i32 written = DecodeChunkPacked(chunk, relative);
				if constexpr (Reverse)
				{
					for (i32 i = written - 1; i >= 0; --i)
					{
						fn(base + relative[i]);
					}
				}
				else
				{
					for (i32 i = 0; i < written; ++i)
					{
						fn(base + relative[i]);
					}
				}
			}
		}

		/**
		 * Shared visitor body. Only the decode differs per ISA; mask, all-ones
		 * fast path and callback loop are identical and stay inlineable.
		 *
		 * The tail mask is applied once, after the full-word loop, so the hot
		 * loop has no end-of-array check.
		 */
		template<bool Expected, EBitArraySIMD SIMD, typename Fn>
		void ForEachImpl(const u64* words, i32 size, Fn fn)
		{
			const i32 fullWords = size >> 6;
			const i32 tailBits  = size & 63;

			for (i32 word = 0; word < fullWords; ++word)
			{
				u64 chunk = words[word];
				if constexpr (!Expected)
				{
					chunk = ~chunk;
				}
				EmitChunk<SIMD, false>(chunk, word << 6, fn);
			}

			if (tailBits)
			{
				// Bits past Size() are storage only; mask after any inversion.
				u64 chunk = words[fullWords];
				if constexpr (!Expected)
				{
					chunk = ~chunk;
				}
				chunk &= (1ull << tailBits) - 1ull;
				EmitChunk<SIMD, false>(chunk, fullWords << 6, fn);
			}
		}

		/** Resolves the path once per call, then runs the shared body. */
		template<bool Expected, typename Fn>
		void ForEach(const u64* words, i32 size, Fn fn)
		{
#if P_SIMD_X64_AVX512_NATIVE
			if (HasCPUFeature(CPUFeature::X64_AVX512))
			{
				ForEachImpl<Expected, EBitArraySIMD::AVX512>(words, size, fn);
			}
			else
#endif
#if P_SIMD_X64_AVX2_NATIVE
			    if (HasCPUFeature(CPUFeature::X64_AVX2))
			{
				ForEachImpl<Expected, EBitArraySIMD::AVX2>(words, size, fn);
			}
			else
#endif
			{
				ForEachImpl<Expected, EBitArraySIMD::None>(words, size, fn);
			}
		}


		/**
		 * Reverse visitor: same body, descending order. The tail word goes first,
		 * then full words from the end.
		 */
		template<bool Expected, EBitArraySIMD SIMD, typename Fn>
		void ForEachReverseImpl(const u64* words, i32 size, Fn fn)
		{
			const i32 fullWords = size >> 6;
			const i32 tailBits  = size & 63;

			if (tailBits)
			{
				u64 chunk = words[fullWords];
				if constexpr (!Expected)
				{
					chunk = ~chunk;
				}
				chunk &= (1ull << tailBits) - 1ull;
				EmitChunk<SIMD, true>(chunk, fullWords << 6, fn);
			}

			for (i32 word = fullWords - 1; word >= 0; --word)
			{
				u64 chunk = words[word];
				if constexpr (!Expected)
				{
					chunk = ~chunk;
				}
				EmitChunk<SIMD, true>(chunk, word << 6, fn);
			}
		}

		/** Reverse dispatch: highest matching index first. */
		template<bool Expected, typename Fn>
		void ForEachReverse(const u64* words, i32 size, Fn fn)
		{
#if P_SIMD_X64_AVX512_NATIVE
			if (HasCPUFeature(CPUFeature::X64_AVX512))
			{
				ForEachReverseImpl<Expected, EBitArraySIMD::AVX512>(words, size, fn);
			}
			else
#endif
#if P_SIMD_X64_AVX2_NATIVE
			    if (HasCPUFeature(CPUFeature::X64_AVX2))
			{
				ForEachReverseImpl<Expected, EBitArraySIMD::AVX2>(words, size, fn);
			}
			else
#endif
			{
				ForEachReverseImpl<Expected, EBitArraySIMD::None>(words, size, fn);
			}
		}

		/** Three-step scalar bit spread, one byte at a time. */
		inline void UnpackU64Fallback(u64 chunk, u8* out)
		{
			for (i32 byteIndex = 0; byteIndex < 8; ++byteIndex)
			{
				u64 spread = (chunk >> (byteIndex * 8)) & 0xFFull;
				spread     = (spread | (spread << 28)) & 0x0000000F0000000Full;
				spread     = (spread | (spread << 14)) & 0x0003000300030003ull;
				spread     = (spread | (spread << 7)) & 0x0101010101010101ull;
				memcpy(out + byteIndex * 8, &spread, sizeof(spread));
			}
		}

#if P_SIMD_X64_AVX2_NATIVE
		/** One broadcast, then each pshufb spreads four bytes into 32. */
		P_SIMD_X64_AVX2_TARGET inline void UnpackU64AVX2(u64 chunk, u8* out)
		{
			constexpr __m256i lowIndices = {
			    i64(0), i64(0x0101010101010101), i64(0x0202020202020202), i64(0x0303030303030303)};
			constexpr __m256i highIndices = {i64(0x0404040404040404), i64(0x0505050505050505),
			    i64(0x0606060606060606), i64(0x0707070707070707)};
			constexpr __m256i bitMasks    = {i64(0x8040201008040201), i64(0x8040201008040201),
			    i64(0x8040201008040201), i64(0x8040201008040201)};
			const __m256i ones            = _mm256_set1_epi8(1);
			const __m256i bytes           = _mm256_set1_epi64x(static_cast<long long>(chunk));

			const __m256i low = _mm256_cmpeq_epi8(
			    _mm256_and_si256(_mm256_shuffle_epi8(bytes, lowIndices), bitMasks), bitMasks);
			const __m256i high = _mm256_cmpeq_epi8(
			    _mm256_and_si256(_mm256_shuffle_epi8(bytes, highIndices), bitMasks), bitMasks);

			_mm256_storeu_si256(reinterpret_cast<__m256i*>(out), _mm256_and_si256(low, ones));
			_mm256_storeu_si256(reinterpret_cast<__m256i*>(out + 32), _mm256_and_si256(high, ones));
		}
#endif

#if P_SIMD_X64_AVX512_NATIVE
		/** Mask -> 64 bytes of 0xFF/0x00 in one instruction. */
		P_SIMD_X64_AVX512_TARGET inline void UnpackU64AVX512(u64 chunk, u8* out)
		{
			const __m512i expanded = _mm512_movm_epi8(__mmask64(chunk));
			_mm512_storeu_si512(
			    reinterpret_cast<__m512i*>(out), _mm512_and_si512(expanded, _mm512_set1_epi8(1)));
		}
#endif

#if P_SIMD_ARM_NEON_NATIVE
		/** Two bytes per compare, one 16-byte store, four steps. */
		P_SIMD_ARM_NEON_TARGET inline void UnpackU64NEON(u64 chunk, u8* out)
		{
			const uint8x8_t masks      = vcreate_u8(0x8040201008040201ull);
			const uint8x16_t masksPair = vcombine_u8(masks, masks);
			const uint8x16_t one       = vdupq_n_u8(1);
			for (i32 pairIndex = 0; pairIndex < 4; ++pairIndex)
			{
				const u16 pair        = u16(chunk >> (pairIndex * 16));
				const uint8x16_t bits = vcombine_u8(vdup_n_u8(u8(pair)), vdup_n_u8(u8(pair >> 8)));
				vst1q_u8(out + pairIndex * 16, vandq_u8(vtstq_u8(bits, masksPair), one));
			}
		}
#endif

		/**
		 * Visits every index in ascending or descending order, passing its bit value.
		 * One shared emitter; decoder selected at compile time.
		 */
		template<EBitArraySIMD SIMD, bool Reverse, typename Fn>
		void ForEachBitImpl(const u64* words, i32 size, Fn fn)
		{
			auto emitBits = [&](u64 chunk, i32 base, i32 count)
			{
				switch (chunk)
				{
					case 0:    // None set
						if constexpr (Reverse)
						{
							for (i32 i = count - 1; i >= 0; --i)
							{
								fn(base + i, false);
							}
						}
						else
						{
							for (i32 i = 0; i < count; ++i)
							{
								fn(base + i, false);
							}
						}
						return;
					case ~0ull:    // All set
						if constexpr (Reverse)
						{
							for (i32 i = count - 1; i >= 0; --i)
							{
								fn(base + i, true);
							}
						}
						else
						{
							for (i32 i = 0; i < count; ++i)
							{
								fn(base + i, true);
							}
						}
						return;
					default: break;
				}

				// Both 32-byte unpack stores must stay inside one cache line:
				// a straddling store cannot forward to the byte reads below.
				alignas(64) bool bits[64];
#if P_SIMD_X64_AVX512_NATIVE
				if constexpr (SIMD == EBitArraySIMD::AVX512)
					UnpackU64AVX512(chunk, reinterpret_cast<u8*>(bits));
				else
#endif
#if P_SIMD_X64_AVX2_NATIVE
				    if constexpr (SIMD == EBitArraySIMD::AVX2)
					UnpackU64AVX2(chunk, reinterpret_cast<u8*>(bits));
				else
#endif
#if P_SIMD_ARM_NEON_NATIVE
				    if constexpr (SIMD == EBitArraySIMD::NEON)
					UnpackU64NEON(chunk, reinterpret_cast<u8*>(bits));
				else
#endif
					UnpackU64Fallback(chunk, reinterpret_cast<u8*>(bits));

				if constexpr (Reverse)
				{
					for (i32 i = count - 1; i >= 0; --i)
					{
						fn(base + i, bits[i]);
					}
				}
				else
				{
					for (i32 i = 0; i < count; ++i)
					{
						fn(base + i, bits[i]);
					}
				}
			};

			const i32 fullWords = size >> 6;
			const i32 tailBits  = size & 63;
			if constexpr (Reverse)
			{
				if (tailBits)
				{
					const u64 tailMask = (1ull << tailBits) - 1ull;
					emitBits(words[fullWords] & tailMask, fullWords << 6, tailBits);
				}
				for (i32 word = fullWords - 1; word >= 0; --word)
				{
					emitBits(words[word], word << 6, 64);
				}
			}
			else
			{
				for (i32 word = 0; word < fullWords; ++word)
				{
					emitBits(words[word], word << 6, 64);
				}
				if (tailBits)
				{
					const u64 tailMask = (1ull << tailBits) - 1ull;
					emitBits(words[fullWords] & tailMask, fullWords << 6, tailBits);
				}
			}
		}

		/** Visits every index in ascending order, passing its bit value. */
		template<typename Fn>
		void ForEachBit(const u64* words, i32 size, Fn fn)
		{
#if P_SIMD_X64_AVX512_NATIVE
			if (HasCPUFeature(CPUFeature::X64_AVX512))
			{
				ForEachBitImpl<EBitArraySIMD::AVX512, false>(words, size, fn);
			}
			else
#endif
#if P_SIMD_X64_AVX2_NATIVE
			    if (HasCPUFeature(CPUFeature::X64_AVX2))
			{
				ForEachBitImpl<EBitArraySIMD::AVX2, false>(words, size, fn);
			}
			else
#endif
			{
#if P_SIMD_ARM_NEON_NATIVE
				ForEachBitImpl<EBitArraySIMD::NEON, false>(words, size, fn);
#else
				ForEachBitImpl<EBitArraySIMD::None, false>(words, size, fn);
#endif
			}
		}

		/** Visits every index in descending order, passing its bit value. */
		template<typename Fn>
		void ForEachBitReverse(const u64* words, i32 size, Fn fn)
		{
#if P_SIMD_X64_AVX512_NATIVE
			if (HasCPUFeature(CPUFeature::X64_AVX512))
			{
				ForEachBitImpl<EBitArraySIMD::AVX512, true>(words, size, fn);
			}
			else
#endif
#if P_SIMD_X64_AVX2_NATIVE
			    if (HasCPUFeature(CPUFeature::X64_AVX2))
			{
				ForEachBitImpl<EBitArraySIMD::AVX2, true>(words, size, fn);
			}
			else
#endif
			{
#if P_SIMD_ARM_NEON_NATIVE
				ForEachBitImpl<EBitArraySIMD::NEON, true>(words, size, fn);
#else
				ForEachBitImpl<EBitArraySIMD::None, true>(words, size, fn);
#endif
			}
		}
	}    // namespace details

	struct P_API BitArray
	{
	private:
		/** The number of bits in this bit array */
		i32 size = 0;
		TArray<u64> bits;

	public:
		BitArray() = default;
		BitArray(i32 newSize);
		BitArray(i32 newSize, bool value);
		BitArray(const u64* data, i32 newSize);
		BitArray(const bool* data, i32 newSize);
		BitArray(std::initializer_list<bool> initList)
		    : BitArray(initList.begin(), i32(initList.size()))
		{}
		BitArray(Arena& arena) : bits(arena) {}
		BitArray(Arena& arena, i32 newSize);
		BitArray(Arena& arena, i32 newSize, bool value);
		BitArray(Arena& arena, const u64* data, i32 newSize);
		BitArray(Arena& arena, const bool* data, i32 newSize);
		BitArray(Arena& arena, std::initializer_list<bool> initList)
		    : BitArray(arena, initList.begin(), i32(initList.size()))
		{}

		BitArray(BitArray&& other) noexcept;
		BitArray(const BitArray& other);
		BitArray& operator=(BitArray&& other) noexcept;
		BitArray& operator=(const BitArray& other);

		/** @return true if a bit is set */
		bool IsTrue(i32 index) const;

		// Set all bits in this array
		void SetAllTrue();

		// Clear all bits in this array
		void SetAllFalse();

		// Set all bits in this array to value
		void SetAll(bool value);

		// Set a single bit
		void SetTrue(i32 index);

		// Clear a single bit
		void SetFalse(i32 index);

		void Set(i32 index, bool value);

		// Flip a single bit
		void Flip(i32 index)
		{
			Set(index, !IsTrue(index));
		};

		// Fill with a 64-bit pattern
		void FillBitArray(u64 pattern);

		void Resize(i32 newSize, const Shrink shouldShrink = Shrink::Yes);

		void Resize(i32 newSize, bool value, const Shrink shouldShrink = Shrink::Yes);

		void Clear();

		/** @return number of set bits in the whole array. */
		i32 CountSetBits() const;

		constexpr u64* Data() const
		{
			return bits.Data();
		}

		// @return the number of bits in this bit array
		i32 Size() const
		{
			return size;
		}

		/** Visits every index and its bit value. */
		template<typename Fn>
		void ForEach(Fn fn) const
		{
			details::ForEachBit(Data(), Size(), fn);
		}

		/** Visits every index whose bit is set. */
		template<typename Fn>
		void ForEachTrue(Fn fn) const
		{
			details::ForEach<true>(Data(), Size(), fn);
		}

		/** Visits every index whose bit is clear. */
		template<typename Fn>
		void ForEachFalse(Fn fn) const
		{
			details::ForEach<false>(Data(), Size(), fn);
		}

		/** Visits every index whose bit is set, highest first. */
		template<typename Fn>
		void ForEachTrueReverse(Fn fn) const
		{
			details::ForEachReverse<true>(Data(), Size(), fn);
		}

		/** Visits every index whose bit is clear, highest first. */
		template<typename Fn>
		void ForEachFalseReverse(Fn fn) const
		{
			details::ForEachReverse<false>(Data(), Size(), fn);
		}

		// @return the number of bits reserved on the buffer
		i32 Capacity() const
		{
			return bits.Capacity() * sizeof(u64) * 8;
		}

		/** @return true if index is contained on the bit array */
		bool IsValidIndex(i32 index) const
		{
			return index != NO_INDEX && index < Size();
		}

		/** @return true if a bit is set */
		bool IsEmpty() const
		{
			return Size() <= 0;
		}

		bool operator[](i32 index) const
		{
			return IsTrue(index);
		}

		BitArray operator~()
		{
			BitArray result(size);
			for (i32 i = 0; i < bits.Size(); ++i)
			{
				result.bits[i] = ~bits[i];
			}
			return result;
		}
		BitArray& operator^=(const BitArray& other)
		{
			const i32 minSize = bits.Size() < other.bits.Size() ? bits.Size() : other.bits.Size();
			for (i32 i = 0; i < minSize; ++i)
			{
				bits[i] ^= other.bits[i];
			}
			return *this;
		}

		BitArray& operator&=(const BitArray& other)
		{
			const i32 minSize = bits.Size() < other.bits.Size() ? bits.Size() : other.bits.Size();
			for (i32 i = 0; i < minSize; ++i)
			{
				bits[i] &= other.bits[i];
			}
			return *this;
		}
		BitArray& operator|=(const BitArray& other)
		{
			const i32 minSize = bits.Size() < other.bits.Size() ? bits.Size() : other.bits.Size();
			for (i32 i = 0; i < minSize; ++i)
			{
				bits[i] |= other.bits[i];
			}
			return *this;
		}
		BitArray operator^(const BitArray& other)
		{
			BitArray result((size < other.size) ? size : other.size);
			for (i32 i = 0; i < result.bits.Size(); ++i)
			{
				result.bits[i] = bits[i] ^ other.bits[i];
			}
			return result;
		}
		BitArray operator&(const BitArray& other)
		{
			BitArray result((size < other.size) ? size : other.size);
			for (i32 i = 0; i < result.bits.Size(); ++i)
			{
				result.bits[i] = bits[i] & other.bits[i];
			}
			return result;
		}
		BitArray operator|(const BitArray& other)
		{
			BitArray result((size < other.size) ? size : other.size);
			for (i32 i = 0; i < result.bits.Size(); ++i)
			{
				result.bits[i] = bits[i] | other.bits[i];
			}
			return result;
		}

		static constexpr i32 CalculateDataSize(i32 bitSize)
		{
			return ((bitSize - 1) >> 6) + 1;
		}

	private:

		void SetFromBools(const bool* data, i32 count);
	};
#pragma endregion BitArray


	////////////////////////////////
	// DECLARATIONS
	//

	template<typename Type, u32 InlineCapacity>
	void TArray<Type, InlineCapacity>::AddUninitialized(i32 count)
	{
		P_CheckMsg(count >= 0, "Can't add less than zero elements.");
		const i32 newSize = Super::size + count;
		if (capacity < newSize)
		{
			Reallocate(GetGrownCapacity(newSize));
		}
		Super::size = newSize;
	}

	template<typename Type, u32 InlineCapacity>
	void TArray<Type, InlineCapacity>::InsertUninitialized(i32 atIndex, i32 count)
	{
		P_Check(atIndex >= 0 && atIndex <= Super::size);

		const i32 oldSize = Super::size;
		const i32 newSize = Super::size + count;
		Super::size       = newSize;

		if (newSize > capacity)    // Reallocate elements
		{
			Type* oldData         = Super::data;
			const i32 oldCapacity = capacity;
			if (AllocNewBuffer(GetGrownCapacity(newSize)))    // Buffer changed
			{
				// Move elements before insertion index
				MoveOrCopyConstructItems<Type, true>(Super::data, atIndex, oldData);

				// Move elements after insertion index
				MoveOrCopyConstructItems<Type, true>(
				    Super::data + atIndex + count, oldSize - atIndex, oldData + atIndex);
			}
			FreeOldBuffer(oldData, oldCapacity);
		}
		else if (atIndex != oldSize)
		{
			const i32 trailing = oldSize - atIndex;
			if (count <= trailing)
			{
				// Imagine we insert 1 element at the start of "A B":
				// First we move last trailing elements to unconstructed positions
				// "A B #" -> "A # B"
				MoveConstructItems(Super::data + oldSize, count, Super::data + oldSize - count);

				// Then we push the other trailing elements
				// "A # B" -> "# A B"
				Type* const ptrToPush = Super::data + atIndex;
				MoveItemsBackwards(ptrToPush + count, oldSize - atIndex - count, ptrToPush);
			}
			else
			{
				// All trailing elements end up past the old end (in uninitialized slots)
				MoveConstructItems<Type, true>(
				    Super::data + atIndex + count, trailing, Super::data + atIndex);
			}
		}
		else
		{
			// If we insert at the end we have no trailing elements to move
		}
	}

	template<typename Type, u32 InlineCapacity>
	void TArray<Type, InlineCapacity>::CopyFrom(const IArray<const Type>& other)
	{
		Clear(Shrink::No);
		Reserve(other.Size());
		Super::size = other.Size();
		CopyConstructItems<Type>(Super::data, Super::size, other.Data());
	}

	template<typename Type, u32 InlineCapacity>
	template<u32 OtherInlineCapacity>
	void TArray<Type, InlineCapacity>::MoveFrom(TArray<Type, OtherInlineCapacity>&& other)
	{
		if (other.UsesInlineBuffer())    // We can't move from an inline buffer, so we move items
		{
			Clear(Shrink::No);
			Super::size = other.size;

			Type* oldData         = Super::data;
			const i32 oldCapacity = capacity;
			if (AllocNewBuffer(GetGrownCapacity(Super::size)))    // Buffer changed
			{
				MoveOrCopyConstructItems<Type, true>(Super::data, Super::size, other.Data());
			}
			FreeOldBuffer(oldData, oldCapacity);
			other.Clear();
		}
		else
		{
			Clear(Shrink::Yes);
			Super::data = other.data;
			Super::size = other.size;
			capacity    = other.capacity;
			arena       = other.arena;    // We pass the arena so that it can be correctly freed

			other.data     = nullptr;
			other.size     = 0;
			other.capacity = 0;
		}
	}
};    // namespace p
