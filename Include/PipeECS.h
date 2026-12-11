// Copyright 2015-2026 Piperift. All Rights Reserved.
#pragma once

#include "Fwd/PipeECS.h"
#include "Pipe/Core/Map.h"
#include "Pipe/Core/PageBuffer.h"
#include "Pipe/Core/Templates.h"
#include "Pipe/Core/TypeTraits.h"
#include "Pipe/Memory/OwnPtr.h"
#include "Pipe/Memory/UniquePtr.h"
#include "PipeContainers.h"
#include "PipeMemoryArenas.h"
#include "PipePlatform.h"
#include "PipeReflect.h"

#include "Pipe/Core/SpinLock.h"

#include <atomic>
#include <mutex>


namespace p
{
	////////////////////////////////
	// FORWARD DECLARATIONS
	//
	struct IdContext;


	////////////////////////////////
	// DECLARATIONS
	//
	enum class RmIdFlags : u8
	{
		// Default: Deferred & keep children
		None = 0,
		// Remove entities instantly instead of waiting (deferred)
		Instant = 1 << 0,
		// Keep children entities of the ones being removed
		KeepChildren = 1 << 1
	};
	P_DEFINE_FLAG_OPERATORS(RmIdFlags)


#pragma region Ids
	/** An Id is an integer composed of both index and version that identifies an entity */
	struct P_API Id
	{
#if P_ID_IS_64BIT
		using Value                          = u64;
		using Index                          = u32;
		using Version                        = u32;
		using Difference                     = i64;
		static constexpr Index indexMask     = 0xffffffff;
		static constexpr Version versionMask = 0xffffffff;
		static constexpr sizet indexShift    = 32u;
#else
		using Value                          = u32;
		using Index                          = u32;
		using Version                        = u16;
		using Difference                     = i64;
		static constexpr Index indexMask     = 0xfffff;
		static constexpr Version versionMask = 0xfff;
		static constexpr sizet indexShift    = 20u;
#endif

		Value value;

	private:
		explicit constexpr Id(Value value) : value(value) {}

	public:

		constexpr Id() : Id(indexMask, versionMask) {}
		constexpr Id(Index index, Version version)
		    : value{(index & indexMask) | ((Value)version << indexShift)}
		{}
		constexpr Id(const Id& other) : Id(other.value) {}
		constexpr Id& operator=(const Id& other)
		{
			value = other.value;
			return *this;
		}


		constexpr bool operator==(const Id other) const
		{
			return value == other.value;
		}
		constexpr bool operator!=(const Id other) const
		{
			return value != other.value;
		}
		constexpr bool operator<(const Id other) const
		{
			return value < other.value;
		}
		constexpr bool operator<=(const Id other) const
		{
			return value <= other.value;
		}
		constexpr bool operator>(const Id other) const
		{
			return value > other.value;
		}
		constexpr bool operator>=(const Id other) const
		{
			return value >= other.value;
		}

		static constexpr Id MakeRaw(Value raw)
		{
			return Id(raw);
		}

		constexpr Index GetIndex() const
		{
			return value & indexMask;
		}
		constexpr Version GetVersion() const
		{
			return Version((value >> indexShift) & Value(versionMask));
		}
	};

	inline sizet GetHash(const Id id)
	{
		return GetHash(id.value);
	}

	// Creates an id from a combination of index and version. This does NOT create an entity.
	constexpr Id MakeId(Id::Index index = 0, Id::Version version = Id::versionMask)
	{
		return Id(index, version);
	}


	// Invalid value of an Id
	constexpr Id NoId                 = MakeId();
	constexpr Id::Version NoIdVersion = Id::versionMask;

	/**
	 * @param id to check
	 * @return true if an Id contains an invalid version. Use IdRegistry::IsValid to check if it
	 * exists
	 */
	constexpr bool IsNone(Id id)
	{
		return id.GetVersion() == NoIdVersion;
	}

	inline void ToString(Id id, String& str)
	{
		if (id == NoId)
		{
			str = "NoId";
		}
		else if (auto version = id.GetVersion(); version > 0)
		{
			FormatTo(str, "{}:{}", id.GetIndex(), version);
		}
		else
		{
			FormatTo(str, "{}", id.GetIndex());
		}
	}

	inline String ToString(Id id)
	{
		String str;
		ToString(id, str);
		return str;
	}

	/**
	 * Resolve an entity id from an string.
	 * The expected format is {}:{} where first is the index and second is the version.
	 * If a context is provided, providing the index alone as a number will resolve its last
	 * valid version
	 */
	P_API Id IdFromString(StringView str, IdContext* context);
#pragma endregion Ids


#pragma region Components
	// clang-format off
	template<typename T>
	concept StoresLastModified = !IsEmpty<T> && HasAnyTypeStaticFlags<T>(TF_ECS_StoreLastModified)
	    && (IsCopyConstructible<T> || IsMoveConstructible<T>);
	// clang-format on


	template<typename T>
	struct TComponentPageSize
	{
		static constexpr p::i32 value = 1024;
	};

	template<typename T>
	requires requires { T::pageSize; }
	struct TComponentPageSize<T>
	{
		static constexpr p::i32 value = p::i32(T::pageSize);
		static_assert(value > 0, "Component pageSize must be positive");
		static_assert((value & (value - 1)) == 0, "Component pageSize must be a power of two");
	};


	template<typename T>
	struct CMdfdWithLast
	{
		P_STRUCT(CMdfdWithLast, TF_NotSerialized)

		/** Copies inherit the component's page size. */
		static constexpr p::i32 pageSize = TComponentPageSize<T>::value;

		P_PROP(Last)
		T Last;
	};

	struct CMdfdWithoutLast
	{};

	/**
	 * Modified component
	 * Optionally, a component can be marked modified when written. This can be used when
	 * filtering.
	 */
	template<typename T>
	struct CMdfd : public Select<StoresLastModified<T>, CMdfdWithLast<T>, CMdfdWithoutLast>
	{
		P_STRUCT(CMdfd, TF_NotSerialized)

		using Type = T;
	};

	/**
	 * How the last modified value of a component is stored.
	 */
	enum class EModifyStore
	{
		/** The live value is copied into last value */
		Copy,
		/** The live value is moved (or copied) into last value */
		Move,
	};

	template<typename Component>
	static constexpr bool IsMdfdType() requires(!HasTypeMember<Component>)
	{
		return false;
	}
	template<typename Component>
	static constexpr bool IsMdfdType() requires(HasTypeMember<Component>)
	{
		return IsSame<CMdfd<typename Component::Type>, Component>;
	}

	/**
	 * Removed component
	 * Optionally, an entity can be marked removed instead of actually removed and then flushed
	 * manually along with all other removed entities.
	 * @see RmId()
	 */
	struct P_API CRemoved
	{
		P_STRUCT(CRemoved, TF_NotSerialized)
	};

	struct P_API CParent
	{
		P_STRUCT(CParent)

		P_PROP(children, PF_Edit)
		TArray<Id> children;
	};
	P_API void Read(Reader& ct, CParent& val);
	P_API void Write(Writer& ct, const CParent& val);

	struct P_API CChild
	{
		P_STRUCT(CChild)

		P_PROP(parent, PF_Edit)
		Id parent = NoId;
	};
	P_API void Read(Reader& ct, CChild& val);
	P_API void Write(Writer& ct, const CChild& val);
#pragma endregion Components


	////////////////////////////////
	// COMPONENTS
	//
#pragma region Id Register
	/**
	 * IdRegistry tracks the existance and versioning of ids. Used internally by the ECS
	 * context.
	 *
	 * Slots are atomic parity words in one growable array: even = Free(next
	 * version), odd = Live(current version). Reads (`IsValid`, `WasRemoved`,
	 * `GetValidVersion`) are lock-free atomic loads. Create/remove claim slots
	 * with CAS; fresh and recycled indices are batched per thread so steady-state
	 * allocation takes no locks. A Pipe spin lock only serializes array growth,
	 * the free list, and the deferred-removal list. Deferred ids are invalid
	 * immediately but their indices only become reusable at flush, after pool
	 * cleanup.
	 */
	struct P_API IdRegistry
	{
		using Index   = Id::Index;
		using Version = Id::Version;

	private:
		// Live versions stay below this bound; a slot reaching it retires
		// permanently instead of wrapping onto an issued version.
		static constexpr Version RetireVersion =
		    Id::versionMask < Version(0x7FFFFFFFu) ? Id::versionMask : Version(0x7FFFFFFFu);

		static constexpr u32 BlockSlots   = 65536;
		static constexpr u32 InlineBlocks = 64;    // blocks covered by the inline directory

		struct Block
		{
			alignas(64) std::atomic<u32> slots[BlockSlots];
		};

		struct Directory
		{
			std::atomic<Block*>* entries = nullptr;
			u32 capacity                 = 0;
		};

		struct TlsCache;

		Arena* arena = nullptr;
		u64 instanceId;
		std::atomic<Block*> inlineEntries[InlineBlocks];
		std::atomic<Directory*> directory{nullptr};    // overflow blocks past the inline prefix
		std::atomic<u32> nextIndex{0};
		struct alignas(64) LiveShard
		{
			std::atomic<u32> value{0};
		};
		LiveShard liveShards[16];
		TArray<Index> available;
		TArray<Id> deferredRemovals;    // List of ids that are invalid but not removed yet.
		mutable SpinLock mutex;

		static u64 NextInstanceId();
		static constexpr u32 PackFree(Version version)
		{
			return u32(version) << 1;
		}
		static constexpr u32 PackLive(Version version)
		{
			return (u32(version) << 1) | 1u;
		}
		static constexpr bool IsLive(u32 w)
		{
			return (w & 1u) != 0;
		}
		static constexpr Version VersionOf(u32 w)
		{
			return Version(w >> 1);
		}

		/** Last-block hint reused across a batch of index operations. */
		struct BlockCache
		{
			const IdRegistry* owner = nullptr;
			u64 instance            = 0;
			Block* block            = nullptr;
			u32 blockIndex          = 0xFFFFFFFFu;

			Block* Find(const IdRegistry& registry, Index index);
			Block* Get(IdRegistry& registry, Index index);
		};

