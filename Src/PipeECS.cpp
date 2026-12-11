// Copyright 2015-2026 Piperift. All Rights Reserved.

#include "PipeECS.h"

#include "Pipe/Core/Checks.h"
#include "Pipe/Core/Limits.h"
#include "Pipe/Core/Set.h"

#include <mutex>


namespace p
{
	Id IdFromString(StringView str, IdContext* context)
	{
		if (str.empty() || str == "NoId")
		{
			return NoId;
		}
		const sizet pos = Strings::Find(str, ":");
		if (pos != StringView::npos)
		{
			auto idx = Strings::ToNumber<Id::Index>({str.data(), str.data() + pos});
			auto v =
			    Strings::ToNumber<Id::Version>({str.data() + pos + 1, str.data() + str.size()});
			if (idx && v)
			{
				return MakeId(*idx, *v);
			}
		}
		else if (context)
		{
			if (auto idx = Strings::ToNumber<Id::Index>(str))
			{
				if (auto v = context->GetIdRegistry().GetValidVersion(*idx))
				{
					return MakeId(*idx, *v);
				}
			}
		}
		return NoId;
	}


	struct IdRegistry::TlsCache
	{
		u64 instanceId = 0;
		Index fresh[256];
		u32 freshCount = 0;
		u32 freshPos   = 0;
		Index freeList[256];
		u32 freeCount = 0;
	};

	u32 IdRegistry::ThreadShard()
	{
		thread_local u32 shard = u32(std::hash<std::thread::id>{}(std::this_thread::get_id())) & 15u;
		return shard;
	}

	u64 IdRegistry::NextInstanceId()
	{
		static std::atomic<u64> counter{0x9e3779b97f4a7c15ull};
		return counter.fetch_add(1, std::memory_order_relaxed);
	}

	IdRegistry::TlsCache& IdRegistry::CacheFor(u64 id) const
	{
		thread_local TlsCache caches[4];
		thread_local u32 cursor = 0;
		for (TlsCache& cache : caches)
		{
			if (cache.instanceId == id)
			{
				return cache;
			}
		}
		TlsCache& cache  = caches[cursor++ & 3u];
		cache            = TlsCache{};
		cache.instanceId = id;
		return cache;
	}

	IdRegistry::Directory* IdRegistry::AllocDirectory(u32 capacity)
	{
		Directory* dir = p::Alloc<Directory>(*arena, 1);
		std::construct_at(dir);
		dir->capacity = capacity;
		dir->entries  = p::Alloc<std::atomic<Block*>>(*arena, capacity);
		for (u32 i = 0; i < capacity; ++i)
		{
			new (&dir->entries[i]) std::atomic<Block*>(nullptr);
		}
		return dir;
	}

	IdRegistry::Block* IdRegistry::AllocBlock()
	{
		Block* block = p::Alloc<Block>(*arena, 1);
		std::construct_at(block);
		for (u32 i = 0; i < BlockSlots; ++i)
		{
			block->slots[i].store(PackFree(Version(0)), std::memory_order_relaxed);
		}
		return block;
	}

	IdRegistry::Block* IdRegistry::EnsureBlock(Index index)
	{
		const u32 b = index / BlockSlots;
		if (b < InlineBlocks)
		{
			Block* block = inlineEntries[b].load(std::memory_order_acquire);
			if (block)
			{
				return block;
			}
			Block* fresh    = AllocBlock();
			Block* expected = nullptr;
			if (inlineEntries[b].compare_exchange_strong(expected, fresh,
			        std::memory_order_acq_rel, std::memory_order_acquire))
			{
				return fresh;
			}
			// Lost the race: the published block wins, release ours.
			std::destroy_at(fresh);
			p::Free<Block>(*arena, fresh, 1);
			return expected;
		}

		const u32 ob = b - InlineBlocks;
		Directory* dir = directory.load(std::memory_order_acquire);
		Block* block   = dir && ob < dir->capacity
			                 ? dir->entries[ob].load(std::memory_order_acquire)
			                 : nullptr;
		if (block)
		{
			return block;
		}

		ScopedLock lock{mutex};
		dir = directory.load(std::memory_order_relaxed);
		if (!dir || ob >= dir->capacity)
		{
			u32 capacity = dir ? dir->capacity * 2u : 64u;
			while (capacity <= ob)
			{
				capacity *= 2u;
			}
			Directory* next = AllocDirectory(capacity);
			if (dir)
			{
				for (u32 i = 0; i < dir->capacity; ++i)
				{
					next->entries[i].store(dir->entries[i].load(std::memory_order_acquire),
					    std::memory_order_relaxed);
				}
			}
			directory.store(next, std::memory_order_release);
			dir = next;
		}
		block = dir->entries[ob].load(std::memory_order_relaxed);
		if (block)
		{
			return block;
		}
		block = AllocBlock();
		dir->entries[ob].store(block, std::memory_order_release);
		return block;
	}

	void IdRegistry::PushFreeLocal(Index index)
	{
		TlsCache& cache = CacheFor(instanceId);
		P_CheckMsg(cache.freeCount < 256, "Thread-local free list overflow");
		cache.freeList[cache.freeCount++] = index;
		if (cache.freeCount == 256)
		{
			ScopedLock lock{mutex};
			available.Append(cache.freeList, i32(cache.freeCount));
			cache.freeCount = 0;
		}
	}

	IdRegistry::Block* IdRegistry::BlockCache::Find(const IdRegistry& registry, Index index)
	{
		const u32 b = index / BlockSlots;
		if (block && blockIndex == b && owner == &registry && instance == registry.instanceId)
		{
			return block;
		}
		owner      = &registry;
		instance   = registry.instanceId;
		block      = registry.LoadBlock(index);
		blockIndex = b;
		return block;
	}

	IdRegistry::Block* IdRegistry::BlockCache::Get(IdRegistry& registry, Index index)
	{
		Block* found = Find(registry, index);
		if (!found)
		{
			found = registry.EnsureBlock(index);
			block = found;
		}
		return found;
	}

	Id IdRegistry::Claim(Index index, BlockCache& cache)
	{
		Block* block           = cache.Get(*this, index);
		std::atomic<u32>& slot = block->slots[index % BlockSlots];
		u32 w                  = slot.load(std::memory_order_acquire);
		while (true)
		{
			if (IsLive(w))
			{
				return NoId;
			}
			const Version version = VersionOf(w);
			if (version >= RetireVersion)
			{
				return NoId;
			}
			if (slot.compare_exchange_weak(w, PackLive(version),
			        std::memory_order_acq_rel, std::memory_order_acquire))
			{
				return MakeId(index, version);
			}
		}
	}

	Id IdRegistry::ClaimFresh(Index index, BlockCache& cache)
	{
		Block* block           = cache.Get(*this, index);
		std::atomic<u32>& slot = block->slots[index % BlockSlots];
		const u32 w            = slot.load(std::memory_order_relaxed);
		if (IsLive(w))
		{
			return NoId;
		}
		const Version version = VersionOf(w);
		if (version >= RetireVersion)
		{
			return NoId;
		}
		// Exclusively owned: the index was never handed out, so no other thread
		// can observe this slot before the store below.
		slot.store(PackLive(version), std::memory_order_relaxed);
		return MakeId(index, version);
	}

