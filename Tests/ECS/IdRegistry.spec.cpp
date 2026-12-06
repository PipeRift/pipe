// Copyright 2015-2026 Piperift. All Rights Reserved.

#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


P_SPEC("ECS.IdRegistry", []()
{
	It("CanCreateOne", []()
	{
		IdRegistry ids;
		Expect(ids.Size()).ToEqual(0);

		const Id id = ids.Create();
		Expect(id).ToNotEqual(NoId);
		Expect(ids.IsValid(id)).ToBeTrue();
		Expect(ids.WasRemoved(id)).ToBeFalse();
		Expect(ids.Size()).ToEqual(1);
	});

	It("CanCreateMany", []()
	{
		IdRegistry ids;
		TArray<Id> list{3};
		ids.Create(list);

		Expect(ids.Size()).ToEqual(3);
		for (i32 i = 0; i < list.Size(); ++i)
		{
			Expect(list[i].GetIndex()).ToEqual(i);
			Expect(ids.IsValid(list[i])).ToBeTrue();
		}
	});

	It("CannotCreateDuplicateIndices", []()
	{
		IdRegistry ids;
		TArray<Id> list{4};
		ids.Create(list);

		for (i32 i = 0; i < list.Size(); ++i)
		{
			for (i32 j = i + 1; j < list.Size(); ++j)
			{
				Expect(list[i].GetIndex()).ToNotEqual(list[j].GetIndex());
			}
		}
	});

	It("CanRemoveInstant", []()
	{
		IdRegistry ids;
		const Id id = ids.Create();

		Expect(ids.RemoveInstant(id)).ToBeTrue();
		Expect(ids.IsValid(id)).ToBeFalse();
		Expect(ids.WasRemoved(id)).ToBeTrue();
		Expect(ids.Size()).ToEqual(0);
	});

	It("CannotRemoveUnknownId", []()
	{
		IdRegistry ids;
		const Id id = ids.Create();
		ids.RemoveInstant(id);

		Expect(ids.RemoveInstant(id)).ToBeFalse();
		Expect(ids.Remove(id)).ToBeFalse();
		Expect(ids.RemoveInstant(NoId)).ToBeFalse();
	});

	It("CanRemoveMany", []()
	{
		IdRegistry ids;
		TArray<Id> list{4};
		ids.Create(list);

		const TView<const Id> partial{list.Data(), list.Data() + 2};
		Expect(ids.RemoveInstant(partial)).ToBeTrue();
		Expect(ids.Size()).ToEqual(2);
		Expect(ids.IsValid(list[0])).ToBeFalse();
		Expect(ids.IsValid(list[1])).ToBeFalse();
		Expect(ids.IsValid(list[2])).ToBeTrue();
	});

	It("CanRemoveDeferred", []()
	{
		IdRegistry ids;
		const Id id = ids.Create();

		Expect(ids.Remove(id)).ToBeTrue();
		Expect(ids.IsValid(id)).ToBeFalse();
		Expect(ids.Size()).ToEqual(0);
		Expect(ids.GetDeferredRemovals().Size()).ToEqual(1);

		Expect(ids.FlushDeferredRemovals()).ToBeTrue();
		Expect(ids.GetDeferredRemovals().IsEmpty()).ToBeTrue();
		Expect(ids.FlushDeferredRemovals()).ToBeFalse();
	});

	It("ReusesRemovedIndices", []()
	{
		IdRegistry ids;
		ids.Create();
		const Id id = ids.Create();
		ids.Create();

		ids.RemoveInstant(id);
		const Id recycled = ids.Create();
		Expect(recycled.GetIndex()).ToEqual(id.GetIndex());
		Expect(recycled.GetVersion()).ToBeGreater(id.GetVersion());
		Expect(ids.IsValid(recycled)).ToBeTrue();
		Expect(ids.IsValid(id)).ToBeFalse();
	});

	It("ResolvesValidVersions", []()
	{
		IdRegistry ids;
		Expect(ids.GetValidVersion(0).IsSet()).ToBeFalse();

		const Id id = ids.Create();
		const auto version = ids.GetValidVersion(id.GetIndex());
		Expect(version.IsSet()).ToBeTrue();
		Expect(*version).ToEqual(id.GetVersion());

		ids.RemoveInstant(id);
		Expect(ids.GetValidVersion(id.GetIndex()).IsSet()).ToBeFalse();
	});

	It("DoesNotReuseDeferredIndicesUntilFlushed", []()
	{
		IdRegistry ids;
		ids.Create();
		const Id id = ids.Create();
		ids.Create();

		ids.Remove(id);
		const Id notRecycled = ids.Create();
		Expect(notRecycled.GetIndex()).ToNotEqual(id.GetIndex());

		ids.FlushDeferredRemovals();
		const Id recycled = ids.Create();
		Expect(recycled.GetIndex()).ToEqual(id.GetIndex());
	});

	It("CanVisitLiveIds", []()
	{
		IdRegistry ids;
		TArray<Id> list{4};
		ids.Create(list);
		ids.RemoveInstant(list[1]);
		ids.Remove(list[3]);
		Expect(ids.Size()).ToEqual(2);

		i32 visited = 0;
		ids.Each([&visited](Id id)
		{
			++visited;
		});
		Expect(visited).ToEqual(2);
	});

	It("CanParseFormattedIds", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		const String text = ToString(id);

		Expect(IdFromString(text, &ctx)).ToEqual(id);
		// Without a context the index alone can't resolve a version.
		Expect(IdFromString(ToString(MakeId(id.GetIndex(), 0)), nullptr)).ToEqual(NoId);
	});

	It("CanResolveIndexOnlyWithContext", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		const String indexOnly = ToString(MakeId(id.GetIndex(), 0));

		Expect(IdFromString(indexOnly, &ctx)).ToEqual(id);
	});

	It("CannotParseInvalidIds", []()
	{
		IdContext ctx;
		AddId(ctx);

		Expect(IdFromString("NoId", &ctx)).ToEqual(NoId);
		Expect(IdFromString("", &ctx)).ToEqual(NoId);
		Expect(IdFromString("garbage", &ctx)).ToEqual(NoId);
		Expect(IdFromString("1:", nullptr)).ToEqual(NoId);
		Expect(IdFromString(":2", nullptr)).ToEqual(NoId);
	});

	It("FormatsAndRoundtripsIdToString", []()
	{
		const Id id = MakeId(5, 3);
		Expect(ToString(id) == String{"5:3"}).ToBeTrue();
		Expect(ToString(MakeId(5, 0)) == String{"5"}).ToBeTrue();
		Expect(ToString(NoId) == String{"NoId"}).ToBeTrue();
	});
});