		Directory* AllocDirectory(u32 capacity);
		Block* AllocBlock();
		Block* LoadBlock(Index index) const
		{
			const u32 b = index / BlockSlots;
			if (b < InlineBlocks)
			{
				return inlineEntries[b].load(std::memory_order_acquire);
			}
			Directory* dir = directory.load(std::memory_order_acquire);
			const u32 ob   = b - InlineBlocks;
			return dir && ob < dir->capacity ? dir->entries[ob].load(std::memory_order_acquire)
			                                  : nullptr;
		}
		Block* LoadBlockCached(Index index) const
		{
			// Blocks are never moved or freed, so a thread-local last-block
			// cache stays valid for this instance and turns repeat checks in
			// the same block into a single slot load. Keyed by instanceId so
			// a destroyed registry's cache can never match a new instance.
			thread_local const IdRegistry* cachedOwner = nullptr;
			thread_local u64 cachedInstance            = 0;
			thread_local Block* cachedBlock            = nullptr;
			thread_local u32 cachedBlockIndex          = 0xFFFFFFFFu;

			const u32 blockIndex = index / BlockSlots;
			if (cachedBlock && cachedOwner == this && cachedInstance == instanceId
			    && cachedBlockIndex == blockIndex)
			{
				return cachedBlock;
			}
			Block* block     = LoadBlock(index);
			cachedOwner      = this;
			cachedInstance   = instanceId;
			cachedBlockIndex = blockIndex;
			cachedBlock      = block;
			return block;
		}
		u32 LoadWord(Index index) const
		{
			const Block* block = LoadBlockCached(index);
			return block ? block->slots[index % BlockSlots].load(std::memory_order_acquire)
			             : PackFree(RetireVersion);
		}
		static u32 ThreadShard();
		Block* EnsureBlock(Index index);
		Id Claim(Index index, BlockCache& cache);
		/** Claims an index that this thread exclusively owns (never published). */
		Id ClaimFresh(Index index, BlockCache& cache);
		Id CreateOne();
		Id CreateOneRaw(TlsCache& cache, BlockCache& blockCache);
		bool TransitionRemove(Id id, bool deferred);
		bool TransitionRemove(Id id, bool deferred, BlockCache& blockCache);
		TlsCache& CacheFor(u64 id) const;
		void PushFreeLocal(Index index);
		void CopyFromSnapshot(const IdRegistry& other);
		void ResetAfterMove();

	public:
		IdRegistry(Arena& arena = GetCurrentArena())
		    : arena{&arena}, instanceId{NextInstanceId()}, available{arena}, deferredRemovals{arena}
		{
			for (u32 i = 0; i < InlineBlocks; ++i)
			{
				inlineEntries[i].store(nullptr, std::memory_order_relaxed);
			}
		}
		IdRegistry(IdRegistry&& other);
		IdRegistry(const IdRegistry& other);
		IdRegistry& operator=(IdRegistry&& other);
		IdRegistry& operator=(const IdRegistry& other);


		Id Create();
		void Create(TView<Id> newIds);
		bool RemoveInstant(TView<const Id> ids);
		bool Remove(TView<const Id> ids);
		bool FlushDeferredRemovals();
		const TArray<Id>& GetDeferredRemovals() const
		{
			return deferredRemovals;
		}
		bool IsValid(Id id) const
		{
			const Version version = id.GetVersion();
			return version < RetireVersion && LoadWord(id.GetIndex()) == PackLive(version);
		}
		bool WasRemoved(Id id) const
		{
			const Block* block = LoadBlockCached(id.GetIndex());
			return block != nullptr
			    && VersionOf(block->slots[id.GetIndex() % BlockSlots].load(
			           std::memory_order_acquire))
			           > id.GetVersion();
		}
		TOptional<Version> GetValidVersion(Index idx) const
		{
			const u32 w = LoadWord(idx);
			return IsLive(w) ? TOptional<Version>(VersionOf(w)) : TOptional<Version>{};
		}

		u32 Size() const
		{
			u32 total = 0;
			for (const LiveShard& shard : liveShards)
			{
				total += shard.value.load(std::memory_order_relaxed);
			}
			return total;
		}

		template<typename Callback>
		void Each(Callback cb) const
		{
			for (u32 b = 0; b < InlineBlocks; ++b)
			{
				Block* block = inlineEntries[b].load(std::memory_order_acquire);
				if (!block)
				{
					continue;
				}
				for (u32 i = 0; i < BlockSlots; ++i)
				{
					const u32 w = block->slots[i].load(std::memory_order_acquire);
					if (IsLive(w))
					{
						cb(MakeId(Index(b * BlockSlots + i), VersionOf(w)));
					}
				}
			}
			Directory* dir = directory.load(std::memory_order_acquire);
			if (!dir)
			{
				return;
			}
			for (u32 o = 0; o < dir->capacity; ++o)
			{
				Block* block = dir->entries[o].load(std::memory_order_acquire);
				if (!block)
				{
					continue;
				}
				const u32 base = (InlineBlocks + o) * BlockSlots;
				for (u32 i = 0; i < BlockSlots; ++i)
				{
					const u32 w = block->slots[i].load(std::memory_order_acquire);
					if (IsLive(w))
					{
						cb(MakeId(Index(base + i), VersionOf(w)));
					}
				}
			}
		}
	};
#pragma endregion Id Register


////////////////////////////////
// SERIALIZATION
//
#pragma region Serialization

	// Mark an entity as not serialized (it will be entirely ignored by the serializer)
	struct CNotSerialized
	{};

	class P_API EntityReader : public Reader
	{
		using Super = Reader;
		P_STRUCT(EntityReader)

		IdContext& context;

		// While serializing we create ids as Ids appear and link them.
		TArray<Id> ids;
		bool serializingMany = false;


	public:
		EntityReader(const p::Reader& parent, IdContext& context) : Reader(parent), context{context}
		{}

		void SerializeEntities(p::TArray<Id>& entities, TFunction<void(EntityReader&)> onReadPools);
		void SerializeEntity(Id& entity, TFunction<void(EntityReader&)> onReadPools);
		void SerializeSingleEntity(Id& entity, TFunction<void(EntityReader&)> onReadPools);

		template<typename T>
		void SerializePool();

		template<typename... T>
		void SerializePools()
		{
			using ReadFn = void (*)(EntityReader&);
			struct PoolEntry
			{
				StringView name;
				ReadFn read;
			};
			const PoolEntry entries[]{
			    {GetTypeName<T>(false), [](EntityReader& reader)
			{
				reader.SerializePool<T>();
			}}
                ...
            };

			while (EnterNext())
			{
				const StringView componentKey = GetCurrentKey();
				for (const PoolEntry& entry : entries)
				{
					if (entry.name == componentKey)
					{
						entry.read(*this);
						break;
					}
				}
				Leave();
			}
		}

		const TArray<Id>& GetIds() const;
		IdContext& GetContext();

	protected:
		TypeId ProvideTypeId() const override
		{
			return p::GetTypeId<EntityReader>();
		}
	};


	class P_API EntityWriter : public Writer
	{
		using Super = Writer;
		P_STRUCT(EntityWriter)

		IdContext& context;

		// While serializing we create ids as Ids appear and link them.
		TArray<Id> ids;
		TMap<Id, i32> idToIndexes;
		bool serializingMany = false;


	public:
		EntityWriter(const Writer& parent, IdContext& context) : Writer(parent), context{context} {}

		void SerializeEntities(const TArray<Id>& entities,
		    TFunction<void(EntityWriter&)> onWritePools, bool includeChildren = true);
		void SerializeEntity(
		    Id entity, TFunction<void(EntityWriter&)> onWritePools, bool includeChildren = true);
		void SerializeSingleEntity(Id entity, TFunction<void(EntityWriter&)> onWritePools);

		template<typename T>
		void SerializePool();

		template<typename... T>
		void SerializePools()
		{
			(SerializePool<T>(), ...);
		}

		const TArray<Id>& GetIds() const;
		const TMap<Id, i32>& GetIdToIndexes() const;

	private:
		void RetrieveHierarchy(const TArray<Id>& roots, TArray<Id>& children);
		void RemoveIgnoredEntities(TArray<Id>& entities);
		void MapIdsToIndices();

	protected:
		TypeId ProvideTypeId() const override
		{
			return p::GetTypeId<EntityWriter>();
		}
	};

	void P_API Read(p::Reader& ct, p::Id& val);
	void P_API Write(p::Writer& ct, p::Id val);
#pragma endregion Serialization


////////////////////////////////
// POOLS
//
#pragma region Pools
	enum class PoolRemovePolicy : u8
	{
		// Moves the last component into the removed slot.
		Swap,
		// Destroys the component and keeps its slot as a tombstone for reuse.
		InPlace
	};

	/** Removal policy of a component's pool. Components override it with a
	 * `static constexpr PoolRemovePolicy removePolicy = ...;` member; default is InPlace. */
	template<typename T>
	struct TComponentRemovePolicy
	{
		static constexpr PoolRemovePolicy value = PoolRemovePolicy::InPlace;
	};

	template<typename T>
	requires requires { T::removePolicy; }
	struct TComponentRemovePolicy<T>
	{
		static constexpr PoolRemovePolicy value = PoolRemovePolicy(T::removePolicy);
	};


	/** Iterates the Ids contained in a pool */
	struct P_API PoolIterator final
	{
		using difference_type   = typename Id::Difference;
		using value_type        = Id;
		using pointer           = const value_type*;
		using reference         = const value_type&;
		using iterator_category = std::random_access_iterator_tag;

	private:
		const TArray<Id>* idList = nullptr;
		difference_type offset   = NO_INDEX;


	public:

		PoolIterator() = default;

		PoolIterator(const TArray<Id>& idList, const difference_type offset)
		    : idList{&idList}, offset{offset}
		{}

		PoolIterator& operator++()
		{
			return ++offset, *this;
		}

		PoolIterator operator++(int)
		{
			PoolIterator orig = *this;
			return ++(*this), orig;
		}

		PoolIterator& operator--()
		{
			return --offset, *this;
		}

		PoolIterator operator--(int)
		{
			PoolIterator orig = *this;
			return operator--(), orig;
		}

		PoolIterator& operator+=(const difference_type value)
		{
			offset += value;
			return *this;
		}

		PoolIterator operator+(const difference_type value) const
		{
			PoolIterator copy = *this;
			return (copy += value);
		}

		PoolIterator& operator-=(const difference_type value)
		{
			return (*this += -value);
		}

		PoolIterator operator-(const difference_type value) const
		{
			return (*this + -value);
		}

		difference_type operator-(const PoolIterator& other) const
		{
			return offset - other.offset;
		}

		bool operator==(const PoolIterator& other) const
		{
			return other.offset == offset;
		}

		auto operator<=>(const PoolIterator& other) const
		{
			return offset <=> other.offset;
		}

		reference operator[](const difference_type value) const
		{
			return idList->Data()[Index() + value];
		}

		pointer operator->() const
		{
			return idList->Data() + Index();
		}