	Id IdRegistry::CreateOne()
	{
		thread_local BlockCache blockCache;
		TlsCache& cache    = CacheFor(instanceId);
		const Id created   = CreateOneRaw(cache, blockCache);
		if (created != NoId)
		{
			liveShards[ThreadShard()].value.fetch_add(1, std::memory_order_relaxed);
		}
		return created;
	}

	P_FORCEINLINE Id IdRegistry::CreateOneRaw(TlsCache& cache, BlockCache& blockCache)
	{
		while (true)
		{
			if (cache.freeCount > 0)
			{
				if (Id created = Claim(cache.freeList[--cache.freeCount], blockCache);
				    created != NoId)
				{
					return created;
				}
				continue;
			}
			if (cache.freshPos < cache.freshCount)
			{
				if (Id created = ClaimFresh(cache.fresh[cache.freshPos++], blockCache);
				    created != NoId)
				{
					return created;
				}
				continue;
			}

			// Refill the local free list from the shared pool.
			{
				ScopedLock lock{mutex};
				const u32 count = Min(256u, u32(available.Size()));
				if (count > 0)
				{
					const i32 first = available.Size() - i32(count);
					for (u32 i = 0; i < count; ++i)
					{
						cache.freeList[i] = available[first + i32(i)];
					}
					available.RemoveLast(i32(count), Shrink::No);
					cache.freeCount = count;
					continue;
				}
			}

			const u32 base  = nextIndex.fetch_add(256, std::memory_order_relaxed);
			const u64 limit = u64(Id::indexMask) + 1;
			if (u64(base) >= limit)
			{
				return NoId;
			}
			u32 count = 256;
			if (u64(base) + count > limit)
			{
				count = u32(limit - base);
			}
			for (u32 i = 0; i < count; ++i)
			{
				cache.fresh[i] = Index(base + i);
			}
			cache.freshCount = count;
			cache.freshPos   = 0;
		}
	}

	bool IdRegistry::TransitionRemove(Id id, bool deferred)
	{
		thread_local BlockCache blockCache;
		return TransitionRemove(id, deferred, blockCache);
	}

	bool IdRegistry::TransitionRemove(Id id, bool deferred, BlockCache& blockCache)
	{
		const Index index      = id.GetIndex();
		Block* block           = blockCache.Find(*this, index);
		if (!block)
		{
			return false;
		}
		std::atomic<u32>& slot = block->slots[index % BlockSlots];
		u32 w                  = slot.load(std::memory_order_acquire);
		while (true)
		{
			if (!IsLive(w) || VersionOf(w) != id.GetVersion())
			{
				return false;
			}
			const Version current = VersionOf(w);
			const u32 next        = u32(current) + 1u;
			const bool retire     = next >= u32(RetireVersion);
			const u32 desired     = retire ? PackFree(RetireVersion) : PackFree(Version(next));
			if (slot.compare_exchange_weak(w, desired, std::memory_order_acq_rel,
			        std::memory_order_acquire))
			{
				if (deferred)
				{
					ScopedLock lock{mutex};
					deferredRemovals.AddSorted(id);
				}
				else if (!retire)
				{
					PushFreeLocal(index);
				}
				return true;
			}
		}
	}

	void IdRegistry::CopyFromSnapshot(const IdRegistry& other)
	{
		// Abandon this thread's cached indices for the previous contents.
		{
			TlsCache& cache = CacheFor(instanceId);
			cache.freeCount = 0;
			cache.freshPos  = cache.freshCount;
		}

		TArray<Id> deferredCopy{*arena};
		{
			ScopedLock lock{const_cast<SpinLock&>(other.mutex)};
			deferredCopy = other.deferredRemovals;
		}

		TArray<Index> freeIndices{*arena};
		const u32 otherNext = other.nextIndex.load(std::memory_order_acquire);
		const u32 blockCount = (otherNext + BlockSlots - 1) / BlockSlots;
		i32 deferredPos      = 0;
		for (u32 b = 0; b < blockCount; ++b)
		{
			const Block* otherBlock = other.LoadBlock(Index(b * BlockSlots));
			if (!otherBlock)
			{
				continue;
			}
			Block* block = EnsureBlock(Index(b * BlockSlots));
			const u32 base = b * BlockSlots;
			const u32 last = Min(BlockSlots, otherNext - base);
			for (u32 i = 0; i < last; ++i)
			{
				const u32 w = otherBlock->slots[i].load(std::memory_order_relaxed);
				block->slots[i].store(w, std::memory_order_relaxed);
				if (!IsLive(w) && VersionOf(w) < RetireVersion)
				{
					// Deferred indices stay out of the free list until flush.
					const Index index = Index(base + i);
					while (deferredPos < deferredCopy.Size()
					       && deferredCopy[deferredPos].GetIndex() < index)
					{
						++deferredPos;
					}
					if (deferredPos < deferredCopy.Size()
					    && deferredCopy[deferredPos].GetIndex() == index)
					{
						continue;
					}
					freeIndices.Add(index);
				}
			}
		}

		{
			ScopedLock lock{mutex};
			deferredRemovals = deferredCopy;
			available.Append(freeIndices);
		}

		for (u32 i = 0; i < 16; ++i)
		{
			liveShards[i].value.store(other.liveShards[i].value.load(std::memory_order_relaxed),
			    std::memory_order_relaxed);
		}
		nextIndex.store(otherNext, std::memory_order_relaxed);
	}

	void IdRegistry::ResetAfterMove()
	{
		for (u32 i = 0; i < InlineBlocks; ++i)
		{
			inlineEntries[i].store(nullptr, std::memory_order_relaxed);
		}
		directory.store(nullptr, std::memory_order_relaxed);
		nextIndex.store(0, std::memory_order_relaxed);
		for (LiveShard& shard : liveShards)
		{
			shard.value.store(0, std::memory_order_relaxed);
		}
		instanceId = NextInstanceId();
		ScopedLock lock{mutex};
		available.Clear(Shrink::No);
		deferredRemovals.Clear(Shrink::No);
	}

	IdRegistry::IdRegistry(IdRegistry&& other)
	    : arena{other.arena}, instanceId{NextInstanceId()}, available{*arena}, deferredRemovals{*arena}
	{
		CopyFromSnapshot(other);
		other.ResetAfterMove();
	}

	IdRegistry::IdRegistry(const IdRegistry& other)
	    : arena{other.arena}, instanceId{NextInstanceId()}, available{*arena}, deferredRemovals{*arena}
	{
		CopyFromSnapshot(other);
	}

	IdRegistry& IdRegistry::operator=(IdRegistry&& other)
	{
		if (this != &other)
		{
			ResetAfterMove();
			CopyFromSnapshot(other);
			other.ResetAfterMove();
		}
		return *this;
	}

	IdRegistry& IdRegistry::operator=(const IdRegistry& other)
	{
		if (this != &other)
		{
			ResetAfterMove();
			CopyFromSnapshot(other);
		}
		return *this;
	}

	Id IdRegistry::Create()
	{
		return CreateOne();
	}

