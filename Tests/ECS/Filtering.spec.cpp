// Copyright 2015-2026 Piperift. All Rights Reserved.

#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


namespace
{
	struct FTagA
	{};
	struct FTagB
	{};
	struct FTagC
	{};
	struct FUnused
	{};

	void AddTags(IdContext& ctx, Id id, bool a, bool b, bool c)
	{
		if (a)
		{
			ctx.Add<FTagA>(id);
		}
		if (b)
		{
			ctx.Add<FTagB>(id);
		}
		if (c)
		{
			ctx.Add<FTagC>(id);
		}
	}

	TArray<Id> Sorted(TArray<Id> ids)
	{
		ids.Sort();
		return ids;
	}
}    // namespace


P_SPEC("ECS.Filtering", []()
{
	It("FindAllIdsWithMatchesAllComponents", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], true, true, false);
		AddTags(ctx, ids[2], false, true, true);
		AddTags(ctx, ids[3], true, true, true);

		const TArray<Id> ab = FindAllIdsWith<FTagA, FTagB>(ctx);
		Expect(Sorted(ab)).ToEqual(TArray<Id>{ids[1], ids[3]});

		const TArray<Id> none = FindAllIdsWith<FTagA, FTagC>(ctx);
		Expect(none).ToEqual(TArray<Id>{ids[3]});
	});

	It("FindAllIdsWithMatchesAnyComponent", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], false, true, false);
		AddTags(ctx, ids[2], false, false, true);
		AddTags(ctx, ids[3], false, false, false);

		const TArray<Id> any = FindAllIdsWithAny<FTagA, FTagC>(ctx);
		Expect(Sorted(any)).ToEqual(TArray<Id>{ids[0], ids[2]});

		const TArray<Id> unique = FindAllIdsWithAnyUnique<FTagA, FTagB>(ctx);
		Expect(Sorted(unique)).ToEqual(TArray<Id>{ids[0], ids[1]});
	});

	It("FindAllIgnoresRemovedSlots", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], true, false, false);
		AddTags(ctx, ids[2], true, false, false);

		ctx.Remove<FTagA>(ids[0]);
		Expect(FindAllIdsWith<FTagA>(ctx)).ToEqual(TArray<Id>{ids[1], ids[2]});
		const TArray<Id> any = FindAllIdsWithAny<FTagA>(ctx);
		Expect(Sorted(any)).ToEqual(TArray<Id>{ids[1], ids[2]});
	});

	It("FindAllWithEmptyOrMissingPoolsIsEmpty", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FTagA>(id);

		Expect(FindAllIdsWith<FUnused>(ctx).IsEmpty()).ToBeTrue();
		Expect(FindAllIdsWith<FTagA, FUnused>(ctx).IsEmpty()).ToBeTrue();

		// Direct API with no pools at all.
		TArray<Id> ids;
		FindAllIdsWith(TView<const IPool* const>{}, ids);
		Expect(ids.IsEmpty()).ToBeTrue();
	});

	It("GetFirstIdWithSkipsRemovedSlots", []()
	{
		IdContext ctx;
		const Id first = AddId(ctx);
		const Id second = AddId(ctx);
		ctx.Add<FTagA>(first);
		ctx.Add<FTagA>(second);
		ctx.Remove<FTagA>(first);

		Expect(GetFirstIdWith<FTagA>(ctx)).ToEqual(second);
		Expect(GetFirstIdWith<FTagA, FTagB>(ctx)).ToEqual(NoId);

		ctx.Remove<FTagA>(second);
		Expect(GetFirstIdWith<FTagA>(ctx)).ToEqual(NoId);
	});

	It("GetFirstIdWithEmptyInputIsNoId", []()
	{
		Expect(GetFirstIdWith(TView<const IPool* const>{})).ToEqual(NoId);
	});

	It("ExcludeIdsWithRemovesMatchingIds", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], false, true, false);
		AddTags(ctx, ids[2], false, false, true);

		TArray<Id> kept = ids;
		ExcludeIdsWith<FTagA, FTagB>(ctx, kept);
		Expect(Sorted(kept)).ToEqual(TArray<Id>{ids[2], ids[3]});
	});

	It("ExcludeIdsWithoutRemovesUnmatchedIds", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], false, true, false);

		TArray<Id> kept = ids;
		ExcludeIdsWithout<FTagA>(ctx, kept);
		Expect(kept).ToEqual(TArray<Id>{ids[0]});
	});

	It("ExcludeWithMissingPoolIsNoOp", []()
	{
		IdContext ctx;
		TArray<Id> ids{2};
		AddId(ctx, ids);

		TArray<Id> kept = ids;
		ExcludeIdsWith<FUnused>(ctx, kept);
		ExcludeIdsWithStable<FUnused>(ctx, kept);
		Expect(kept).ToEqual(ids);
	});

	It("ExcludeWithoutMissingPoolRemovesAll", []()
	{
		IdContext ctx;
		TArray<Id> ids{2};
		AddId(ctx, ids);

		TArray<Id> unstable = ids;
		ExcludeIdsWithout<FUnused>(ctx, unstable);
		Expect(unstable.IsEmpty()).ToBeTrue();

		TArray<Id> stable = ids;
		ExcludeIdsWithoutStable<FUnused>(ctx, stable);
		Expect(stable.IsEmpty()).ToBeTrue();
	});

	It("ExcludeIdsWithoutAnyKeepsIdsWithAnyComponent", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], false, true, false);
		AddTags(ctx, ids[2], false, false, false);

		TArray<Id> unstable = ids;
		ExcludeIdsWithoutAny<FTagA, FTagB>(ctx, unstable);
		Expect(Sorted(unstable)).ToEqual(TArray<Id>{ids[0], ids[1]});

		TArray<Id> stable = ids;
		ExcludeIdsWithoutAnyStable<FTagA, FTagB>(ctx, stable);
		Expect(stable).ToEqual(TArray<Id>{ids[0], ids[1]});
	});

	It("ExcludeIdsWithoutAnyHandlesMultipleWords", []()
	{
		IdContext ctx;
		TArray<Id> ids{100};
		AddId(ctx, ids);
		ctx.Add<FTagA>(ids[0]);
		ctx.Add<FTagA>(ids[63]);
		ctx.Add<FTagA>(ids[64]);
		ctx.Add<FTagA>(ids[99]);

		TArray<Id> unstable = ids;
		ExcludeIdsWithoutAny<FTagA>(ctx, unstable);
		Expect(Sorted(unstable)).ToEqual(TArray<Id>{ids[0], ids[63], ids[64], ids[99]});

		TArray<Id> stable = ids;
		ExcludeIdsWithoutAnyStable<FTagA>(ctx, stable);
		Expect(stable).ToEqual(TArray<Id>{ids[0], ids[63], ids[64], ids[99]});
	});

	It("ExcludeIdsWithoutAnyKeepsDuplicateMatches", []()
	{
		IdContext ctx;
		const Id a = AddId(ctx);
		const Id b = AddId(ctx);
		ctx.Add<FTagA>(a);

		TArray<Id> unstable{a, b, a, b};
		ExcludeIdsWithoutAny<FTagA>(ctx, unstable);
		Expect(Sorted(unstable)).ToEqual(TArray<Id>{a, a});

		TArray<Id> stable{a, b, a, b};
		ExcludeIdsWithoutAnyStable<FTagA>(ctx, stable);
		Expect(stable).ToEqual(TArray<Id>{a, a});
	});

	It("ExcludeIdsWithoutAnyWithNoPoolsRemovesAll", []()
	{
		IdContext ctx;
		TArray<Id> ids{2};
		AddId(ctx, ids);

		ExcludeIdsWithoutAny(TView<const IPool* const>{}, ids);
		Expect(ids.IsEmpty()).ToBeTrue();
	});

	It("FindIdsWithSelectsFromSource", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], true, false, false);
		AddTags(ctx, ids[2], false, true, false);

		const TArray<Id> source{ids[0], ids[2], ids[3]};
		Expect(Sorted(FindIdsWith<FTagA>(ctx, source))).ToEqual(TArray<Id>{ids[0]});
		Expect(Sorted(FindIdsWithout<FTagA>(ctx, source))).ToEqual(TArray<Id>{ids[2], ids[3]});
	});

	It("FindIdsWithMissingPoolIsEmpty", []()
	{
		IdContext ctx;
		TArray<Id> ids{2};
		AddId(ctx, ids);

		Expect(FindIdsWith<FUnused>(ctx, ids).IsEmpty()).ToBeTrue();
		Expect(Sorted(FindIdsWithout<FUnused>(ctx, ids))).ToEqual(Sorted(ids));
	});

	It("ExtractIdsWithMovesMatchingIds", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		AddTags(ctx, ids[1], false, true, false);
		AddTags(ctx, ids[2], true, false, false);

		TArray<Id> source{ids[0], ids[1], ids[2]};
		TArray<Id> extracted;
		ExtractIdsWith<FTagA>(ctx, source, extracted);
		Expect(Sorted(extracted)).ToEqual(TArray<Id>{ids[0], ids[2]});
		Expect(source).ToEqual(TArray<Id>{ids[1]});

		TArray<Id> orderedSource{ids[0], ids[1], ids[2]};
		const TArray<Id> ordered = ExtractIdsWithStable<FTagA>(ctx, orderedSource);
		Expect(Sorted(ordered)).ToEqual(TArray<Id>{ids[0], ids[2]});
		Expect(orderedSource).ToEqual(TArray<Id>{ids[1]});
	});

	It("ExtractIdsWithoutMovesUnmatchedIds", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);

		TArray<Id> source{ids[0], ids[1], ids[2]};
		TArray<Id> extracted;
		ExtractIdsWithout<FTagA>(ctx, source, extracted);
		Expect(Sorted(extracted)).ToEqual(TArray<Id>{ids[1], ids[2]});
		Expect(source).ToEqual(TArray<Id>{ids[0]});

		TArray<Id> orderedSource{ids[0], ids[1], ids[2]};
		const TArray<Id> ordered = ExtractIdsWithoutStable<FTagA>(ctx, orderedSource);
		Expect(Sorted(ordered)).ToEqual(TArray<Id>{ids[1], ids[2]});
	});

	It("ExtractWithMissingPoolMovesNothingOut", []()
	{
		IdContext ctx;
		TArray<Id> ids{2};
		AddId(ctx, ids);

		TArray<Id> source = ids;
		TArray<Id> extracted;
		ExtractIdsWith<FUnused>(ctx, source, extracted);
		Expect(extracted.IsEmpty()).ToBeTrue();
		Expect(Sorted(source)).ToEqual(Sorted(ids));

		TArray<Id> withoutSource = ids;
		TArray<Id> withoutExtracted;
		ExtractIdsWithout<FUnused>(ctx, withoutSource, withoutExtracted);
		Expect(Sorted(withoutExtracted)).ToEqual(Sorted(ids));
		Expect(withoutSource.IsEmpty()).ToBeTrue();
	});

	It("ExcludeIdsInvalidRemovesRemovedIds", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);
		RmId(ctx, ids[1], RmIdFlags::Instant);

		TArray<Id> unstable = ids;
		ExcludeIdsInvalid(ctx, unstable);
		Expect(Sorted(unstable)).ToEqual(TArray<Id>{ids[0], ids[2]});

		TArray<Id> stable = ids;
		ExcludeIdsInvalidStable(ctx, stable);
		Expect(stable).ToEqual(TArray<Id>{ids[0], ids[2]});
	});

	It("CanFilterCRemovedMarker", []()
	{
		IdContext ctx;
		TArray<Id> ids{3};
		AddId(ctx, ids);
		AddTags(ctx, ids[0], true, false, false);
		RmId(ctx, ids[0]);
		RmId(ctx, ids[2]);

		const TArray<Id> removed = FindAllIdsWith<CRemoved>(ctx);
		Expect(Sorted(removed)).ToEqual(TArray<Id>{ids[0], ids[2]});

		FlushDeferredRemovals(ctx);
		Expect(FindAllIdsWith<CRemoved>(ctx).IsEmpty()).ToBeTrue();
	});
});