		reference operator*() const
		{
			return *operator->();
		}

		constexpr difference_type Index() const noexcept
		{
			return offset;
		}
	};

	struct P_API IPool
	{
		using Index           = Id::Index;
		using Iterator        = PoolIterator;
		using ReverseIterator = std::reverse_iterator<Iterator>;

	protected:
		TypeId typeId;


	public:
		IPool(TypeId typeId) : typeId{typeId} {}
		virtual ~IPool() {}

		// Returns the data pointer of a component if contained
		virtual bool Has(Id id) const                  = 0;
		virtual i32 Size() const                       = 0;
		virtual void* AddDefault(Id id)                = 0;
		virtual bool Remove(Id id)                     = 0;
		virtual void RemoveUnsafe(Id id)               = 0;
		virtual i32 Remove(TView<const Id> ids)        = 0;
		virtual void RemoveUnsafe(TView<const Id> ids) = 0;
		virtual void* TryGetVoid(Id id)                = 0;
		virtual void Clear()                           = 0;
		virtual TUniquePtr<IPool> Clone()              = 0;
		virtual const TArray<Id>& GetIdList() const    = 0;

		/** @return true when the pool holds no components. */
		bool IsEmpty() const
		{
			return Size() <= 0;
		}

		TypeId GetTypeId() const
		{
			return typeId;
		}

		/** @return true when this pool's state can be deep-copied into another context.
		 * Pools without copyable state of their own (CRemoved is a view over IdRegistry)
		 * return false and are recreated in the destination instead. */
		virtual bool IsCopyable() const
		{
			return true;
		}

		// Standard functions:
	public:

		Iterator begin() const;
		Iterator end() const;
		Iterator cbegin() const;
		Iterator cend() const;
		ReverseIterator rbegin() const;
		ReverseIterator rend() const;
		ReverseIterator crbegin() const;
		ReverseIterator crend() const;
	};

	i32 GetSmallestPool(TView<const IPool* const> pools);

	struct P_API ComponentPool : public IPool
	{
	protected:
		TPageBuffer<i32, 4096> idIndices;
		TArray<Id> idList;
		Arena* arena         = nullptr;
		i32 lastRemovedIndex = NO_INDEX;


		ComponentPool(TypeId typeId);
		ComponentPool(const ComponentPool& other);
		ComponentPool(ComponentPool&& other) noexcept;
		ComponentPool& operator=(const ComponentPool& other) noexcept;
		ComponentPool& operator=(ComponentPool&& other) noexcept;


	public:
		virtual ~ComponentPool() {}


		inline i32 GetIndexFromId(const Index index) const
		{
			return idIndices[index];
		}
		inline i32 GetIndexFromId(const Id id) const
		{
			return GetIndexFromId(id.GetIndex());
		}
		Id GetIdFromIndex(i32 index) const
		{
			return index < idList.Size() ? idList[index] : NoId;
		}

		bool Has(Id id) const override
		{
			const i32* const index = idIndices.At(id.GetIndex());
			return index && *index != NO_INDEX;
		}

		Iterator Find(const Id id) const
		{
			const i32* const index = idIndices.At(id.GetIndex());
			return index && *index != NO_INDEX ? Iterator{idList, *index} : end();
		}

		i32 Size() const override
		{
			return idList.Size();
		}

		const TArray<Id>& GetIdList() const override
		{
			return idList;
		}

	protected:

		Index EmplaceId(const Id id, bool forceBack);

		void PopId(Id id);

		void PopSwapId(Id id);

		void ClearIds();

	private:

		void BindOnPageAllocated();
	};


	template<typename T>
	struct TPool : public ComponentPool
	{
	private:
		TPageBuffer<T, TComponentPageSize<T>::value> data;


	public:
		static constexpr PoolRemovePolicy removePolicy = TComponentRemovePolicy<Mut<T>>::value;

		TPool(p::IdContext& ctx) : ComponentPool(p::GetTypeId<T>()), data{*arena} {}
		TPool(const TPool& other) : ComponentPool(other), data{*arena}
		{
			if constexpr (!p::IsEmpty<T>)
			{
				data.Reserve(Size());
				i32 u = 0;
				for (i32 i = 0; i < other.Size(); ++i)
				{
					const Id id = other.idList[i];
					if (!IsNone(id))
					{
						if constexpr (IsCopyConstructible<T>)
						{
							data.Insert(u, other.data[i]);
						}
						else
						{
							data.Insert(u);
						}
						++u;
					}
				}
			}
		}
		TPool(TPool&& other) noexcept : ComponentPool(Move(other)), data{Move(other.data)} {}
		TPool& operator=(const TPool& other)
		{
			if (this != &other)
			{
				Clear();
				ComponentPool::operator=(other);
				data = TPageBuffer<T, TComponentPageSize<T>::value>{*arena};

				if constexpr (!p::IsEmpty<T>)
				{
					data.Reserve(Size());
					i32 u = 0;
					for (i32 i = 0; i < other.Size(); ++i)
					{
						const Id id = other.idList[i];
						if (!IsNone(id))
						{
							if constexpr (IsCopyConstructible<T>)
							{
								data.Insert(u, other.data[i]);
							}
							else
							{
								data.Insert(u);
							}
							++u;
						}
					}
				}
			}
			return *this;
		}
		TPool& operator=(TPool&& other) noexcept
		{
			if (this != &other)
			{
				Clear();
				ComponentPool::operator=(Move(other));
				data = Move(other.data);
			}
			return *this;
		}
		~TPool() override
		{
			Clear();
		}

		void* AddDefault(Id id) override
		{
			if constexpr (p::IsEmpty<T>)
			{
				Add(id);
				return nullptr;
			}
			else
			{
				return &Add(id);
			}
		}

		template<typename... Args>
		auto Add(Id id, Args&&... args) -> Select<p::IsEmpty<T>, void, T&>
		{
			if (Has(id))
			{
				if constexpr (!p::IsEmpty<T>)
				{
					return (Get(id) = T{p::Fwd<Args>(args)...});
				}
			}
			else
			{
				const auto index = EmplaceId(id, false);
				if constexpr (!p::IsEmpty<T>)
				{
					data.Reserve(index + 1u);
					T* const value = data.Insert(index, p::Fwd<Args>(args)...);
					return *value;
				}
			}
		}

		template<typename It>
		void Add(It first, It last, const T& value = {}) requires(IsCopyConstructible<T>)
		{
			const sizet numToAdd = std::distance(first, last);
			const sizet newSize  = Size() + numToAdd;
			idList.Reserve(newSize);
			if constexpr (!p::IsEmpty<T>)
			{
				data.Reserve(newSize);
			}

			for (It it = first; it != last; ++it)
			{
				const Id id = *it;
				if (Has(id))
				{
					if constexpr (!p::IsEmpty<T>)
					{
						Get(id) = value;
					}
				}
				else
				{
					const auto index = EmplaceId(id, false);
					if constexpr (!p::IsEmpty<T>)
					{
						data.Insert(index, value);
					}
				}
			}
		}

		template<typename It, typename CIt>
		void Add(It first, It last, CIt from)
		    requires(IsSame<std::decay_t<typename std::iterator_traits<CIt>::value_type>, T>)
		{
			const sizet numToAdd = std::distance(first, last);
			const sizet newSize  = Size() + numToAdd;
			idList.Reserve(newSize);
			if constexpr (!p::IsEmpty<T>)
			{
				data.Reserve(newSize);
			}

			for (It it = first; it != last; ++it, ++from)
			{
				const Id id = *it;
				if (Has(id))
				{
					if constexpr (!IsCopyConstructible<T>)
					{
						// Ignore reference value since we can only move
						Get(id) = Move(T{});
					}
					else if constexpr (!p::IsEmpty<T>)
					{
						Get(id) = *from;
					}
				}
				else
				{
					const auto index = EmplaceId(id, false);
					if constexpr (!p::IsEmpty<T>)
					{
						if constexpr (!IsCopyConstructible<T>)
						{
							// Ignore reference value since we can only move
							data.Insert(index, {});
						}
						else
						{
							data.Insert(index, *from);
						}
					}
				}
			}
		}

		bool Remove(Id id) override
		{
			if (Has(id))
			{
				RemoveUnsafe(id);
				return true;
			}
			return false;
		}

		void RemoveUnsafe(Id id) override
		{
			P_Check(Has(id));
			if constexpr (removePolicy == PoolRemovePolicy::InPlace)
			{
				Pop(id);
			}
			else
			{
				PopSwap(id);
			}
		}

		i32 Remove(TView<const Id> ids) override
		{
			i32 removed = 0;
			if constexpr (removePolicy == PoolRemovePolicy::InPlace)
			{
				for (Id id : ids)
				{
					if (Has(id))
					{
						Pop(id);
						++removed;
					}
				}
			}
			else
			{
				for (Id id : ids)
				{
					if (Has(id))
					{
						PopSwap(id);
						++removed;
					}
				}
			}
			return removed;
		}

		void RemoveUnsafe(TView<const Id> ids) override
		{
			if constexpr (removePolicy == PoolRemovePolicy::InPlace)
			{
				for (Id id : ids)
				{
					P_Check(Has(id));
					Pop(id);
				}
			}
			else
			{
				for (Id id : ids)
				{
					P_Check(Has(id));
					PopSwap(id);
				}
			}
		}

		T& Get(Id id) requires(!p::IsEmpty<T>)
		{
			P_Check(Has(id));
			const i32 index = GetIndexFromId(id);
			return data[index];
		}

		const T& Get(Id id) const requires(!p::IsEmpty<T>)
		{
			P_Check(Has(id));
			return data[GetIndexFromId(id)];
		}

		T* TryGet(Id id)
		{
			if constexpr (!p::IsEmpty<T>)
			{
				const i32* const index = idIndices.At(id.GetIndex());
				if (index && *index != NO_INDEX)    // Has(id)
				{
					return &data[*index];
				}
			}
			return nullptr;
		}

		const T* TryGet(Id id) const
		{
			if constexpr (!p::IsEmpty<T>)
			{
				const i32* const index = idIndices.At(id.GetIndex());
				if (index && *index != NO_INDEX)    // Has(id)
				{
					return &data[*index];
				}
			}
			return nullptr;
		}

		void* TryGetVoid(Id id) override
		{
			return TryGet(id);
		}

		TUniquePtr<IPool> Clone() override
		{
			return p::MakeUnique<TPool<T>>(*this);
		}

		void Reserve(sizet size)
		{
			idList.Reserve(size);
			if constexpr (!p::IsEmpty<T>)
			{
				if (size > Size())
				{
					data.Reserve(size);
				}
			}
		}