	void IdRegistry::Create(TView<Id> newIds)
	{
		TlsCache& cache = CacheFor(instanceId);
		BlockCache blockCache;
		u32 created = 0;
		for (Id& newId : newIds)
		{
			newId = CreateOneRaw(cache, blockCache);
			created += newId != NoId ? 1u : 0u;
		}
		if (created > 0)
		{
			liveShards[ThreadShard()].value.fetch_add(created, std::memory_order_relaxed);
		}
	}

	bool IdRegistry::RemoveInstant(TView<const Id> ids)
	{
		BlockCache blockCache;
		u32 removed = 0;
		for (const Id id : ids)
		{
			removed += TransitionRemove(id, false, blockCache) ? 1u : 0u;
		}
		if (removed > 0)
		{
			liveShards[ThreadShard()].value.fetch_sub(removed, std::memory_order_relaxed);
		}
		return removed > 0;
	}

	bool IdRegistry::Remove(TView<const Id> ids)
	{
		BlockCache blockCache;
		u32 removed = 0;
		for (const Id id : ids)
		{
			removed += TransitionRemove(id, true, blockCache) ? 1u : 0u;
		}
		if (removed > 0)
		{
			liveShards[ThreadShard()].value.fetch_sub(removed, std::memory_order_relaxed);
		}
		return removed > 0;
	}

	bool IdRegistry::FlushDeferredRemovals()
	{
		TArray<Id> pending{*arena};
		{
			ScopedLock lock{mutex};
			if (deferredRemovals.IsEmpty())
			{
				return false;
			}
			pending = deferredRemovals;
			deferredRemovals.Clear(Shrink::No);
		}
		for (const Id id : pending)
		{
			if (VersionOf(LoadWord(id.GetIndex())) < RetireVersion)
			{
				PushFreeLocal(id.GetIndex());
			}
		}
		return true;
	}

	
	
	
	

	void EntityReader::SerializeEntities(
	    TArray<Id>& entities, TFunction<void(EntityReader&)> onReadPools)
	{
		TArray<Id> parents;
		GetIdParent(context, entities, parents);

		i32 idCount = 0;
		Next("count", idCount);
		ids.Resize(i32(idCount));
		// Create or assign root ids
		const i32 maxSize = Min(entities.Size(), ids.Size());
		for (i32 i = 0; i < maxSize; ++i)
		{
			Id& entity = entities[i];
			if (entity == NoId)
			{
				entity = AddId(context);
			}
			ids[i] = entity;
		}
		// Create all non-root entities
		AddId(context, {ids.Data() + maxSize, ids.Data() + ids.Size()});

		if (EnterNext("components"))
		{
			PushAddFlags(p::FF_RW_Structured);
			BeginObject();
			serializingMany = true;
			onReadPools(*this);
			serializingMany = false;
			Leave();
			PopFlags();
		}

		FixParentIdLinks(context, parents);
	}

	void EntityReader::SerializeEntity(Id& entity, TFunction<void(EntityReader&)> onReadPools)
	{
		TArray<Id> entities{entity};
		SerializeEntities(entities, onReadPools);
		entity = entities.IsEmpty() ? NoId : entities[0];
	}

	void EntityReader::SerializeSingleEntity(Id& entity, TFunction<void(EntityReader&)> onReadPools)
	{
		Id parent = GetIdParent(context, entity);
		if (entity == NoId)
		{
			entity = AddId(context);
		}
		ids.Assign(&entity, 1);

		PushAddFlags(p::FF_RW_Structured);
		onReadPools(*this);
		PopFlags();

		FixParentIdLinks(context, parent);
	}

	const TArray<Id>& EntityReader::GetIds() const
	{
		return ids;
	}

	IdContext& EntityReader::GetContext()
	{
		return context;
	}


	void EntityWriter::SerializeEntities(const TArray<Id>& entities,
	    TFunction<void(EntityWriter&)> onWritePools, bool includeChildren)
	{
		if (includeChildren)
		{
			RetrieveHierarchy(entities, ids);
		}
		else
		{
			ids = entities;
		}
		MapIdsToIndices();

		Next("count", ids.Size());
		if (EnterNext("components"))
		{
			PushAddFlags(p::FF_RW_Structured);
			BeginObject();
			serializingMany = true;
			onWritePools(*this);
			serializingMany = false;
			Leave();
			PopFlags();
		}
	}

	void EntityWriter::SerializeEntity(
	    Id entity, TFunction<void(EntityWriter&)> onWritePools, bool includeChildren)
	{
		SerializeEntities({entity}, onWritePools, includeChildren);
	}
	void EntityWriter::SerializeSingleEntity(Id entity, TFunction<void(EntityWriter&)> onWritePools)
	{
		ids.Assign(&entity, 1);
		MapIdsToIndices();

		PushAddFlags(p::FF_RW_Structured);
		onWritePools(*this);
		PopFlags();
	}

	const TArray<Id>& EntityWriter::GetIds() const
	{
		return ids;
	}

	const TMap<Id, i32>& EntityWriter::GetIdToIndexes() const
	{
		return idToIndexes;
	}

	void EntityWriter::RetrieveHierarchy(const TArray<Id>& roots, TArray<Id>& children)
	{
		children.Append(roots);

		TArray<Id> currentLinked{};
		TArray<Id> pendingInspection;
		pendingInspection.Append(roots);
		while (pendingInspection.Size() > 0)
		{
			RemoveIgnoredEntities(pendingInspection);
			GetIdChildren(context, pendingInspection, currentLinked);
			children.Append(currentLinked);
			Swap(pendingInspection, currentLinked);
			currentLinked.Clear(Shrink::No);
		}
	}

	void EntityWriter::RemoveIgnoredEntities(TArray<Id>& entities)
	{
		TIdScope<CNotSerialized> access{context};
		for (i32 i = 0; i < entities.Size(); ++i)
		{
			if (access.Has<CNotSerialized>(entities[i]))
			{
				entities.RemoveAtSwapUnsafe(i, Shrink::No);
				--i;
			}
		}
		entities.Shrink();
	}

	void EntityWriter::MapIdsToIndices()
	{
		idToIndexes.Reserve(ids.Size());
		for (i32 i = 0; i < ids.Size(); ++i)
		{
			idToIndexes.Insert(ids[i], i);
		}
	}

	void Read(Reader& r, Id& val)
	{
		auto* entityReader = p::Cast<EntityReader>(&r);
		if (P_EnsureMsg(entityReader, "Serializing an ecs Id without an EntityReader")) [[likely]]
		{
			i32 dataId = NO_INDEX;
			entityReader->Serialize(dataId);
			val =
			    entityReader->GetIds().IsValidIndex(dataId) ? entityReader->GetIds()[dataId] : NoId;
		}
	}

	void Write(Writer& w, Id val)
	{
		auto* entityWriter = p::Cast<EntityWriter>(&w);
		if (P_EnsureMsg(entityWriter, "Serializing an ecs Id without an EntityWriter")) [[likely]]
		{
			const i32* dataId = entityWriter->GetIdToIndexes().Find(val);
			entityWriter->Serialize(dataId ? *dataId : -1);
		}
	}


