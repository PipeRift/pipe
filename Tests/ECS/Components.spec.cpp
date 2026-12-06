// Copyright 2015-2026 Piperift. All Rights Reserved.

#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


namespace
{
	struct FValue
	{
		static u32 destructed;
		i32 value = 0;

		FValue() = default;
		explicit FValue(i32 value) : value{value} {}
		~FValue()
		{
			++destructed;
		}
	};
	u32 FValue::destructed = 0;

	struct FTag
	{};

	struct FLarge
	{
		static constexpr i32 pageSize = 8;
		u8 data[64] = {};
	};

	struct FSwapPayload
	{
		static constexpr p::PoolRemovePolicy removePolicy = p::PoolRemovePolicy::Swap;
		i32 value = 0;
	};

	struct FInPlacePayload
	{
		i32 value = 0;
	};

	struct FPoolPayload
	{
		static constexpr i32 pageSize = 8;
		u8 bytes[1024] = {};
	};

	/** Counts live components: the pool arrays also hold removed slots until Compact(). */
	template<typename Component>
	i32 CountLive(const TPool<Component>& pool)
	{
		i32 count = 0;
		for (const Id id : pool.GetIdList())
		{
			if (!IsNone(id))
			{
				++count;
			}
		}
		return count;
	}
}    // namespace