		void ReserveMore(sizet size)
		{
			Reserve(Size() + size);
		}

		void Shrink()
		{
			idList.Shrink();
			if constexpr (!p::IsEmpty<T>)
			{
				data.Shrink(idList.Size());
			}
		}

		void Clear() override
		{
			if constexpr (!p::IsEmpty<T>)
			{
				if constexpr (!IsTriviallyDestructible<T>)
				{
					if (lastRemovedIndex == NO_INDEX)
					{
						for (i32 i = 0; i < Size(); ++i)
						{
							data.RemoveAt(i);
						}
					}
					else
					{
						for (i32 i = 0; i < Size(); ++i)
						{
							if (!IsNone(idList[i]))
							{
								data.RemoveAt(i);
							}
						}
					}
				}
				data.Clear();
			}
			ClearIds();
		}

		/*! @brief Removes all NoId from pool */
		void Compact()
		{
			i32 from = idList.Size();
			for (; from && IsNone(idList[from - 1]); --from)
			{}

			for (i32 to = lastRemovedIndex; to != NO_INDEX && from;)
			{
				const Index nextFree = idList[to].GetIndex();
				if (to < from)
				{
					--from;

					if constexpr (!p::IsEmpty<T>)
					{
						data.Insert(to, p::Move(data[from]));
						data.RemoveAt(from);
					}

					idList[to]                       = idList[from];
					idIndices[idList[to].GetIndex()] = to;

					for (; from && IsNone(idList[from - 1]); --from)
					{}
				}
				to = (nextFree == Id::indexMask) ? NO_INDEX : i32(nextFree);
			}

			lastRemovedIndex = NO_INDEX;
			idList.Resize(from);
		}

		void Swap(const Id a, const Id b)
		{
			P_CheckMsg(Has(a), "Set does not contain entity");
			P_CheckMsg(Has(b), "Set does not contain entity");
			if (a == b)
			{
				return;
			}

			i32& aListIdx = idIndices[a.GetIndex()];
			i32& bListIdx = idIndices[b.GetIndex()];

			p::Swap(idList[aListIdx], idList[bListIdx]);
			p::Swap(aListIdx, bListIdx);
			if constexpr (!p::IsEmpty<T>)
			{
				data.Swap(aListIdx, bListIdx);
			}
		}

	private:
		void PopSwap(Id id)
		{
			if constexpr (!p::IsEmpty<T>)
			{
				const i32 index     = GetIndexFromId(id);
				const i32 lastIndex = Size() - 1u;
				if (index != lastIndex)
				{
					data.Swap(index, lastIndex);
				}
				data.RemoveAt(lastIndex);
			}
			PopSwapId(id);
		}

		void Pop(Id id)
		{
			if constexpr (!p::IsEmpty<T>)
			{
				data.RemoveAt(GetIndexFromId(id));
			}
			PopId(id);
		}
	};

	// CRemoved pool is special in the sense that it acts as an interface to deferred removals in
	// the IdRegistry
	template<>
	struct P_API TPool<CRemoved> : public IPool
	{
		friend IdContext;
		using T = CRemoved;

		p::IdRegistry* idRegistry = nullptr;

	public:
		TPool(p::IdContext& ctx);
		TPool(const TPool& other) = delete;
		TPool(TPool&& other)      = delete;
		TPool& operator=(const TPool& other)
		{
			return *this;
		}

		bool Has(Id id) const override
		{
			return GetIdList().ContainsSorted(id);
		}

		i32 Size() const override;

		bool IsEmpty() const
		{
			return Size() > 0;
		}

		bool IsCopyable() const override
		{
			return false;
		}

		void* AddDefault(Id id) override
		{
			Add(id, {});
			return nullptr;
		}

		void Add(Id id, CRemoved);

		template<typename It>
		void Add(It first, It last, const T& value = {}) requires(IsCopyConstructible<T>)
		{}

		template<typename It, typename CIt>
		void Add(It first, It last, CIt from)
		    requires(IsSame<std::decay_t<typename std::iterator_traits<CIt>::value_type>, T>)
		{}

		bool Remove(Id id) override
		{
			return false;
		}

		void RemoveUnsafe(Id id) override {}

		i32 Remove(TView<const Id> ids) override
		{
			return 0;
		}

		void RemoveUnsafe(TView<const Id> ids) override {}

		T* TryGet(Id id)
		{
			return nullptr;
		}

		const T* TryGet(Id id) const
		{
			return nullptr;
		}

		void* TryGetVoid(Id id) override
		{
			return nullptr;
		}

		TUniquePtr<IPool> Clone() override
		{
			return {};    // Can not clone
		}

		void Clear() override {}

		const TArray<Id>& GetIdList() const override;
	};


	struct P_API PoolInstance
	{
		TypeId componentId{};
		TUniquePtr<IPool> pool;

		PoolInstance(TypeId componentId, TUniquePtr<IPool>&& pool);
		PoolInstance(PoolInstance&& other) noexcept;
		explicit PoolInstance(const PoolInstance& other);
		PoolInstance& operator=(PoolInstance&& other) noexcept;
		PoolInstance& operator=(const PoolInstance& other);
		TypeId GetId() const
		{
			return componentId;
		}
		IPool* GetPool() const
		{
			return pool.Get();
		}
		bool operator<(const PoolInstance& other) const
		{
			return componentId.GetId() < other.componentId.GetId();
		}
	};

	struct P_API SortLessPools
	{
		bool operator()(const PoolInstance& a, const PoolInstance& b) const
		{
			return a.GetId() < b.GetId();
		}
		bool operator()(TypeId a, const PoolInstance& b) const
		{
			return a < b.GetId();
		}
		bool operator()(const PoolInstance& a, TypeId b) const
		{
			return a.GetId() < b;
		}
	};
#pragma endregion Pools


////////////////////////////////
// OPERATIONS
//
#pragma region Operations
	/**
	 * IdOperations contains shared logic to view and edit components and statics in Contexts and
	 * Scopes This class assumes GetPool and AssurePool are present in Parent
	 */
	template<typename Parent>
	struct TIdOperations
	{
		const Parent& AsParent() const
		{
			return *static_cast<const Parent*>(this);
		}

		template<typename Component>
		CopyConst<TPool<Mut<Component>>, Component>& AssurePool() const
		{
			return AsParent().template AssurePool<Component>();
		}

		template<typename Component>
		CopyConst<TPool<Mut<Component>>, Component>* GetPool() const
		{
			return AsParent().template GetPool<Component>();
		}

		IdContext& GetContext() const
		{
			return AsParent().GetContext();
		}

		template<typename Component>
		i32 PoolSize() const
		{
			const auto* pool = GetPool<const Component>();
			return pool ? pool->Size() : 0;
		}

		bool IsValid(Id id) const
		{
			return GetContext().IsValid(id);
		}

		template<typename Component>
		bool Has(Id id) const
		{
			const auto* pool = GetPool<const Component>();
			return pool && pool->Has(id);
		}
		template<typename... Component>
		bool Has(Id id) const requires(sizeof...(Component) > 1)
		{
			return (Has<Component>(id) && ...);
		}

		template<typename Component, EModifyStore Store = EModifyStore::Copy>
		void Modify(TView<const Id> ids, TPool<Component>* pool = nullptr) const
		{
			auto& mdfdPool = AssurePool<CMdfd<Component>>();
			if constexpr (StoresLastModified<Component>)
			{
				// Keeping the live value requires storing a copy of its previous value
				if constexpr (Store == EModifyStore::Copy)
				{
					static_assert(IsCopyConstructible<Component>,
					    "Components marked ModifyOnGet must be copy constructible, "
					    "otherwise their last modified value can't be stored.");
				}
				else
				{
					static_assert(IsCopyConstructible<Component> || IsMoveConstructible<Component>,
					    "Components marked ModifyOnAdd or ModifyOnRemove must be copy or move "
					    "constructible, otherwise their last modified value can't be stored.");
				}

				if (!pool)
				{
					pool = GetPool<Component>();
					if (!pool)
					{
						return;
					}
				}

				mdfdPool.ReserveMore(ids.Size());
				for (Id id : ids)
				{
					if (!mdfdPool.Has(id))    // If we store value, we only add if it it wasn't
					                          // modified already
					{
						Component* comp = pool->TryGet(id);
						if constexpr (Store == EModifyStore::Move && IsMoveConstructible<Component>)
						{
							mdfdPool.Add(
							    id, comp ? CMdfd<Component>{p::Move(*comp)} : CMdfd<Component>{});
						}
						else
						{
							mdfdPool.Add(id, comp ? CMdfd<Component>{*comp} : CMdfd<Component>{});
						}
					}
				}
			}
			else
			{
				mdfdPool.Add(ids.begin(), ids.end(), CMdfd<Component>{});
			}
		}

		template<typename Component>
		bool IsModified(Id id) const
		{
			return Has<CMdfd<Mut<Component>>>(id);
		}