	IPool::Iterator IPool::begin() const
	{
		return Iterator{GetIdList(), 0};
	}
	IPool::Iterator IPool::end() const
	{
		return Iterator{GetIdList(), GetIdList().Size()};
	}
	IPool::Iterator IPool::cbegin() const
	{
		return begin();
	}
	IPool::Iterator IPool::cend() const
	{
		return end();
	}
	IPool::ReverseIterator IPool::rbegin() const
	{
		return std::make_reverse_iterator(end());
	}
	IPool::ReverseIterator IPool::rend() const
	{
		return std::make_reverse_iterator(begin());
	}
	IPool::ReverseIterator IPool::crbegin() const
	{
		return rbegin();
	}
	IPool::ReverseIterator IPool::crend() const
	{
		return rend();
	}


	ComponentPool::ComponentPool(TypeId typeId)
	    : IPool(typeId)
	    , idIndices{GetCurrentArena()}
	    , idList{GetCurrentArena()}
	    , arena{&GetCurrentArena()}
	{
		BindOnPageAllocated();
	}

	ComponentPool::ComponentPool(const ComponentPool& other)
	    : IPool(other.typeId)
	    , idIndices{GetCurrentArena()}
	    , idList{GetCurrentArena()}
	    , arena{&GetCurrentArena()}
	{
		typeId = other.typeId;
		BindOnPageAllocated();
		idList.Reserve(other.idList.Size());
		idIndices.Reserve(other.idIndices.Capacity());
		for (i32 i = 0; i < other.Size(); ++i)
		{
			const Id id = other.idList[i];
			if (id.GetVersion() != NoIdVersion)
			{
				EmplaceId(id, true);
			}
		}
	}

	ComponentPool::ComponentPool(ComponentPool&& other) noexcept
	    : IPool(other.typeId), idIndices{Move(other.idIndices)}, idList{Move(other.idList)}
	{
		BindOnPageAllocated();
		arena            = other.arena;
		lastRemovedIndex = Exchange(other.lastRemovedIndex, NO_INDEX);
		typeId           = other.typeId;
	}

	ComponentPool& ComponentPool::operator=(const ComponentPool& other) noexcept
	{
		if (this != &other)
		{
			typeId           = other.typeId;
			idIndices        = TPageBuffer<i32, 4096>{GetCurrentArena()};
			idList           = TArray<Id>{GetCurrentArena()};
			arena            = &GetCurrentArena();
			lastRemovedIndex = NO_INDEX;
			BindOnPageAllocated();
			idList.Reserve(other.idList.Size());
			idIndices.Reserve(other.idIndices.Capacity());
			for (i32 i = 0; i < other.Size(); ++i)
			{
				const Id id = other.idList[i];
				if (id.GetVersion() != NoIdVersion)
				{
					EmplaceId(id, true);
				}
			}
		}
		return *this;
	}

	ComponentPool& ComponentPool::operator=(ComponentPool&& other) noexcept
	{
		if (this != &other)
		{
			typeId           = other.typeId;
			idIndices        = Move(other.idIndices);
			idList           = Move(other.idList);
			arena            = other.arena;
			lastRemovedIndex = Exchange(other.lastRemovedIndex, NO_INDEX);
			BindOnPageAllocated();
		}
		return *this;
	}

	ComponentPool::Index ComponentPool::EmplaceId(const Id id, bool forceBack)
	{
		P_CheckMsg(!Has(id), "Set already contains entity");
		const auto idIndex = id.GetIndex();
		idIndices.Reserve(idIndex + 1);

		if (lastRemovedIndex != NO_INDEX && !forceBack)
		{
			const i32 index      = lastRemovedIndex;
			const Index nextFree = idList[index].GetIndex();
			lastRemovedIndex     = (nextFree == Id::indexMask) ? NO_INDEX : i32(nextFree);
			idIndices.Insert(idIndex, index);
			idList[index] = id;
			return index;
		}
		else
		{
			const i32 index = idList.Size();
			idIndices.Insert(idIndex, index);
			idList.Add(id);
			return index;
		}
	}

	void ComponentPool::PopId(Id id)
	{
		const Index index = id.GetIndex();
		i32& idIndex      = idIndices[index];

		idList[idIndex]  = MakeId(Index(lastRemovedIndex), NoIdVersion);
		lastRemovedIndex = idIndex;
		idIndex          = NO_INDEX;
	}

	void ComponentPool::PopSwapId(Id id)
	{
		i32& removedSlot = idIndices[id.GetIndex()];
		const i32 slot   = removedSlot;
		const Id lastId  = idList.Last();
		idList.RemoveAtSwapUnsafe(slot, Shrink::No);
		idIndices[lastId.GetIndex()] = slot;
		removedSlot                  = NO_INDEX;
	}

	void ComponentPool::ClearIds()
	{
		if (lastRemovedIndex == NO_INDEX)
		{
			for (Id id : idList)
			{
				idIndices[id.GetIndex()] = NO_INDEX;
			}
		}
		else
		{
			for (Id id : idList)
			{
				if (id.GetVersion() != NoIdVersion)
				{
					idIndices[id.GetIndex()] = NO_INDEX;
				}
			}
		}

		lastRemovedIndex = NO_INDEX;
		idList.Clear();
	}

	void ComponentPool::BindOnPageAllocated()
	{
		idIndices.onPageAllocated = [](i32 index, i32* page, i32 size)
		{
			std::uninitialized_fill_n(page, size, NO_INDEX);
		};
	}

	TPool<CRemoved>::TPool(p::IdContext& ctx)
	    : IPool(p::GetTypeId<CRemoved>()), idRegistry{&ctx.GetIdRegistry()}
	{}

	i32 TPool<CRemoved>::Size() const
	{
		return idRegistry->GetDeferredRemovals().Size();
	}

	void TPool<CRemoved>::Add(Id id, CRemoved)
	{
		idRegistry->Remove(id);
	}

	const TArray<Id>& TPool<CRemoved>::GetIdList() const
	{
		return idRegistry->GetDeferredRemovals();
	}

	i32 GetSmallestPool(TView<const IPool* const> pools)
	{
		sizet minSize = Limits<sizet>::Max();
		i32 minIndex  = NO_INDEX;
		for (i32 i = 0; i < pools.Size(); ++i)
		{
			auto* pool = pools[i];
			if (!pool || pool->Size() <= 0)    // Empty/inexistent pools are the smallest possible
			{
				return i;
			}
			else if (pool->Size() < minSize)
			{
				minSize  = pool->Size();
				minIndex = i;
			}
		}
		return minIndex;
	}