P_SPEC("ECS.Components", []()
{
	It("CanAdd", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);

		Expect(ctx.Has<FValue>(id)).ToBeFalse();
		Expect(ctx.TryGet<FValue>(id)).ToEqual(nullptr);

		FValue& comp = ctx.Add<FValue>(id);
		Expect(comp.value).ToEqual(0);
		Expect(ctx.Has<FValue>(id)).ToBeTrue();
		Expect(ctx.TryGet<FValue>(id)).ToNotEqual(nullptr);
	});

	It("CanAddWithValue", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);

		ctx.Add<FValue>(id, FValue{7});
		Expect(ctx.Get<FValue>(id).value).ToEqual(7);
	});

	It("AddSameComponentReplacesValue", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);

		ctx.Add<FValue>(id, FValue{1});
		ctx.Add<FValue>(id, FValue{2});

		Expect(ctx.Get<FValue>(id).value).ToEqual(2);
		Expect(ctx.AssurePool<FValue>().Size()).ToEqual(1);
	});

	It("CanAddMany", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);

		ctx.AddN<FValue>(ids);
		for (Id id : ids)
		{
			Expect(ctx.Has<FValue>(id)).ToBeTrue();
			Expect(ctx.Get<FValue>(id).value).ToEqual(0);
		}
	});

	It("CanAddManyWithValues", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);

		ctx.AddN(ids, FValue{9});
		for (Id id : ids)
		{
			Expect(ctx.Get<FValue>(id).value).ToEqual(9);
		}

		const TArray<FValue> values{FValue{1}, FValue{2}, FValue{3}};
		ctx.AddN(ids, TView<const FValue>{values});
		for (i32 i = 0; i < ids.Size(); ++i)
		{
			Expect(ctx.Get<FValue>(ids[i]).value).ToEqual(i + 1);
		}
	});

	It("CanAddEmptyComponent", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);

		ctx.Add<FTag>(id);
		Expect(ctx.Has<FTag>(id)).ToBeTrue();
		// Empty components hold no value.
		Expect(ctx.TryGet<FTag>(id)).ToEqual(nullptr);
	});

	It("CanRemoveOne", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FValue, FTag>(id);

		FValue::destructed = 0;
		ctx.Remove<FValue>(id);
		Expect(ctx.Has<FValue>(id)).ToBeFalse();
		Expect(ctx.TryGet<FValue>(id)).ToEqual(nullptr);
		Expect(ctx.Has<FTag>(id)).ToBeTrue();
		Expect(FValue::destructed).ToEqual(1);
	});

	It("CanRemoveMany", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		ctx.AddN<FValue>(ids);

		const TView<const Id> firstHalf{ids.Data(), ids.Data() + 2};
		ctx.Remove<FValue>(firstHalf);
		Expect(ctx.Has<FValue>(ids[0])).ToBeFalse();
		Expect(ctx.Has<FValue>(ids[1])).ToBeFalse();
		Expect(ctx.Has<FValue>(ids[2])).ToBeTrue();
		Expect(ctx.Has<FValue>(ids[3])).ToBeTrue();
	});

	It("CannotFindRemovedComponent", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FValue>(id);
		ctx.Remove<FValue>(id);

		Expect(ctx.TryGet<FValue>(id)).ToEqual(nullptr);
		Expect(ctx.Has<FValue>(id)).ToBeFalse();
	});

	It("RemovingMissingIsNoOp", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FTag>(id);

		ctx.Remove<FValue>(id);
		Expect(ctx.Has<FTag>(id)).ToBeTrue();
	});

	It("CanClearPool", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);
		ctx.AddN<FValue>(ids);

		ctx.ClearPool<FValue>();
		Expect(ctx.AssurePool<FValue>().Size()).ToEqual(0);
		for (Id id : ids)
		{
			Expect(ctx.Has<FValue>(id)).ToBeFalse();
		}
	});

	It("DestroysComponentsOnReset", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);
		ctx.AddN<FValue>(ids);

		FValue::destructed = 0;
		ctx.Reset();
		Expect(FValue::destructed).ToEqual(3);
		Expect(ctx.IsValid(ids[0])).ToBeFalse();
	});

	It("RemovesComponentsWithEntityInstant", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FValue, FTag>(id);

		RmId(ctx, id, RmIdFlags::Instant);
		Expect(ctx.IsValid(id)).ToBeFalse();
		Expect(ctx.Has<FValue>(id)).ToBeFalse();
		Expect(ctx.Has<FTag>(id)).ToBeFalse();
	});

	It("RemovesComponentsWithEntityDeferred", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FValue, FTag>(id);

		RmId(ctx, id);
		// Deferred removals keep components until flush, but the id is already invalid.
		Expect(ctx.IsValid(id)).ToBeFalse();
		Expect(ctx.Has<FValue>(id)).ToBeTrue();
		Expect(ctx.Has<CRemoved>(id)).ToBeTrue();

		FlushDeferredRemovals(ctx);
		Expect(ctx.Has<FValue>(id)).ToBeFalse();
		Expect(ctx.Has<FTag>(id)).ToBeFalse();
		Expect(ctx.Has<CRemoved>(id)).ToBeFalse();
	});

	It("ReusesRemovedSlots", []()
	{
		IdContext ctx;
		TArray<Id> ids{8};
		AddId(ctx, ids);
		ctx.AddN<FValue>(ids);
		ctx.Remove<FValue>(ids);

		TArray<Id> next{8};
		AddId(ctx, next);
		ctx.AddN<FValue>(next);

		// Removing and re-adding must not grow the pool.
		Expect(ctx.AssurePool<FValue>().Size()).ToEqual(8);
		for (Id id : next)
		{
			Expect(ctx.Has<FValue>(id)).ToBeTrue();
		}
	});

	It("DoesNotInheritStaleComponentsOnRecycledIds", []()
	{
		IdContext ctx;
		const Id first = AddId(ctx);
		ctx.Add<FValue>(first);
		RmId(ctx, first);
		FlushDeferredRemovals(ctx);

		const Id recycled = AddId(ctx);
		Expect(recycled.GetIndex()).ToEqual(first.GetIndex());
		Expect(recycled.GetVersion()).ToBeGreater(first.GetVersion());
		Expect(ctx.Has<FValue>(recycled)).ToBeFalse();
	});

	It("CanCompactRemovedSlots", []()
	{
		IdContext ctx;
		const Id a = AddId(ctx);
		const Id b = AddId(ctx);
		const Id c = AddId(ctx);
		ctx.Add<FValue>(a, FValue{1});
		ctx.Add<FValue>(b, FValue{2});
		ctx.Add<FValue>(c, FValue{3});

		ctx.Remove<FValue>(a);
		ctx.Remove<FValue>(b);
		Expect(ctx.AssurePool<FValue>().Size()).ToEqual(3);

		auto& pool = ctx.AssurePool<FValue>();
		pool.Compact();
		Expect(pool.Size()).ToEqual(1);
		Expect(ctx.Get<FValue>(c).value).ToEqual(3);
	});

	It("ReportsPoolEmptiness", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		auto& pool = ctx.AssurePool<FValue>();
		Expect(pool.IsEmpty()).ToBeTrue();

		ctx.Add<FValue>(id);
		Expect(pool.IsEmpty()).ToBeFalse();
		Expect(pool.Size()).ToEqual(1);

		// InPlace removal keeps a reusable slot until compaction.
		ctx.Remove<FValue>(id);
		Expect(pool.Size()).ToEqual(1);
		Expect(pool.IsEmpty()).ToBeFalse();
		pool.Compact();
		Expect(pool.Size()).ToEqual(0);
		Expect(pool.IsEmpty()).ToBeTrue();
	});

	It("SupportsLargeComponentPages", []()
	{
		IdContext ctx;
		TArray<Id> ids{20};
		AddId(ctx, ids);
		ctx.AddN<FLarge>(ids);

		Expect(ctx.AssurePool<FLarge>().Size()).ToEqual(20);
		for (Id id : ids)
		{
			Expect(ctx.Has<FLarge>(id)).ToBeTrue();
		}
	});

	It("IteratesAndFinds", []()
	{
		IdContext ctx;
		const Id a = AddId(ctx);
		const Id b = AddId(ctx);
		const Id c = AddId(ctx);
		ctx.Add<FValue>(a, FValue{1});
		ctx.Add<FValue>(b, FValue{2});
		ctx.Add<FValue>(c, FValue{3});

		auto& pool = ctx.AssurePool<FValue>();

		TArray<Id> visited;
		for (Id id : pool)
		{
			visited.Add(id);
		}
		Expect(visited).ToEqual(TArray<Id>{a, b, c});

		const auto found = pool.Find(b);
		Expect(found != pool.end()).ToBeTrue();
		Expect(*found).ToEqual(b);
		Expect(found - pool.begin()).ToEqual(1);
		Expect(pool.GetIdFromIndex(1)).ToEqual(b);
		Expect(pool.GetIdFromIndex(99)).ToEqual(NoId);
		Expect(pool.Find(AddId(ctx)) == pool.end()).ToBeTrue();

		ctx.Remove<FValue>(b);
		Expect(pool.Find(b) == pool.end()).ToBeTrue();
		// Removed slots stay visible until the pool is compacted.
		Expect(pool.Size()).ToEqual(3);
		pool.Compact();
		Expect(pool.Size()).ToEqual(2);
	});

	It("SupportsSwapRemovePolicy", []()
	{
		static_assert(TPool<FSwapPayload>::removePolicy == PoolRemovePolicy::Swap);

		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		for (i32 i = 0; i < ids.Size(); ++i)
		{
			ctx.Add<FSwapPayload>(ids[i], FSwapPayload{i});
		}

		auto& pool = ctx.AssurePool<FSwapPayload>();
		Expect(pool.Size()).ToEqual(4);
		Expect(CountLive(pool)).ToEqual(4);

		// Removing a middle id swaps the last slot in; no tombstone remains.
		ctx.Remove<FSwapPayload>(ids[1]);
		Expect(pool.Size()).ToEqual(3);
		Expect(CountLive(pool)).ToEqual(3);
		Expect(ctx.Has<FSwapPayload>(ids[1])).ToBeFalse();
		for (const i32 i : {0, 2, 3})
		{
			Expect(ctx.Get<FSwapPayload>(ids[i]).value).ToEqual(i);
			Expect(*pool.Find(ids[i])).ToEqual(ids[i]);
		}

		// Removing the last slot must not corrupt the sparse index.
		ctx.Remove<FSwapPayload>(ids[3]);
		Expect(pool.Size()).ToEqual(2);
		Expect(ctx.Get<FSwapPayload>(ids[2]).value).ToEqual(2);

		// Compaction is a no-op for swap pools.
		pool.Compact();
		Expect(pool.Size()).ToEqual(2);
		Expect(ctx.Get<FSwapPayload>(ids[0]).value).ToEqual(0);
		Expect(ctx.Get<FSwapPayload>(ids[2]).value).ToEqual(2);

		IdContext copy{ctx};
		Expect(copy.AssurePool<FSwapPayload>().Size()).ToEqual(2);
		Expect(copy.Get<FSwapPayload>(ids[0]).value).ToEqual(0);
		Expect(copy.Get<FSwapPayload>(ids[2]).value).ToEqual(2);
	});

	It("ResolvesRemovePolicyAtCompileTime", []()
	{
		static_assert(TComponentRemovePolicy<FSwapPayload>::value == PoolRemovePolicy::Swap);
		static_assert(TComponentRemovePolicy<FInPlacePayload>::value == PoolRemovePolicy::InPlace);
		// The member must be picked up by the pool of the component, not by a wrapper type.
		static_assert(TComponentRemovePolicy<Mut<FSwapPayload>>::value == PoolRemovePolicy::Swap);

		IdContext ctx;
		const Id a = AddId(ctx);
		const Id b = AddId(ctx);
		ctx.Add<FInPlacePayload>(a, FInPlacePayload{1});
		ctx.Add<FInPlacePayload>(b, FInPlacePayload{2});
		ctx.Remove<FInPlacePayload>(a);

		// InPlace default keeps a tombstone, so slots stay at 2 while one is live.
		auto& pool = ctx.AssurePool<FInPlacePayload>();
		Expect(pool.Size()).ToEqual(2);
		Expect(CountLive(pool)).ToEqual(1);
		Expect(ctx.Get<FInPlacePayload>(b).value).ToEqual(2);
	});

	It("CopiesPoolWithRemovedSlots", []()
	{
		IdContext source;
		const Id a = AddId(source);
		const Id b = AddId(source);
		const Id c = AddId(source);
		source.Add<FValue>(a, FValue{10});
		source.Add<FValue>(b, FValue{20});
		source.Add<FValue>(c, FValue{30});
		source.Remove<FValue>(a);
		Expect(source.Has<FValue>(a)).ToBeFalse();

		IdContext copy{source};
		Expect(copy.Has<FValue>(a)).ToBeFalse();
		Expect(copy.Get<FValue>(b).value).ToEqual(20);
		Expect(copy.Get<FValue>(c).value).ToEqual(30);
		// Copying drops tombstones instead of carrying reusable slots.
		Expect(copy.AssurePool<FValue>().Size()).ToEqual(2);

		auto& sourcePool = source.AssurePool<FValue>();
		sourcePool.Compact();
		Expect(sourcePool.Size()).ToEqual(2);
		Expect(source.Get<FValue>(b).value).ToEqual(20);
		Expect(source.Get<FValue>(c).value).ToEqual(30);
	});

	It("ReportsDeferredRemovalsThroughPoolInterface", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		RmId(ctx, id);
		Expect(ctx.Has<CRemoved>(id)).ToBeTrue();

		const IPool* removedPool = ctx.GetPool<CRemoved>();
		Expect(removedPool).ToNotEqual(nullptr);
		Expect(removedPool->IsEmpty()).ToBeFalse();
		Expect(removedPool->Size()).ToEqual(1);

		FlushDeferredRemovals(ctx);
		Expect(removedPool->IsEmpty()).ToBeTrue();
		Expect(ctx.Has<CRemoved>(id)).ToBeFalse();
	});

	It("ReleasesComponentPagesOnCompact", []()
	{
		IdContext ctx;
		TArray<Id> ids{80};
		AddId(ctx, ids);
		ctx.AddN<FPoolPayload>(ids);

		const TView<const Id> removed{ids.Data(), ids.Data() + 76};
		ctx.Remove<FPoolPayload>(removed);
		Expect(ctx.Has<FPoolPayload>(ids[79])).ToBeTrue();

		auto& pool = ctx.AssurePool<FPoolPayload>();
		Expect(pool.Size()).ToEqual(80);
		Expect(CountLive(pool)).ToEqual(4);

		const MemoryStats* components = ctx.GetComponentArena().GetStats();
		components->CollectStats();
		Expect(components->used >= sizet(64) * 1024).ToBeTrue();

		pool.Compact();
		pool.Shrink();
		Expect(pool.Size()).ToEqual(4);
		Expect(CountLive(pool)).ToEqual(4);

		components->CollectStats();
		Expect(components->used < sizet(32) * 1024).ToBeTrue();
	});

	It("ReleasesAllPagesWhenEmptiedPoolIsCompacted", []()
	{
		IdContext ctx;
		TArray<Id> ids{80};
		AddId(ctx, ids);
		ctx.AddN<FPoolPayload>(ids);

		ctx.Remove<FPoolPayload>(ids);
		auto& pool = ctx.AssurePool<FPoolPayload>();
		Expect(CountLive(pool)).ToEqual(0);
		// Removed slots stay reusable until compacted.
		Expect(pool.Size()).ToEqual(80);
		Expect(pool.IsEmpty()).ToBeFalse();

		pool.Compact();
		pool.Shrink();
		Expect(pool.Size()).ToEqual(0);
		Expect(pool.IsEmpty()).ToBeTrue();

		const MemoryStats* components = ctx.GetComponentArena().GetStats();
		components->CollectStats();
		// The sparse index keeps one 16 KB id-indices page; component pages are released.
		Expect(components->used < sizet(24) * 1024).ToBeTrue();
	});
});