		template<typename Component>
		decltype(auto) Add(Id id, Component&& value = {}) const requires(IsMutable<Component>)
		{
			P_Check(IsValid(id));
			auto& pool = AssurePool<Component>();
			if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnAdd))
			{
				Modify<Component, EModifyStore::Move>(id, &pool);
			}
			return pool.Add(id, p::Fwd<Component>(value));
		}
		template<typename Component>
		decltype(auto) Add(Id id, const Component& value) const requires(IsMutable<Component>)
		{
			P_Check(IsValid(id));
			auto& pool = AssurePool<Component>();
			if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnAdd))
			{
				Modify<Component, EModifyStore::Move>(id, &pool);
			}
			return pool.Add(id, value);
		}

		// Add component to an entities (if they dont have it already)
		template<typename... Component>
		void Add(Id id) const requires((IsMutable<Component> && ...) && sizeof...(Component) > 1)
		{
			(Add<Component>(id), ...);
		}

		// Add component to many entities (if they dont have it already)
		template<typename Component>
		decltype(auto) AddN(TView<const Id> ids, const Component& value = {}) const
		{
			auto& pool = AssurePool<Component>();
			if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnAdd))
			{
				Modify<Component, EModifyStore::Move>(ids, &pool);
			}
			return pool.Add(ids.begin(), ids.end(), value);
		}

		template<typename Component>
		void AddN(TView<const Id> ids, const TView<const Component>& values)
		{
			P_Check(ids.Size() == values.Size());
			auto& pool = AssurePool<Component>();
			if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnAdd))
			{
				Modify<Component, EModifyStore::Move>(ids, &pool);
			}
			pool.Add(ids.begin(), ids.end(), values.begin());
		}

		// Add components to many entities (if they dont have it already)
		template<typename... Component>
		void AddN(TView<const Id> ids) const
		    requires((IsMutable<Component> && ...) && sizeof...(Component) > 1)
		{
			(AddN<Component>(ids), ...);
		}


		template<typename Component>
		void Remove(const Id id) const requires(IsMutable<Component>)
		{
			if (auto* pool = GetPool<Component>())
			{
				if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnRm))
				{
					Modify<Component, EModifyStore::Move>(id, pool);
				}
				pool->Remove(id);
			}
		}
		template<typename... Component>
		void Remove(const Id id) const requires(sizeof...(Component) > 1)
		{
			(Remove<Component>(id), ...);
		}
		template<typename Component>
		void Remove(TView<const Id> ids) const requires(IsMutable<Component>)
		{
			if (auto* pool = GetPool<Component>())
			{
				if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnRm))
				{
					Modify<Component, EModifyStore::Move>(ids, pool);
				}
				pool->Remove(ids);
			}
		}
		template<typename... Component>
		void Remove(TView<const Id> ids) const requires(sizeof...(Component) > 1)
		{
			(Remove<Component>(ids), ...);
		}

		template<typename Component>
		Component& Get(Id id) const
		{
			auto* const pool = GetPool<Component>();
			P_Check(pool);
			if constexpr (IsMutable<Component>
			              && HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnGet))
			{
				Modify<Component, EModifyStore::Copy>(id, pool);
			}
			return pool->Get(id);
		}

		template<typename Component>
		Component* TryGet(Id id) const
		{
			if (auto* const pool = GetPool<Component>()) [[likely]]
			{
				Component* value = pool->TryGet(id);
				if constexpr (IsMutable<Component>
				              && HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnGet))
				{
					if (value)
					{
						Modify<Component, EModifyStore::Copy>(id, pool);
					}
				}
				return value;
			}
			return nullptr;
		}

		template<typename Component>
		Component& GetOrAdd(Id id) const requires(IsMutable<Component>)
		{
			auto& pool = AssurePool<Component>();

			if (pool.Has(id))
			{
				if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnGet))
				{
					Modify<Component, EModifyStore::Copy>(id, &pool);
				}
				return pool.Get(id);
			}
			else
			{
				if constexpr (HasAnyTypeStaticFlags<Component>(TF_ECS_ModifyOnAdd))
				{
					Modify<Component, EModifyStore::Move>(id, &pool);
				}
				return pool.Add(id);
			}
		}

		template<typename... Component>
		void ClearPool() const
		{
			(GetPool<Component>()->Clear(), ...);
		}
	};
#pragma endregion Operations


////////////////////////////////
// CONTEXT
//
#pragma region Context
	enum class IdRemovePolicy : u8
	{
		Instant,
		Deferred
	};

	struct P_API SortLessStatics
	{
		bool operator()(const OwnPtr& a, const OwnPtr& b) const
		{
			return a.GetId() < b.GetId();
		}    // namespace p

		bool operator()(TypeId a, const OwnPtr& b) const
		{
			return a < b.GetId();
		}

		bool operator()(const OwnPtr& a, TypeId b) const
		{
			return a.GetId() < b;
		}
	};

	struct P_API IdContext : public TIdOperations<IdContext>
	{
	private:
		TUniquePtr<PTArena> componentArena;
		TUniquePtr<PTArena> staticArena;
		Arena* arena = nullptr;
		IdRegistry idRegistry;
		mutable TArray<PoolInstance> pools;
		TArray<OwnPtr> statics;
		IdRemovePolicy removePolicy = IdRemovePolicy::Instant;


	public:
		IdContext(Arena& arena = GetCurrentArena());
		~IdContext()
		{
			Reset();
		}
		explicit IdContext(const IdContext& other) noexcept;
		explicit IdContext(IdContext&& other) noexcept;
		IdContext& operator=(const IdContext& other) noexcept;
		IdContext& operator=(IdContext&& other) noexcept;

		const Arena& GetComponentArena() const
		{
			return *componentArena.Get();
		}

		const Arena& GetStaticArena() const
		{
			return *staticArena.Get();
		}

#pragma region Entities
		// Reflection helpers
		void* AddByTypeId(TypeId typeId, Id id);
		void RemoveByTypeId(TypeId typeId, Id id);

		const IdRegistry& GetIdRegistry() const
		{
			return idRegistry;
		}
		IdRegistry& GetIdRegistry()
		{
			return idRegistry;
		}
		bool IsValid(Id id) const;
		bool WasRemoved(Id id) const;
		bool IsOrphan(const Id id) const;

		template<typename Callback>
		void Each(Callback cb) const
		{
			idRegistry.Each(cb);
		}

		u32 Size() const
		{
			return idRegistry.Size();
		}

		template<typename Callback>
		void EachOrphan(Callback cb) const
		{
			Each([this, &cb](const Id id)
			{
				if (IsOrphan(id))
				{
					cb(id);
				}
			});
		}

		template<typename Component>
		void ClearPool()
		{
			if (auto* pool = GetPool<Component>())
			{
				pool->Clear();
			}
		}

		template<typename... Component>
		void ClearPool() requires(sizeof...(Component) > 1)
		{
			(ClearPool<Component>(), ...);
		}

		void Reset(bool keepStatics = false);

		IdContext& GetContext() const
		{
			return *const_cast<IdContext*>(this);
		}

		// Finds or creates a pool
		template<typename T>
		TPool<Mut<T>>& AssurePool() const;

		IPool* GetPool(TypeId typeId) const;
		void GetPools(TView<const TypeId> typeIds, TArray<IPool*>& outPools) const;
		void GetPools(TView<const TypeId> typeIds, TArray<const IPool*>& outPools) const
		{
			GetPools(typeIds, reinterpret_cast<TArray<IPool*>&>(outPools));
		}

		template<typename T>
		CopyConst<TPool<Mut<T>>, T>* GetPool() const
		{
			return static_cast<CopyConst<TPool<Mut<T>>, T>*>(GetPool(GetTypeId<Mut<T>>()));
		}

		const TArray<PoolInstance>& GetPools() const
		{
			return pools;
		}
#pragma endregion Entities

#pragma region Statics
		void* TryGetStatic(TypeId typeId);
		const void* TryGetStatic(TypeId typeId) const;
		bool HasStatic(TypeId typeId) const;
		bool RemoveStatic(TypeId typeId);

		template<typename Static>
		Static& SetStatic();
		template<typename Static>
		Static& SetStatic(Static&& value);
		template<typename Static>
		Static& SetStatic(const Static& value);
		template<typename Static>
		Static& GetOrSetStatic();
		template<typename Static>
		Static& GetOrSetStatic(Static&& newValue);
		template<typename Static>
		Static& GetOrSetStatic(const Static& newValue);
		template<typename Static>
		Static& GetStatic()
		{
			return *TryGetStatic<Static>();
		}
		template<typename Static>
		const Static& GetStatic() const
		{
			return *TryGetStatic<Static>();
		}
		template<typename Static>
		Static* TryGetStatic()
		{
			return static_cast<Static*>(TryGetStatic(GetTypeId<Mut<Static>>()));
		}
		template<typename Static>
		const Static* TryGetStatic() const
		{
			return static_cast<const Static*>(TryGetStatic(GetTypeId<Mut<Static>>()));
		}
		template<typename Static>
		bool HasStatic() const
		{
			return HasStatic(GetTypeId<Mut<Static>>());
		}
		template<typename Static>
		bool RemoveStatic()
		{
			return RemoveStatic(GetTypeId<Mut<Static>>());
		}
#pragma endregion Statics

	private:
		void CopyFrom(const IdContext& other);
		void MoveFrom(IdContext&& other);

		static OwnPtr& FindOrAddStaticPtr(
		    TArray<OwnPtr>& statics, const TypeId typeId, bool* bAdded = nullptr);

		template<typename T>
		PoolInstance CreatePoolInstance() const;
	};
#pragma endregion Context