	PoolInstance::PoolInstance(TypeId componentId, TUniquePtr<IPool>&& pool)
	    : componentId{componentId}, pool{Move(pool)}
	{}
	PoolInstance::PoolInstance(PoolInstance&& other) noexcept
	{
		componentId       = other.componentId;
		other.componentId = TypeId::None();
		pool              = Move(other.pool);
	}
	PoolInstance::PoolInstance(const PoolInstance& other)
	{
		componentId = other.componentId;
		if (other.pool)
		{
			P_CheckMsg(other.pool->IsCopyable(), "Pool can't be copied to another context");
			pool = other.pool->Clone();
		}
	}
	PoolInstance& PoolInstance::operator=(PoolInstance&& other) noexcept
	{
		componentId       = other.componentId;
		other.componentId = TypeId::None();
		pool              = Move(other.pool);
		return *this;
	}
	PoolInstance& PoolInstance::operator=(const PoolInstance& other)
	{
		if (this != &other)
		{
			componentId = other.componentId;
			pool.Reset();
			if (other.pool)
			{
				pool = other.pool->Clone();
			}
		}
		return *this;
	}


	IdContext::IdContext(Arena& arena)
	    : componentArena{MakeUnique<PTArena>(arena, "ECS Components")}
	    , staticArena{MakeUnique<PTArena>(arena, "ECS Statics")}
	    , arena{&arena}
	    , idRegistry{arena}
	    , pools{arena}
	    , statics{arena}
	{
		AssurePool<CRemoved>();
	}

	IdContext::IdContext(const IdContext& other) noexcept
	    : componentArena{MakeUnique<PTArena>(*other.arena, "ECS Components")}
	    , staticArena{MakeUnique<PTArena>(*other.arena, "ECS Statics")}
	    , arena{other.arena}
	    , idRegistry{*other.arena}
	    , pools{*other.arena}
	    , statics{*other.arena}
	{
		CopyFrom(other);
	}
	IdContext::IdContext(IdContext&& other) noexcept
	    : componentArena{Move(other.componentArena)}
	    , staticArena{Move(other.staticArena)}
	    , arena{other.arena}
	    , idRegistry{*other.arena}
	    , pools{*other.arena}
	    , statics{*other.arena}
	{
		MoveFrom(Move(other));
		other.componentArena = MakeUnique<PTArena>(*other.arena, "ECS Components");
		other.staticArena    = MakeUnique<PTArena>(*other.arena, "ECS Statics");
	}
	IdContext& IdContext::operator=(const IdContext& other) noexcept
	{
		if (this != &other)
		{
			Reset();
			CopyFrom(other);
		}
		return *this;
	}
	IdContext& IdContext::operator=(IdContext&& other) noexcept
	{
		if (this != &other)
		{
			Reset();
			componentArena.Swap(other.componentArena);
			staticArena.Swap(other.staticArena);
			MoveFrom(Move(other));
		}
		return *this;
	}

	void* IdContext::AddByTypeId(TypeId typeId, Id id)
	{
		if (IPool* pool = GetPool(typeId))
		{
			return pool->AddDefault(id);
		}
		return nullptr;
	}

	void IdContext::RemoveByTypeId(TypeId typeId, Id id)
	{
		if (IPool* pool = GetPool(typeId))
		{
			pool->Remove(id);
		}
	}

	IPool* IdContext::GetPool(TypeId componentId) const
	{
		const i32 index = pools.FindSorted(componentId, SortLessPools{});
		return index != NO_INDEX ? pools[index].GetPool() : nullptr;
	}

	void IdContext::GetPools(TView<const TypeId> typeIds, TArray<IPool*>& outPools) const
	{
		outPools.ReserveMore(typeIds.Size());
		for (const TypeId componentId : typeIds)
		{
			const i32 index = pools.FindSorted(componentId, SortLessPools{});
			if (index != NO_INDEX)
			{
				outPools.Add(pools[index].GetPool());
			}
		}
	}

	void IdContext::CopyFrom(const IdContext& other)
	{
		// Copy entities
		idRegistry = other.idRegistry;

		// Copy component pools. Assume already sorted
		pools.Reserve(other.pools.Size());
		PushCurrentArena(*componentArena.Get());
		for (const PoolInstance& otherInstance : other.pools)
		{
			const IPool* pool = otherInstance.pool.Get();
			if (pool->IsCopyable() && pool->Size() > 0)
			{
				pools.Add(PoolInstance{otherInstance});
			}
		}
		PopCurrentArena();

		AssurePool<CRemoved>().idRegistry = &idRegistry;

		// TODO: Copy statics
		// TODO: Cache pools
	}

	void IdContext::MoveFrom(IdContext&& other)
	{
		idRegistry = Move(other.idRegistry);
		pools      = Move(other.pools);
		statics    = Move(other.statics);
		arena      = other.arena;

		// CRemoved is a facade over the registry: moved with the pools, rebound here.
		AssurePool<CRemoved>().idRegistry = &idRegistry;
	}

	bool IdContext::IsValid(Id id) const
	{
		return idRegistry.IsValid(id);
	}

	bool IdContext::WasRemoved(Id id) const
	{
		return idRegistry.WasRemoved(id);
	}

	bool IdContext::IsOrphan(const Id id) const
	{
		for (const auto& instance : pools)
		{
			if (instance.GetPool()->Has(id))
			{
				return false;
			}
		}
		return true;
	}

	void* IdContext::TryGetStatic(TypeId typeId)
	{
		const i32 index = statics.FindSorted<TypeId, SortLessStatics>(typeId);
		return index != NO_INDEX ? statics[index].Get() : nullptr;
	}
	const void* IdContext::TryGetStatic(TypeId typeId) const
	{
		const i32 index = statics.FindSorted<TypeId, SortLessStatics>(typeId);
		return index != NO_INDEX ? statics[index].Get() : nullptr;
	}
	bool IdContext::HasStatic(TypeId typeId) const
	{
		return statics.FindSorted<TypeId, SortLessStatics>(typeId) != NO_INDEX;
	}
	bool IdContext::RemoveStatic(TypeId typeId)
	{
		const i32 index = statics.FindSorted<TypeId, SortLessStatics>(typeId);
		if (index != NO_INDEX)
		{
			statics.RemoveAt(index);
			return true;
		}
		return false;
	}

	void IdContext::Reset(bool keepStatics)
	{
		idRegistry = IdRegistry{*arena};
		pools.Clear();
		if (!keepStatics)
		{
			statics.Clear();
		}
	}

	OwnPtr& IdContext::FindOrAddStaticPtr(
	    TArray<OwnPtr>& statics, const TypeId typeId, bool* bAdded)
	{
		i32 index = statics.LowerBound<TypeId, SortLessStatics>(typeId);
		if (index == NO_INDEX)
		{
			// Insert at the end
			index = statics.Size();
		}
		else if (typeId == statics[index].GetId())
		{
			return statics[index];
		}
		statics.Insert(index);
		if (bAdded)
		{
			*bAdded = true;
		}
		return statics[index];
	}


	void ExcludeIdsWith(const IPool* pool, TArray<Id>& ids, Shrink shouldShrink)
	{
		if (pool && pool->Size() > 0) [[likely]]
		{
			for (i32 i = ids.Size() - 1; i >= 0; --i)
			{
				if (pool->Has(ids[i]))
				{
					ids.RemoveAtSwapUnsafe(i, Shrink::No);
				}
			}
		}
		if (shouldShrink == Shrink::Yes)
		{
			ids.Shrink();
		}
	}

