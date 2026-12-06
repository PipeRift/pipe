// Copyright 2015-2026 Piperift. All Rights Reserved.

#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


namespace
{
	struct FModel
	{
		i32 value = 0;
	};

	struct FTag
	{};
}    // namespace


P_SPEC("ECS.Context", []()
{
	It("CanCreateIds", []()
	{
		IdContext ctx;
		Expect(ctx.Size()).ToEqual(0);

		const Id id = AddId(ctx);
		Expect(IsNone(id)).ToBeFalse();
		Expect(ctx.IsValid(id)).ToBeTrue();
		Expect(ctx.Size()).ToEqual(1);

		TArray<Id> many{4};
		AddId(ctx, many);
		Expect(ctx.Size()).ToEqual(5);
		for (Id other : many)
		{
			Expect(ctx.IsValid(other)).ToBeTrue();
			Expect(other).ToNotEqual(id);
		}
	});

	It("CanRemoveInstant", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.Add<FModel>(id, FModel{3});

		Expect(RmId(ctx, id, RmIdFlags::Instant)).ToBeTrue();
		Expect(ctx.IsValid(id)).ToBeFalse();
		Expect(ctx.WasRemoved(id)).ToBeTrue();
		Expect(ctx.Has<FModel>(id)).ToBeFalse();
		Expect(ctx.Size()).ToEqual(0);
	});

	It("CanRemoveDeferred", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);

		Expect(RmId(ctx, id)).ToBeTrue();
		Expect(ctx.IsValid(id)).ToBeFalse();
		Expect(ctx.Has<CRemoved>(id)).ToBeTrue();
		Expect(ctx.Size()).ToEqual(0);

		Expect(FlushDeferredRemovals(ctx)).ToBeTrue();
		Expect(ctx.Has<CRemoved>(id)).ToBeFalse();
		// Flushing with nothing pending reports false.
		Expect(FlushDeferredRemovals(ctx)).ToBeFalse();
	});

	It("CannotRemoveUnknownId", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		RmId(ctx, id, RmIdFlags::Instant);

		Expect(RmId(ctx, id, RmIdFlags::Instant)).ToBeFalse();
		Expect(ctx.Size()).ToEqual(0);
	});

	It("ReusesIndicesWithNewVersion", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		RmId(ctx, id, RmIdFlags::Instant);

		const Id recycled = AddId(ctx);
		Expect(recycled.GetIndex()).ToEqual(id.GetIndex());
		Expect(recycled.GetVersion()).ToBeGreater(id.GetVersion());
		Expect(ctx.IsValid(recycled)).ToBeTrue();
		Expect(ctx.IsValid(id)).ToBeFalse();
	});

	It("CanEachLiveEntities", []()
	{
		IdContext ctx;
		TArray<Id> ids{4};
		AddId(ctx, ids);
		RmId(ctx, ids[1], RmIdFlags::Instant);
		RmId(ctx, ids[2], RmIdFlags::Instant);

		i32 count = 0;
		ctx.Each([&count](Id id)
		{
			++count;
		});
		Expect(count).ToEqual(2);
	});

	It("CanDetectOrphans", []()
	{
		IdContext ctx;
		const Id withComponent = AddId(ctx);
		const Id withoutComponent = AddId(ctx);
		ctx.Add<FTag>(withComponent);

		Expect(ctx.IsOrphan(withComponent)).ToBeFalse();
		Expect(ctx.IsOrphan(withoutComponent)).ToBeTrue();
	});

	It("CanCopyContext", []()
	{
		IdContext source;
		const Id id = AddId(source);
		source.Add<FModel>(id, FModel{5});

		IdContext copy{source};
		Expect(copy.IsValid(id)).ToBeTrue();
		Expect(copy.Has<FModel>(id)).ToBeTrue();
		Expect(copy.Get<FModel>(id).value).ToEqual(5);

		// Mutating the copy leaves the source untouched.
		copy.Get<FModel>(id).value = 9;
		Expect(source.Get<FModel>(id).value).ToEqual(5);
	});

	It("CanCopyPendingDeferredRemovals", []()
	{
		IdContext source;
		const Id id = AddId(source);
		RmId(source, id);

		IdContext copy{source};
		Expect(copy.IsValid(id)).ToBeFalse();
		Expect(copy.Has<CRemoved>(id)).ToBeTrue();
		FlushDeferredRemovals(copy);
		Expect(copy.Has<CRemoved>(id)).ToBeFalse();
	});

	It("CanMoveContext", []()
	{
		IdContext source;
		const Id id = AddId(source);
		source.Add<FModel>(id, FModel{8});

		IdContext target{Move(source)};
		Expect(source.IsValid(id)).ToBeFalse();
		Expect(target.IsValid(id)).ToBeTrue();
		Expect(target.Get<FModel>(id).value).ToEqual(8);

		// The moved-from context is still usable and independent.
		const Id other = AddId(source);
		Expect(source.IsValid(other)).ToBeTrue();
		Expect(source.Size()).ToEqual(1);
		Expect(target.Size()).ToEqual(1);
	});

	It("CanResetAndClearStatics", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.SetStatic<FModel>({4});
		ctx.Reset();

		Expect(ctx.IsValid(id)).ToBeFalse();
		Expect(ctx.Size()).ToEqual(0);
		Expect(ctx.HasStatic<FModel>()).ToBeFalse();
	});

	It("CanResetKeepingStatics", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		ctx.SetStatic<FModel>({4});
		ctx.Reset(true);

		Expect(ctx.IsValid(id)).ToBeFalse();
		Expect(ctx.HasStatic<FModel>()).ToBeTrue();
		Expect(ctx.GetStatic<FModel>().value).ToEqual(4);
	});

	It("CanCreatePoolsOnDemand", []()
	{
		IdContext ctx;
		Expect(ctx.GetPool<FModel>()).ToEqual(nullptr);
		Expect(ctx.AssurePool<FModel>().Size()).ToEqual(0);
		Expect(ctx.GetPool<FModel>()).ToNotEqual(nullptr);
	});

	It("RemovesChildrenWithEntity", []()
	{
		IdContext ctx;
		const Id root = AddId(ctx);
		const Id child = AddId(ctx);
		const Id grandchild = AddId(ctx);
		AttachId({ctx}, root, child);
		AttachId({ctx}, child, grandchild);

		RmId(ctx, root, RmIdFlags::Instant);
		Expect(ctx.IsValid(root)).ToBeFalse();
		Expect(ctx.IsValid(child)).ToBeFalse();
		Expect(ctx.IsValid(grandchild)).ToBeFalse();
	});

	It("KeepsChildrenWhenRequested", []()
	{
		IdContext ctx;
		const Id root = AddId(ctx);
		const Id child = AddId(ctx);
		AttachId({ctx}, root, child);

		RmId(ctx, root, RmIdFlags::Instant | RmIdFlags::KeepChildren);
		Expect(ctx.IsValid(root)).ToBeFalse();
		Expect(ctx.IsValid(child)).ToBeTrue();
	});

	It("RemovesChildrenDeferred", []()
	{
		IdContext ctx;
		const Id root = AddId(ctx);
		const Id child = AddId(ctx);
		AttachId({ctx}, root, child);

		RmId(ctx, root);
		Expect(ctx.IsValid(root)).ToBeFalse();
		Expect(ctx.IsValid(child)).ToBeFalse();
		Expect(ctx.Has<CRemoved>(child)).ToBeTrue();
		FlushDeferredRemovals(ctx);
		Expect(ctx.Has<CRemoved>(child)).ToBeFalse();
	});
});