////////////////////////////////
// ID SCOPES
//
#pragma region IdScopes
	template<typename T>
	struct TIsAutoModified
	{
		static constexpr bool value = HasAnyTypeStaticFlags<T>(TF_ECS_ModifyOnEdit);
	};


	// Base for TIdScope. Assumes all types are mutable (not const)
	template<typename W, typename... R>
	struct TIdScopeBase : public TIdOperations<TIdScopeBase<W, R...>>
	{
		template<typename W2, typename... R2>
		friend struct TIdScopeBase;

	private:
		using ModifyWrites = W::template Filter<TIsAutoModified>::template Wrap<CMdfd>;
		using ModifyReads = TTypeList<R...>::template Filter<TIsAutoModified>::template Wrap<CMdfd>;

	public:
		using WDependencies  = W::template Append<ModifyWrites>;
		using RDependencies  = TTypeList<R...>::template Append<ModifyReads>;
		using RWDependencies = RDependencies::template Append<WDependencies>::Deduplicate;
		using Pools          = RWDependencies::template WrapPtr<TPool>;
		using Tuple          = Pools::template To<std::tuple>;

	protected:
		IdContext& context;
		Tuple pools;

	public:
		TIdScopeBase(IdContext& context)
		    : context{context}
		    , pools(RWDependencies::Call([&context]<typename... T>
		{
			return Tuple{&context.AssurePool<T>()...};
		}))
		{}
		TIdScopeBase(const TIdScopeBase& other) : context{other.context}, pools{other.pools} {}

		// Construct a child scope (super-set) from another scope
		template<typename... T2>
		TIdScopeBase(const TIdScopeBase<T2...>& other) : context{other.context}
		{
			using Other = TIdScopeBase<T2...>;

			constexpr bool validReads = RWDependencies::Call([]<typename... T>()
			{
				return (Other::template IsReadable<T>() && ...);
			});

			constexpr bool validWrites = WDependencies::Call([]<typename... T>()
			{
				return (Other::template IsWritable<T>() && ...);
			});

			static_assert(
			    validReads, "Parent scope lacks read dependencies required by this scope.");
			static_assert(
			    validWrites, "Parent scope lacks *write* dependencies required by this scope.");

			// Prevent compiler errors, we already have static_asserts
			if constexpr (validReads && validWrites)
			{
				pools = RWDependencies::Call([&other]<typename... T>
				{
					return Tuple{std::get<TPool<T>*>(other.pools)...};
				});
			}
		}


		template<typename Component>
		TPool<Mut<Component>>* GetPool() const requires(IsMutable<Component>)
		{
			static_assert(IsWritable<Component>(), "Can't modify components of this type");
			if constexpr (IsWritable<Component>())    // Prevent missleading errors if condition
			                                          // fails
			{
				return std::get<TPool<Mut<Component>>*>(pools);
			}
			else
			{
				return nullptr;
			}
		}

		template<typename Component>
		const TPool<Mut<Component>>* GetPool() const requires(IsConst<Component>)
		{
			static_assert(IsReadable<Component>(), "Can't read components of this type");
			if constexpr (IsReadable<Component>())    // Prevent missleading errors if condition
			                                          // fails
			{
				return std::get<TPool<Mut<Component>>*>(pools);
			}
			else
			{
				return nullptr;
			}
		}

		template<typename Component>
		TPool<Component>& AssurePool() const requires(IsMutable<Component>)
		{
			return *GetPool<Component>();
		}

		template<typename Component>
		const TPool<Mut<Component>>& AssurePool() const requires(IsConst<Component>)
		{
			return *GetPool<Component>();
		}


		IdContext& GetContext() const
		{
			return context;
		}

		template<typename Component>
		static constexpr bool IsMdfdType() requires(!HasTypeMember<Component>)
		{
			return false;
		}
		template<typename Component>
		static constexpr bool IsMdfdType() requires(HasTypeMember<Component>)
		{
			return IsSame<CMdfd<typename Component::Type>, Component>;
		}

		template<typename Component>
		static constexpr bool IsReadable()
		{
			return RWDependencies::template Contains<Mut<Component>>();
		}

		template<typename Component>
		static constexpr bool IsWritable()
		{
			return IsMutable<Component> && WDependencies::template Contains<Component>();
		}


#pragma region Statics
		// TODO: Implement properly with dependency checking and caching
		void* TryGetStatic(TypeId typeId) const
		{
			return GetContext().TryGetStatic(typeId);
		}
		bool HasStatic(TypeId typeId) const
		{
			return GetContext().HasStatic(typeId);
		}
		bool RemoveStatic(TypeId typeId) const
		{
			return GetContext().RemoveStatic(typeId);
		}

		template<typename Static>
		Static& SetStatic() const
		{
			return GetContext().template SetStatic<Static>();
		}
		template<typename Static>
		Static& SetStatic(Static&& value) const
		{
			return GetContext().template SetStatic<Static>(Move(value));
		}
		template<typename Static>
		Static& SetStatic(const Static& value) const
		{
			return GetContext().template SetStatic<Static>(value);
		}
		template<typename Static>
		Static& GetOrSetStatic() const
		{
			return GetContext().template GetOrSetStatic<Static>();
		}
		template<typename Static>
		Static& GetOrSetStatic(Static&& newValue) const
		{
			return GetContext().template GetOrSetStatic<Static>(Move(newValue));
		}
		template<typename Static>
		Static& GetOrSetStatic(const Static& newValue) const
		{
			return GetContext().template GetOrSetStatic<Static>(newValue);
		}
		template<typename Static>
		Static& GetStatic() const
		{
			return GetContext().template GetStatic<Static>();
		}
		template<typename Static>
		Static* TryGetStatic() const
		{
			return GetContext().template TryGetStatic<Static>();
		}
		template<typename Static>
		bool HasStatic() const
		{
			return GetContext().template HasStatic<Static>();
		}
		template<typename Static>
		bool RemoveStatic()
		{
			return GetContext().template RemoveStatic<Static>();
		}
#pragma endregion Statics
	};


	template<typename... T>
	struct Writes : public TTypeList<T...>
	{};

	template<typename... R>
	struct TIdScope : public TIdScopeBase<Writes<>, Mut<R>...>
	{
		using TIdScopeBase<Writes<>, Mut<R>...>::TIdScopeBase;
	};

	template<typename... W, typename... R>
	struct TIdScope<Writes<W...>, R...> : public TIdScopeBase<Writes<Mut<W>...>, Mut<R>...>
	{
		using TIdScopeBase<Writes<Mut<W>...>, Mut<R>...>::TIdScopeBase;
	};


	template<typename... T>
	using TIdScopeRef = const TIdScope<T...>&;

	struct IdScope : public TIdOperations<IdScope>
	{
	protected:

		IdContext& context;
		// TArray<TypeAccess> types;
		TArray<IPool*> pools;


	public:
		IdScope(IdContext& ctx, const TArray<TypeId>& types) : context{ctx} {}

		template<typename... T>
		IdScope(TIdScopeRef<T...> scope) : context{scope.context}
		{}

		template<typename Component>
		TPool<Mut<Component>>* GetPool() const requires(IsMutable<Component>)
		{
			return nullptr;
		}

		template<typename Component>
		const TPool<Mut<Component>>* GetPool() const requires(IsConst<Component>)
		{
			return nullptr;
		}

	private:

		i32 GetPoolIndex() const
		{
			return 0;
		}
	};
#pragma endregion IdScopees