	void ExcludeIdsWithStable(const IPool* pool, TArray<Id>& ids, Shrink shouldShrink)
	{
		if (pool && pool->Size() > 0) [[likely]]
		{
			ids.RemoveIf([pool](Id id)
			{
				return pool->Has(id);
			}, shouldShrink);
		}
		else if (shouldShrink == Shrink::Yes)
		{
			ids.Shrink();
		}
	}

	void ExcludeIdsWithout(const IPool* pool, TArray<Id>& ids, Shrink shouldShrink)
	{
		if (!pool || pool->Size() == 0)
		{
			ids.Clear(shouldShrink);
			return;
		}
		for (i32 i = ids.Size() - 1; i >= 0; --i)
		{
			if (!pool->Has(ids[i]))
			{
				ids.RemoveAtSwapUnsafe(i, Shrink::No);
			}
		}
		if (shouldShrink == Shrink::Yes)
		{
			ids.Shrink();
		}
	}

	void ExcludeIdsWithoutStable(const IPool* pool, TArray<Id>& ids, Shrink shouldShrink)
	{
		if (!pool || pool->Size() == 0)
		{
			ids.Clear(shouldShrink);
			return;
		}
		ids.RemoveIf([pool](Id id)
		{
			return !pool->Has(id);
		}, shouldShrink);
	}

	void ExcludeIdsWithoutAny(TView<const IPool* const> pools, TArray<Id>& ids, Shrink shouldShrink)
	{
		BitArray hasAny(ids.Size());
		for (const IPool* pool : pools)
		{
			if (!pool)
			{
				continue;
			}
			hasAny.ForEachFalse([&ids, &hasAny, pool](i32 index)
			{
				if (pool->Has(ids[index]))
				{
					hasAny.SetTrue(index);
				}
			});
		}

		// Same as RemoveAtSwap, but optimized for this case
		i32 live = ids.Size();
		hasAny.ForEachFalseReverse([&ids, &live](i32 index)
		{
			--live;
			if (index < live)
			{
				p::Swap(ids[index], ids[live]);
			}
		});
		ids.Resize(live, shouldShrink);
	}

	void ExcludeIdsWithoutAnyStable(
	    TView<const IPool* const> pools, TArray<Id>& ids, Shrink shouldShrink)
	{
		// Bit set = id has at least one of the components.
		BitArray hasAny(ids.Size());
		for (const IPool* pool : pools)
		{
			if (!pool)
			{
				continue;
			}
			hasAny.ForEachFalse([&ids, &hasAny, pool](i32 index)
			{
				if (pool->Has(ids[index]))
				{
					hasAny.SetTrue(index);
				}
			});
		}

		// Keep the matched ids in their relative order.
		i32 write = 0;
		hasAny.ForEachTrue([&ids, &write](i32 index)
		{
			ids[write] = ids[index];
			++write;
		});
		ids.Resize(write, shouldShrink);
	}

	void FindIdsWith(const IPool* pool, TView<const Id> source, TArray<Id>& results)
	{
		if (pool) [[likely]]
		{
			results.ReserveMore(Min(i32(pool->Size()), source.Size()));
			for (Id id : source)
			{
				if (pool->Has(id))
				{
					results.Add(id);
				}
			}
		}
	}

	void FindIdsWith(TView<const IPool* const> pools, TView<const Id> source, TArray<Id>& results)
	{
		const i32 smallestIdx     = GetSmallestPool(pools);
		const IPool* smallestPool = pools[smallestIdx];
		FindIdsWith(smallestPool, source, results);
		for (i32 i = 0; i < pools.Size(); ++i)
		{
			if (i != smallestIdx)
			{
				ExcludeIdsWithout(pools[i], results, Shrink::No);
			}
		}
	}

	void FindIdsWithout(const IPool* pool, TView<const Id> source, TArray<Id>& results)
	{
		if (pool) [[likely]]
		{
			results.ReserveMore(source.Size());
			for (Id id : source)
			{
				if (!pool->Has(id))
				{
					results.Add(id);
				}
			}
		}
		else
		{
			// No pool means no id has the component
			results.Append(source);
		}
	}

	void ExtractIdsWith(
	    const IPool* pool, TArray<Id>& source, TArray<Id>& results, Shrink shouldShrink)
	{
		if (pool && pool->Size() > 0) [[likely]]
		{
			results.ReserveMore(Min(i32(pool->Size()), source.Size()));
			for (i32 i = source.Size() - 1; i >= 0; --i)
			{
				const Id id = source[i];
				if (pool->Has(id))
				{
					source.RemoveAtSwapUnsafe(i, Shrink::No);
					results.Add(id);
				}
			}
		}
		if (shouldShrink == Shrink::Yes)
		{
			source.Shrink();
		}
	}

	void ExtractIdsWithStable(
	    const IPool* pool, TArray<Id>& source, TArray<Id>& results, Shrink shouldShrink)
	{
		if (!pool || pool->Size() == 0)
		{
			if (shouldShrink == Shrink::Yes)
			{
				source.Shrink();
			}
			return;
		}
		results.ReserveMore(Min(i32(pool->Size()), source.Size()));
		source.RemoveIf([pool, &results](Id id)
		{
			if (pool->Has(id))
			{
				results.Add(id);
				return true;
			}
			return false;
		}, shouldShrink);
	}

	void ExtractIdsWithout(
	    const IPool* pool, TArray<Id>& source, TArray<Id>& results, Shrink shouldShrink)
	{
		if (!pool || pool->Size() == 0)
		{
			results.Append(source);
			source.Clear(shouldShrink);
			return;
		}
		results.ReserveMore(source.Size());
		for (i32 i = source.Size() - 1; i >= 0; --i)
		{
			const Id id = source[i];
			if (!pool->Has(id))
			{
				source.RemoveAtSwapUnsafe(i, Shrink::No);
				results.Add(id);
			}
		}
		if (shouldShrink == Shrink::Yes)
		{
			source.Shrink();
		}
	}

	void ExtractIdsWithoutStable(
	    const IPool* pool, TArray<Id>& source, TArray<Id>& results, Shrink shouldShrink)
	{
		if (!pool || pool->Size() == 0)
		{
			results.Append(source);
			source.Clear(shouldShrink);
			return;
		}
		results.ReserveMore(source.Size());
		source.RemoveIf([pool, &results](Id id)
		{
			if (!pool->Has(id))
			{
				results.Add(id);
				return true;
			}
			return false;
		}, shouldShrink);
	}

	void FindAllIdsWith(TView<const IPool* const> pools, TArray<Id>& ids)
	{
		ids.Clear(Shrink::No);
		if (pools.IsEmpty())
		{
			return;
		}
		const i32 smallestIdx     = GetSmallestPool(pools);
		const IPool* iterablePool = pools[smallestIdx];

		// An empty iterable pool means at least one of the required components will never be
		// there, so we return nothing
		if (!iterablePool || iterablePool->Size() == 0)
		{
			return;
		}

		ids.Reserve(iterablePool->Size());
		for (Id id : *iterablePool)
		{
			if (!IsNone(id)) [[likely]]
			{
				ids.Add(id);
			}
		}
		// Faster but doesn't exclude invalid ids.
		// ids.Append(iterablePool->begin(), iterablePool->end());

		for (i32 i = 0; i < pools.Size(); ++i)
		{
			if (i != smallestIdx)
			{
				const IPool* pool = pools[i];
				ExcludeIdsWithout(pool, ids, Shrink::No);
			}
		}
	}