////////////////////////////////
// FILTERING
//
#pragma region Filtering

	/** Remove ids containing a component. Does not guarantee order. */
	P_API void ExcludeIdsWith(const IPool* pool, TArray<Id>& ids, Shrink shouldShrink = Shrink::No);

	/** Remove ids containing a component. Guarantees order. */
	P_API void ExcludeIdsWithStable(
	    const IPool* pool, TArray<Id>& ids, Shrink shouldShrink = Shrink::No);

	/** Remove ids NOT containing a component. Does not guarantee order. */
	P_API void ExcludeIdsWithout(
	    const IPool* pool, TArray<Id>& ids, Shrink shouldShrink = Shrink::No);

	/** Remove ids NOT containing a component. Guarantees order. */
	P_API void ExcludeIdsWithoutStable(
	    const IPool* pool, TArray<Id>& ids, Shrink shouldShrink = Shrink::No);

	P_API void ExcludeIdsWithoutAny(
	    TView<const IPool* const> pools, TArray<Id>& ids, Shrink shouldShrink = Shrink::No);

	P_API void ExcludeIdsWithoutAnyStable(
	    TView<const IPool* const> pools, TArray<Id>& ids, Shrink shouldShrink = Shrink::No);


	/** Find ids containing a component from a list 'source' into 'results'. */
	P_API void FindIdsWith(const IPool* pool, TView<const Id> source, TArray<Id>& results);
	P_API void FindIdsWith(
	    TView<const IPool* const> pools, TView<const Id> source, TArray<Id>& results);

	/** Find ids NOT containing a component from a list 'source' into 'results'. */
	P_API void FindIdsWithout(const IPool* pool, TView<const Id> source, TArray<Id>& results);


	/**
	 * Find and remove ids containing a component from list 'source' into 'results'.
	 * Does not guarantee order.
	 */
	P_API void ExtractIdsWith(const IPool* pool, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No);

	/**
	 * Find and remove ids containing a component from list 'source' into 'results'.
	 * Guarantees order.
	 */
	P_API void ExtractIdsWithStable(const IPool* pool, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No);

	/**
	 * Find and remove ids containing a component from list 'source' into 'results'.
	 * Does not guarantee order.
	 */
	P_API void ExtractIdsWithout(const IPool* pool, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No);

	/**
	 * Find and remove ids not containing a component from list 'source' into 'results'.
	 * Guarantees order.
	 */
	P_API void ExtractIdsWithoutStable(const IPool* pool, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No);


	/** Find all ids containing all of the components */
	P_API void FindAllIdsWith(TView<const IPool* const> pools, TArray<Id>& ids);

	/** Find all ids containing any of the components. Includes possible duplicates */
	P_API void FindAllIdsWithAny(TView<const IPool* const> pools, TArray<Id>& ids);

	/** Find all ids containing any of the components. Prevents duplicates */
	P_API void FindAllIdsWithAnyUnique(TView<const IPool* const> pools, TArray<Id>& ids);

	P_API Id GetFirstIdWith(TView<const IPool* const> pools);


	// Templated API

	/**
	 * Remove ids containing a component. Does not guarantee order.
	 *
	 * @param scope from where to get pools
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWithStable(), ExcludeIdsWithout()
	 */
	template<typename Component, typename Scope>
	void ExcludeIdsWith(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	{
		ExcludeIdsWith(scope.template GetPool<const Component>(), ids, shouldShrink);
	}
	template<typename... Component, typename Scope>
	void ExcludeIdsWith(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	    requires(sizeof...(Component) > 1)
	{
		(ExcludeIdsWith<Component>(scope, ids, shouldShrink), ...);
	}

	/**
	 * Remove ids containing a component. Guarantees order.
	 *
	 * @param scope from where to get pools
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWith(), ExcludeIdsWithoutStable()
	 */
	template<typename Component, typename Scope>
	void ExcludeIdsWithStable(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	{
		ExcludeIdsWithStable(scope.template GetPool<const Component>(), ids, shouldShrink);
	}
	template<typename... Component, typename Scope>
	void ExcludeIdsWithStable(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	    requires(sizeof...(Component) > 1)
	{
		(ExcludeIdsWithStable<Component>(scope, ids, shouldShrink), ...);
	}

	/**
	 * Remove ids matching a predicate. Does not guarantee order.
	 *
	 * @param ids array that will be modified
	 * @param predicate to call for each id
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWith(), ExcludeIdsWithout()
	 */
	template<typename Predicate>
	void ExcludeIdsIf(TArray<Id>& ids, Predicate predicate, Shrink shouldShrink = Shrink::No)
	{
		ids.RemoveIfSwap(p::Fwd(predicate), shouldShrink);
	}

	/**
	 * Remove ids matching a predicate. Does not guarantee order.
	 *
	 * @param ids array that will be modified
	 * @param predicate to call for each id
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWith(), ExcludeIdsWithout()
	 */
	template<typename Predicate>
	void ExcludeIdsIfStable(TArray<Id>& ids, Predicate predicate, Shrink shouldShrink = Shrink::No)
	{
		ids.RemoveIf(Move(predicate), shouldShrink);
	}

	/**
	 * Remove ids NOT containing a component. Does not guarantee order.
	 *
	 * @param scope from where to get pools
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWithoutStable(), ExcludeIdsWith()
	 */
	template<typename Component, typename Scope>
	void ExcludeIdsWithout(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	{
		ExcludeIdsWithout(scope.template GetPool<const Component>(), ids, shouldShrink);
	}

	template<typename... Component, typename Scope>
	void ExcludeIdsWithout(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	    requires(sizeof...(Component) > 1)
	{
		(ExcludeIdsWithout<Component>(scope, ids, shouldShrink), ...);
	}

	/**
	 * Remove ids NOT containing a component. Guarantees order.
	 *
	 * @param scope from where to get pools
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWithout(), ExcludeIdsWithStable()
	 */
	template<typename Component, typename Scope>
	void ExcludeIdsWithoutStable(
	    const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	{
		ExcludeIdsWithoutStable(scope.template GetPool<const Component>(), ids, shouldShrink);
	}
	template<typename... Component, typename Scope>
	void ExcludeIdsWithoutStable(const Scope& scope, TArray<Id>& ids,
	    Shrink shouldShrink = Shrink::No) requires(sizeof...(Component) > 1)
	{
		(ExcludeIdsWithoutStable<Component>(scope, ids, shouldShrink), ...);
	}

	/**
	 * Remove ids NOT containing any of the given components. Does not guarantee order.
	 *
	 * @param scope from where to get pools
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsWithoutStable(), ExcludeIdsWith()
	 */
	template<typename... Component, typename Scope>
	void ExcludeIdsWithoutAny(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	    requires(sizeof...(Component) >= 1)
	{
		ExcludeIdsWithoutAny({scope.template GetPool<const Component>()...}, ids, shouldShrink);
	}

	template<typename... Component, typename Scope>
	void ExcludeIdsWithoutAnyStable(const Scope& scope, TArray<Id>& ids,
	    Shrink shouldShrink = Shrink::No) requires(sizeof...(Component) >= 1)
	{
		ExcludeIdsWithoutAnyStable(
		    {scope.template GetPool<const Component>()...}, ids, shouldShrink);
	}

	/**
	 * Remove ids that are invalid.
	 *
	 * @param scope
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsInvalidStable()
	 */
	template<typename Scope>
	void ExcludeIdsInvalid(const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	{
		ids.RemoveIfSwap([&scope](Id id)
		{
			return !scope.IsValid(id);
		}, shouldShrink);
	}

	/**
	 * Remove ids that are invalid. Guarantees order.
	 *
	 * @param scope
	 * @param ids array that will be modified
	 * @param shouldShrink if true, the ids array will be shrink at the end
	 * @see ExcludeIdsInvalid()
	 */
	template<typename Scope>
	void ExcludeIdsInvalidStable(
	    const Scope& scope, TArray<Id>& ids, Shrink shouldShrink = Shrink::No)
	{
		ids.RemoveIf([&scope](Id id)
		{
			return !scope.IsValid(id);
		}, shouldShrink);
	}


	/** Find ids containing a component from a list 'source' into 'results'. */
	template<typename Component, typename Scope>
	void FindIdsWith(const Scope& scope, const TView<Id>& source, TArray<Id>& results)
	{
		FindIdsWith(scope.template GetPool<const Component>(), source, results);
	}
	template<typename... Component, typename Scope>
	void FindIdsWith(const Scope& scope, const TView<Id>& source, TArray<Id>& results)
	    requires(sizeof...(Component) > 1)
	{
		FindIdsWith({scope.template GetPool<const Component>()...}, source, results);
	}

	template<typename... Component, typename Scope>
	TArray<Id> FindIdsWith(const Scope& scope, const TView<Id>& source)
	{
		TArray<Id> results;
		FindIdsWith<Component...>(scope, source, results);
		return Move(results);
	}

	/** Find ids NOT containing a component from a list 'source' into 'results'. */
	template<typename Component, typename Scope>
	void FindIdsWithout(const Scope& scope, TView<const Id> source, TArray<Id>& results)
	{
		FindIdsWithout(scope.template GetPool<const Component>(), source, results);
	}
	template<typename Component, typename Scope>
	TArray<Id> FindIdsWithout(const Scope& scope, TView<const Id> source)
	{
		TArray<Id> results;
		FindIdsWithout<Component>(scope, source, results);
		return Move(results);
	}

	/**
	 * Find and remove ids containing a component from list 'source' into 'results'.
	 * Does not guarantee order.
	 */
	template<typename Component, typename Scope>
	void ExtractIdsWith(const Scope& scope, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No)
	{
		ExtractIdsWith(scope.template GetPool<const Component>(), source, results, shouldShrink);
	}
	template<typename Component, typename Scope>
	TArray<Id> ExtractIdsWith(
	    const Scope& scope, TArray<Id>& source, Shrink shouldShrink = Shrink::No)
	{
		TArray<Id> results;
		ExtractIdsWith<Component>(scope, source, results, shouldShrink);
		return Move(results);
	}

	/**
	 * Find and remove ids containing a component from list 'source' into 'results'.
	 * Guarantees order.
	 */
	template<typename Component, typename Scope>
	void ExtractIdsWithStable(const Scope& scope, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No)
	{
		ExtractIdsWithStable(
		    scope.template GetPool<const Component>(), source, results, shouldShrink);
	}
	template<typename Component, typename Scope>
	TArray<Id> ExtractIdsWithStable(
	    const Scope& scope, TArray<Id>& source, Shrink shouldShrink = Shrink::No)
	{
		TArray<Id> results;
		ExtractIdsWithStable<Component>(scope, source, results, shouldShrink);
		return Move(results);
	}

	/**
	 * Find and remove ids containing a component from list 'source' into 'results'.
	 * Does not guarantee order.
	 */
	template<typename Component, typename Scope>
	void ExtractIdsWithout(const Scope& scope, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No)
	{
		ExtractIdsWithout(scope.template GetPool<const Component>(), source, results, shouldShrink);
	}
	template<typename Component, typename Scope>
	TArray<Id> ExtractIdsWithout(
	    const Scope& scope, TArray<Id>& source, Shrink shouldShrink = Shrink::No)
	{
		TArray<Id> results;
		ExtractIdsWithout<Component>(scope, source, results, shouldShrink);
		return Move(results);
	}

	/**
	 * Find and remove ids not containing a component from list 'source' into 'results'.
	 * Guarantees order.
	 */
	template<typename Component, typename Scope>
	void ExtractIdsWithoutStable(const Scope& scope, TArray<Id>& source, TArray<Id>& results,
	    Shrink shouldShrink = Shrink::No)
	{
		ExtractIdsWithoutStable(
		    scope.template GetPool<const Component>(), source, results, shouldShrink);
	}
	template<typename Component, typename Scope>
	TArray<Id> ExtractIdsWithoutStable(
	    const Scope& scope, TArray<Id>& source, Shrink shouldShrink = Shrink::No)
	{
		TArray<Id> results;
		ExtractIdsWithoutStable<Component>(scope, source, results, shouldShrink);
		return Move(results);
	}


	/**
	 * Find all ids containing all of the components
	 *
	 * @param scope from where to get pools
	 * @param ids array where matching ids will be added
	 * @see FindAllIdsWithAny()
	 */
	template<typename... Component, typename Scope>
	void FindAllIdsWith(const Scope& scope, TArray<Id>& ids) requires(sizeof...(Component) >= 1)
	{
		FindAllIdsWith({scope.template GetPool<const Component>()...}, ids);
	}


	/**
	 * Find all ids containing all of the components
	 *
	 * @param scope from where to get pools
	 * @return ids array with matching ids
	 * @see FindAllIdsWithAny()
	 */
	template<typename... Component, typename Scope>
	TArray<Id> FindAllIdsWith(const Scope& scope) requires(sizeof...(Component) >= 1)
	{
		TArray<Id> ids;
		FindAllIdsWith<Component...>(scope, ids);
		return Move(ids);
	}

	/**
	 * Find all ids containing any of the components.
	 * Includes possible duplicates
	 *
	 * @param scope from where to get pools
	 * @param ids array where matching ids will be added
	 * @see FindAllIdsWith()
	 */
	template<typename... Component, typename Scope>
	void FindAllIdsWithAny(const Scope& scope, TArray<Id>& ids) requires(sizeof...(Component) >= 1)
	{
		FindAllIdsWithAny({scope.template GetPool<const Component>()...}, ids);
	}

	/**
	 * Find all ids containing any of the components.
	 * Prevents duplicates
	 *
	 * @param scope from where to get pools
	 * @param ids array where matching ids will be added
	 * @see FindAllIdsWithAnyUnique()
	 */
	template<typename... Component, typename Scope>
	void FindAllIdsWithAnyUnique(const Scope& scope, TArray<Id>& ids)
	    requires(sizeof...(Component) >= 1)
	{
		FindAllIdsWithAnyUnique({scope.template GetPool<const Component>()...}, ids);
	}

	/**
	 * Find all ids containing any of the components.
	 * Includes possible duplicates
	 *
	 * @param scope from where to get pools
	 * @return ids array with matching ids
	 * @see FindAllIdsWith()
	 */
	template<typename... Component, typename Scope>
	TArray<Id> FindAllIdsWithAny(const Scope& scope) requires(sizeof...(Component) >= 1)
	{
		TArray<Id> ids;
		FindAllIdsWithAny<Component...>(scope, ids);
		return Move(ids);
	}

	/**
	 * Find all ids containing any of the components.
	 * Prevents duplicates
	 *
	 * @param scope from where to get pools
	 * @return ids array with matching ids
	 * @see FindAllIdsWithAny()
	 */
	template<typename... Component, typename Scope>
	TArray<Id> FindAllIdsWithAnyUnique(const Scope& scope) requires(sizeof...(Component) >= 1)
	{
		TArray<Id> ids;
		FindAllIdsWithAnyUnique<Component...>(scope, ids);
		return Move(ids);
	}

	template<typename... Component, typename Scope>
	Id GetFirstIdWith(const Scope& scope)
	{
		return GetFirstIdWith({scope.template GetPool<const Component>()...});
	}
#pragma endregion Filtering


////////////////////////////////
// EDITING
//
#pragma region Editing

	// Create
	P_API Id AddId(IdContext& ctx);
	P_API void AddId(IdContext& ctx, TView<Id> Ids);

	// Remove
	P_API bool RmId(IdContext& ctx, TView<const Id> ids, RmIdFlags flags = RmIdFlags::None);
	P_API bool FlushDeferredRemovals(IdContext& ctx);
#pragma endregion Editing


////////////////////////////////
// HIERARCHY
//
#pragma region Hierarchy

	// Link a list of nodes at the end of the parent children list
	P_API void AttachId(
	    TIdScopeRef<Writes<CChild, CParent>> scope, Id parent, TView<const Id> children);
	// Link a list of nodes after prevChild in the list of children nodes
	P_API void AttachIdAfter(
	    TIdScopeRef<Writes<CChild, CParent>> scope, Id parent, TView<Id> childrenIds, Id prevChild);
	P_API void TransferIdChildren(
	    TIdScopeRef<Writes<CChild, CParent>> scope, TView<const Id> childrenIds, Id destination);
	// TODO: void TransferAllChildren(IdContext& context, Id origin, Id destination);
	P_API void DetachIdParent(TIdScopeRef<Writes<CParent, CChild>> scope,
	    TView<const Id> childrenIds, bool keepComponents);
	P_API void DetachIdChildren(TIdScopeRef<Writes<CParent, CChild>> scope, TView<const Id> parents,
	    bool keepComponents = false);

	/** Obtain direct children ids from the provided parent Id. Examples:
	 * - Children of A (where A->B->C) is B.
	 * - Children of A (where A->B, A->C) are B and C.
	 */
	P_API const TArray<Id>* GetIdChildren(TIdScopeRef<CParent> scope, Id node);

	/** Obtain direct children ids from the provided parent Ids. Examples:
	 * - Children of A (where A->B->C) is B.
	 * - Children of A (where A->B, A->C) are B and C.
	 * - Children of A and B (where A->B->C) are B, C.
	 */
	P_API void GetIdChildren(
	    TIdScopeRef<CParent> scope, TView<const Id> nodes, TArray<Id>& outChildrenIds);

	/** Obtain all children ids from the provided parent Ids. Examples:
	 * - All children of A (where A->B->C) are B and C.
	 * - All children of A and D (where A->B->C, D->E->F) are B, C, E and F.
	 * - All children of A and B (where A->B->C->D) are B, C, D, C, D (duplicates are not
	 * handled).
	 * @param depth Number of levels to recurse. Negative (e.g. -1) recurses the whole tree;
	 * 0 returns no children.
	 */
	P_API void GetAllIdChildren(TIdScopeRef<CParent> scope, TView<const Id> parentIds,
	    TArray<Id>& outChildrenIds, i32 depth = -1);

	P_API Id GetIdParent(TIdScopeRef<CChild> scope, Id childId);
	P_API void GetIdParent(
	    TIdScopeRef<CChild> scope, TView<const Id> childrenIds, TArray<Id>& outParents);
	P_API void GetAllIdParents(
	    TIdScopeRef<CChild> scope, TView<const Id> childrenIds, TArray<Id>& outParents);

	/**
	 * Find a parent id matching a delegate
	 */
	P_API Id FindIdParent(TIdScopeRef<CChild> scope, Id child, const TFunction<bool(Id)>& callback);
	P_API void FindIdParents(TIdScopeRef<CChild> scope, TView<const Id> childrenIds,
	    TArray<Id>& outParents, const TFunction<bool(Id)>& callback);

	// void Copy(IdContext& context, t TArray<Id>& nodes, TArray<Id>& outNewNodes);
	// void CopyDeep(IdContext& context, const TArray<Id>& rootNodes, TArray<Id>& outNewRootNodes);
	// void CopyAndTransferAllChildrenDeep(IdContext& context, Id root, Id otherRoot);

	/**
	 * Iterates children nodes making sure child->parent links are correct or fixed
	 * Only first depth links are affected
	 * Complexity: O(N)
	 * @parents: where to look for children to fix up
	 * @return true if an incorrect link was found and fixed
	 */
	P_API bool FixParentIdLinks(TIdScopeRef<Writes<CChild>, CParent> scope, TView<Id> parents);

	/**
	 * Iterates children nodes looking for invalid child->parent links
	 * Only first depth links are affected
	 * Complexity: O(1) <-> O(N) (First invalid link makes an early out)
	 * @parents: where to look for children
	 * @return true if an incorrect link was found
	 */
	P_API bool ValidateParentIdLinks(TIdScopeRef<CChild, CParent> scope, TView<Id> parents);

	/**
	 * Get all root parent ids from the provided children ids
	 * @childrenIds: whose parents will be looked for
	 * @outRoots: array to store the root ids
	 */
	P_API void GetIdParentRoots(TIdScopeRef<CChild> scope, TView<const Id> childrenIds,
	    TArray<Id>& outRoots, bool considerChildren = true);

	/**
	 * Get all ids that have no parent
	 * @outRoots: array to store the root ids
	 */
	P_API void GetIdRoots(TIdScopeRef<CChild, CParent> scope, TArray<Id>& outRoots);
#pragma endregion Hierarchy


////////////////////////////////
// DEFINITIONS
//
#pragma region Definitions

	template<typename T>
	inline void EntityReader::SerializePool()
	{
		auto& pool = GetContext().AssurePool<T>();

		if (serializingMany) [[likely]]
		{
			BeginObject();
			while (EnterNext())
			{
				const TOptional<i32> entityIndex = Strings::ToNumber<i32>(GetCurrentKey());
				if (!entityIndex || !ids.IsValidIndex(entityIndex.Get()))
				{
					Leave();
					continue;
				}

				const Id id = ids[entityIndex.Get()];
				if constexpr (!IsEmpty<T>)
				{
					T& comp = pool.Has(id) ? pool.Get(id) : pool.Add(id);
					Serialize(comp);
				}
				else
				{
					pool.Add(id);
				}
				Leave();
			}
		}
		else
		{
			if constexpr (!IsEmpty<T>)
			{
				const Id id = ids[0];
				T& comp     = pool.Has(id) ? pool.Get(id) : pool.Add(id);
				Serialize(comp);
			}
			else
			{
				pool.Add(ids[0]);
			}
		}
	}

	template<typename T>
	inline void EntityWriter::SerializePool()
	{
		TArray<TPair<i32, Id>> typeIds;    // TODO: Make sure this is needed

		auto* pool = context.GetPool<const T>();
		if (pool)
		{
			typeIds.Reserve(Min(i32(pool->Size()), ids.Size()));
			for (i32 i = 0; i < ids.Size(); ++i)
			{
				const Id id = ids[i];
				if (pool->Has(id))
				{
					typeIds.Add({i, id});
				}
			}
		}

		if (typeIds.IsEmpty())
		{
			return;
		}

		// FIX: yyjson doesn't seem to take into account stringview length when generating text
		// Temporarely fixed by caching component name keys
		PushAddFlags(p::FormatFlags(p::FF_W_CacheStringKeys | p::FF_RW_Structured));
		if (EnterNext(GetTypeName<T>(false)))
		{
			if (serializingMany) [[likely]]
			{
				String key;
				BeginObject();
				for (auto id : typeIds)
				{
					key.clear();
					FormatTo(key, "{}", id.first);

					if constexpr (std::is_empty_v<T>)
					{
						Next(StringView{key}, T{});
					}
					else
					{
						Next(StringView{key}, pool->Get(id.second));
					}
				}
			}
			else
			{
				if constexpr (std::is_empty_v<T>)
				{
					Serialize(T{});
				}
				else
				{
					Serialize(pool->Get(typeIds.First().second));
				}
			}
			Leave();
		}
		PopFlags();
	}


	template<typename T>
	inline TPool<Mut<T>>& IdContext::AssurePool() const
	{
		constexpr TypeId componentId = GetTypeId<Mut<T>>();

		i32 index = pools.LowerBound(componentId, SortLessPools{});
		if (index != NO_INDEX)
		{
			if (componentId != pools[index].GetId())
			{
				pools.Insert(index, CreatePoolInstance<T>());
			}
		}
		else
		{
			index = pools.Add(CreatePoolInstance<T>());
		}

		IPool* pool = pools[index].GetPool();
		return *static_cast<TPool<Mut<T>>*>(pool);
	}

	template<typename T>
	inline PoolInstance IdContext::CreatePoolInstance() const
	{
		const TypeId componentId = RegisterTypeId<Mut<T>>();

		auto& self = const_cast<IdContext&>(*this);
		PushCurrentArena(*componentArena.Get());
		PoolInstance instance{componentId, MakeUnique<TPool<Mut<T>>>(self)};
		PopCurrentArena();
		return Move(instance);
	}

	template<typename Static>
	inline Static& IdContext::SetStatic()
	{
		OwnPtr& ptr = FindOrAddStaticPtr(statics, GetTypeId<Static>());
		PushCurrentArena(*staticArena.Get());
		ptr = MakeOwned<Static>();
		PopCurrentArena();
		return *ptr.GetUnsafe<Static>();
	}

	template<typename Static>
	inline Static& IdContext::SetStatic(Static&& value)
	{
		OwnPtr& ptr = FindOrAddStaticPtr(statics, GetTypeId<Static>());
		PushCurrentArena(*staticArena.Get());
		ptr = MakeOwned<Static>(p::Fwd<Static>(value));
		PopCurrentArena();
		return *ptr.GetUnsafe<Static>();
	}

	template<typename Static>
	inline Static& IdContext::SetStatic(const Static& value)
	{
		OwnPtr& ptr = FindOrAddStaticPtr(statics, GetTypeId<Static>());
		PushCurrentArena(*staticArena.Get());
		ptr = MakeOwned<Static>(value);
		PopCurrentArena();
		return *ptr.GetUnsafe<Static>();
	}

	template<typename Static>
	inline Static& IdContext::GetOrSetStatic()
	{
		bool bAdded = false;
		OwnPtr& ptr = FindOrAddStaticPtr(statics, GetTypeId<Static>(), &bAdded);
		if (bAdded)
		{
			PushCurrentArena(*staticArena.Get());
			ptr = MakeOwned<Static>();
			PopCurrentArena();
		}
		return *ptr.GetUnsafe<Static>();
	}

	template<typename Static>
	inline Static& IdContext::GetOrSetStatic(Static&& value)
	{
		bool bAdded = false;
		OwnPtr& ptr = FindOrAddStaticPtr(statics, GetTypeId<Static>(), &bAdded);
		if (bAdded)
		{
			PushCurrentArena(*staticArena.Get());
			ptr = MakeOwned<Static>(p::Fwd<Static>(value));
			PopCurrentArena();
		}
		return *ptr.GetUnsafe<Static>();
	}

	template<typename Static>
	inline Static& IdContext::GetOrSetStatic(const Static& value)
	{
		bool bAdded = false;
		OwnPtr& ptr = FindOrAddStaticPtr(statics, GetTypeId<Static>(), &bAdded);
		if (bAdded)
		{
			PushCurrentArena(*staticArena.Get());
			ptr = MakeOwned<Static>(value);
			PopCurrentArena();
		}
		return *ptr.GetUnsafe<Static>();
	}
#pragma endregion Definitions
}    // namespace p

P_NATIVE(p::Id)

template<>
struct std::formatter<p::Id> : public std::formatter<p::u64>
{
	template<typename FormatContext>
	auto format(p::Id id, FormatContext& ctx) const
	{
		if (id == p::NoId)
		{
			return std::format_to(ctx.out(), "NoId");
		}
		return std::format_to(ctx.out(), "{}:{}", id.GetIndex(), id.GetVersion());
	}
};