	void FindAllIdsWithAny(TView<const IPool* const> pools, TArray<Id>& ids)
	{
		ids.Clear(Shrink::No);
		if (pools.IsEmpty())
		{
			return;
		}

		for (const IPool* pool : pools)
		{
			if (pool) [[likely]]
			{
				for (Id id : *pool)
				{
					if (!IsNone(id)) [[likely]]
					{
						ids.Add(id);
					}
				}
			}
		}
	}

	void FindAllIdsWithAnyUnique(TView<const IPool* const> pools, TArray<Id>& ids)
	{
		ids.Clear(Shrink::No);
		if (pools.IsEmpty())
		{
			return;
		}

		TSet<Id> idsSet;
		for (const IPool* pool : pools)
		{
			if (pool) [[likely]]
			{
				for (Id id : *pool)
				{
					if (!IsNone(id)) [[likely]]
					{
						idsSet.Insert(id);
					}
				}
			}
		}

		ids.Append(idsSet.begin(), idsSet.end());
	}

	Id GetFirstIdWith(TView<const IPool* const> pools)
	{
		if (pools.IsEmpty())
		{
			return NoId;
		}
		else if (pools.Size() == 1)
		{
			const auto* pool = pools[0];
			if (pool && pool->Size() > 0)
			{
				for (Id id : *pool)
				{
					if (!IsNone(id)) [[likely]]
					{
						return id;
					}
				}
			}
			return NoId;
		}
		else
		{
			TArray<Id> ids;
			FindAllIdsWith(pools, ids);
			if (!ids.IsEmpty())
			{
				return ids[0];
			}
		}
		return NoId;
	}

	void Read(Reader& ct, CParent& val)
	{
		ct.Serialize(val.children);
	}
	void Write(Writer& ct, const CParent& val)
	{
		ct.Serialize(val.children);
	}

	void Read(Reader& ct, CChild& val)
	{
		ct.Serialize(val.parent);
	}
	void Write(Writer& ct, const CChild& val)
	{
		ct.Serialize(val.parent);
	}


	void RemoveChildFromCParent(TIdScopeRef<Writes<CParent>> access, Id parent, Id child)
	{
		if (auto* cParent = access.TryGet<CParent>(parent))
		{
			cParent->children.Remove(child);
			if (cParent->children.IsEmpty())
			{
				access.Remove<CParent>(parent);
			}
		}
	}


	Id AddId(IdContext& ctx)
	{
		return ctx.GetIdRegistry().Create();
	}
	void AddId(IdContext& ctx, TView<Id> ids)
	{
		ctx.GetIdRegistry().Create(ids);
	}

	bool RmId(IdContext& ctx, TView<const Id> ids, RmIdFlags flags)
	{
		TArray<Id> allIds;    // Only used when removing children. Here for scope purposes.
		if (!HasFlag(flags, p::RmIdFlags::KeepChildren))
		{
			allIds.Append(ids);
			GetAllIdChildren(ctx, ids, allIds);
			// No children to detach since we will remove all of them
			ids = allIds;
		}

		if (HasFlag(flags, p::RmIdFlags::Instant))
		{
			for (auto& pool : ctx.GetPools())
			{
				pool.GetPool()->Remove(ids);
			}
			return ctx.GetIdRegistry().RemoveInstant(ids);
		}
		else
		{
			return ctx.GetIdRegistry().Remove(ids);
		}
	}

	bool FlushDeferredRemovals(IdContext& ctx)
	{
		TView<const Id> ids = ctx.GetIdRegistry().GetDeferredRemovals();
		if (ids.IsEmpty())
		{
			return false;
		}
		for (auto& pool : ctx.GetPools())
		{
			pool.GetPool()->Remove(ids);
		}
		return ctx.GetIdRegistry().FlushDeferredRemovals();
	}


	void AttachId(TIdScopeRef<Writes<CChild, CParent>> access, Id parent, TView<const Id> children)
	{
		auto& childrenList = access.GetOrAdd<CParent>(parent).children;
		// Worst case every child is accepted; this keeps appends from reallocating while
		// `children` is being iterated.
		childrenList.ReserveMore(children.Size());
		children.Each([&access, &childrenList, parent](Id childId)
		{
			if (!P_EnsureMsg(childId != parent, "An entity can't be attached to itself"))
			    [[unlikely]]
			{
				return;
			}

			if (auto* cChild = access.TryGet<CChild>(childId))
			{
				if (cChild->parent == parent) [[unlikely]]    // Already attached
				{
					return;
				}
				else if (!P_EnsureMsg(IsNone(cChild->parent),
				             "An entity trying to be attached already has a parent. Consider using "
				             "TransferIdChildren()"))
				{
					return;
				}
				cChild->parent = parent;
			}
			else
			{
				access.Add<CChild>(childId).parent = parent;
			}
			childrenList.Add(childId);
		});
	}

	void AttachIdAfter(
	    TIdScopeRef<Writes<CChild, CParent>> access, Id parent, TView<Id> childrenIds, Id prevChild)
	{
		TArray<Id> attached;
		attached.Reserve(childrenIds.Size());
		childrenIds.Each([&access, &attached, parent](Id child)
		{
			if (child == parent)
			{
				P_EnsureMsg(false, "An entity can't be attached to itself");
				return;
			}

			if (auto* cChild = access.TryGet<CChild>(child))
			{
				if (cChild->parent == parent)    // Already attached
				{
					return;
				}
				if (!P_EnsureMsg(IsNone(cChild->parent),
				        "An entity trying to be attached already has a parent. Consider using "
				        "TransferIdChildren()"))
				{
					return;
				}
				cChild->parent = parent;
			}
			else
			{
				access.Add<CChild>(child).parent = parent;
			}
			attached.Add(child);
		});

		if (attached.IsEmpty())
		{
			return;
		}

		auto& childrenList  = access.GetOrAdd<CParent>(parent).children;
		const i32 prevIndex = childrenList.FindIndex(prevChild);
		childrenList.Insert(prevIndex != NO_INDEX ? prevIndex + 1 : childrenList.Size(), attached);
	}

	void TransferIdChildren(
	    TIdScopeRef<Writes<CChild, CParent>> access, TView<const Id> childrenIds, Id destination)
	{
		DetachIdParent(access, childrenIds, true);
		AttachId(access, destination, childrenIds);
	}

	void DetachIdParent(TIdScopeRef<Writes<CParent, CChild>> access, TView<const Id> childrenIds,
	    bool keepComponents)
	{
		TArray<Id> parents;
		parents.Reserve(childrenIds.Size());

		childrenIds.Each([&access, &parents](Id child)
		{
			if (auto* cChild = access.TryGet<CChild>(child))
			{
				parents.Add(cChild->parent);
				cChild->parent = NoId;
			}
		});

		if (!keepComponents)
		{
			childrenIds.Each([&access](Id child)
			{
				access.Remove<CChild>(child);
			});
		}

		// Sort to iterate avoiding duplicated parents
		parents.Sort();
		Id lastParent = NoId;

		if (keepComponents)
		{
			for (Id parent : parents)
			{
				if (parent == lastParent)
				{
					continue;
				}
				lastParent = parent;

				if (auto* cParent = access.TryGet<CParent>(parent))
				{
					cParent->children.Remove(childrenIds);
				}
			}
		}
		else
		{
			for (Id parent : parents)
			{
				if (parent == lastParent)
				{
					continue;
				}
				lastParent = parent;

				if (auto* cParent = access.TryGet<CParent>(parent))
				{
					cParent->children.Remove(childrenIds);
					if (cParent->children.IsEmpty())
					{
						access.Remove<CParent>(parent);
					}
				}
			}
		}
	}

	void DetachIdChildren(
	    TIdScopeRef<Writes<CParent, CChild>> access, TView<const Id> parents, bool keepComponents)
	{
		if (keepComponents)
		{
			parents.Each([&access](Id parent)
			{
				if (auto* cParent = access.TryGet<CParent>(parent))
				{
					for (Id child : cParent->children)
					{
						access.Get<CChild>(child).parent = NoId;
					}
					cParent->children.Clear();
				}
			});
		}
		else
		{
			parents.Each([&access](Id parent)
			{
				if (auto* cParent = access.TryGet<CParent>(parent))
				{
					for (Id child : cParent->children)
					{
						access.Remove<CChild>(child);
					}
					access.Remove<CParent>(parent);
				}
			});
		}
	}

	const TArray<Id>* GetIdChildren(TIdScopeRef<CParent> access, Id node)
	{
		auto* cParent = access.TryGet<const CParent>(node);
		return cParent ? &cParent->children : nullptr;
	}

	void GetIdChildren(
	    TIdScopeRef<CParent> access, TView<const Id> parentIds, TArray<Id>& outChildrenIds)
	{
		parentIds.Each([&access, &outChildrenIds](Id id)
		{
			if (const auto* cParent = access.TryGet<const CParent>(id))
			{
				outChildrenIds.Append(cParent->children);
			}
		});
	}

	void GetAllIdChildren(TIdScopeRef<CParent> access, TView<const Id> parentIds,
	    TArray<Id>& outChildrenIds, i32 depth)
	{
		if (depth == 0)
		{
			return;
		}
		else if (depth < 0)
		{
			depth = Limits<i32>::Max();
		}

		i32 firstSize = outChildrenIds.Size();
		GetIdChildren(access, parentIds, outChildrenIds);
		while (firstSize < outChildrenIds.Size() && --depth >= 1)
		{
			i32 lastSize = outChildrenIds.Size();
			for (i32 i = firstSize; i < lastSize; ++i)
			{
				if (const auto* cParent = access.TryGet<const CParent>(outChildrenIds[i]))
				{
					outChildrenIds.Append(cParent->children);
				}
			}
			firstSize = lastSize;
		}
	}

	Id GetIdParent(TIdScopeRef<CChild> access, Id childId)
	{
		if (const auto* cChild = access.TryGet<const CChild>(childId))
		{
			return cChild->parent;
		}
		return NoId;
	}

	void GetIdParent(
	    TIdScopeRef<CChild> access, TView<const Id> childrenIds, TArray<Id>& outParents)
	{
		outParents.Clear(Shrink::No);
		for (Id childId : childrenIds)
		{
			const auto* child = access.TryGet<const CChild>(childId);
			if (child && !IsNone(child->parent))
			{
				outParents.AddUnique(child->parent);
			}
		}
	}
	void GetAllIdParents(
	    TIdScopeRef<CChild> access, TView<const Id> childrenIds, TArray<Id>& outParents)
	{
		outParents.Clear(Shrink::No);

		TArray<Id> currentIds{childrenIds};
		TArray<Id> parentIds;

		while (currentIds.Size() > 0)
		{
			GetIdParent(access, currentIds, parentIds);
			outParents.Append(parentIds);
			Swap(currentIds, parentIds);
			parentIds.Clear(Shrink::No);
		}
	}

	Id FindIdParent(TIdScopeRef<CChild> access, Id childId, const TFunction<bool(Id)>& callback)
	{
		while (!IsNone(childId))
		{
			childId = GetIdParent(access, childId);
			if (callback(childId))
			{
				return childId;
			}
		}
		return NoId;
	}
	void FindIdParents(TIdScopeRef<CChild> access, TView<const Id> childrenIds,
	    TArray<Id>& outParentIds, const TFunction<bool(Id)>& callback)
	{
		outParentIds.Clear(Shrink::No);

		TArray<Id> currentIds{childrenIds};
		TArray<Id> parentIds;

		while (currentIds.Size() > 0)
		{
			GetIdParent(access, currentIds, parentIds);
			for (i32 i = 0; i < parentIds.Size();)
			{
				const Id parentId = parentIds[i];
				if (callback(parentId))
				{
					outParentIds.Add(parentId);
					parentIds.RemoveAtSwap(i, Shrink::No);
				}
				else
				{
					++i;
				}
			}
			Swap(currentIds, parentIds);
			parentIds.Clear(Shrink::No);
		}
	}


	bool FixParentIdLinks(TIdScopeRef<Writes<CChild>, CParent> scope, TView<Id> parents)
	{
		bool fixed = false;
		for (Id parentId : parents)
		{
			if (const auto* parent = scope.TryGet<const CParent>(parentId))
			{
				for (Id childId : parent->children)
				{
					if (auto* child = scope.TryGet<CChild>(childId))
					{
						if (child->parent != parentId)
						{
							child->parent = parentId;
							fixed         = true;
						}
					}
					else
					{
						scope.Add<CChild>(childId, {parentId});
						fixed = true;
					}
				}
			}
		}
		return fixed;
	}

	bool ValidateParentIdLinks(TIdScopeRef<CChild, CParent> scope, TView<Id> parents)
	{
		for (Id parentId : parents)
		{
			if (const auto* parent = scope.TryGet<const CParent>(parentId))
			{
				for (Id childId : parent->children)
				{
					const auto* child = scope.TryGet<const CChild>(childId);
					if (!child || child->parent != parentId)
					{
						return false;
					}
				}
			}
		}
		return true;
	}

	void GetIdParentRoots(TIdScopeRef<CChild> scope, TView<const Id> childrenIds,
	    TArray<Id>& outRoots, bool considerChildren)
	{
		outRoots.Clear(Shrink::No);

		TArray<Id> parentIds;
		if (!considerChildren)
		{
			GetIdParent(scope, childrenIds, parentIds);
			childrenIds = parentIds;
		}

		for (Id id : childrenIds)
		{
			while (true)
			{
				const auto* child = scope.TryGet<const CChild>(id);
				if (!child || IsNone(child->parent))
				{
					outRoots.AddUniqueSorted(id);
					break;
				}
				id = child->parent;
			}
		}
	}

	void GetIdRoots(TIdScopeRef<CChild, CParent> access, TArray<Id>& outRoots)
	{
		outRoots = FindAllIdsWith<CParent>(access);
		ExcludeIdsWith<CChild>(access, outRoots);
	}
}    // namespace p
