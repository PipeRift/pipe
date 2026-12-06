// Copyright 2015-2026 Piperift. All Rights Reserved.

#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


namespace
{
	struct FStatic
	{
		i32 i = 0;
	};

	struct FStaticTwo
	{
		i32 i = 0;
	};

	struct FStaticThree
	{
		i32 i = 0;
	};
}    // namespace


P_SPEC("ECS.Statics", []()
{
	It("CanSet", []()
	{
		IdContext ctx;
		Expect(ctx.HasStatic<FStatic>()).ToBeFalse();
		Expect(ctx.TryGetStatic<FStatic>()).ToEqual(nullptr);

		FStatic& value = ctx.SetStatic<FStatic>({4});
		Expect(value.i).ToEqual(4);
		Expect(ctx.HasStatic<FStatic>()).ToBeTrue();
		Expect(ctx.HasStatic<FStaticTwo>()).ToBeFalse();
		Expect(ctx.TryGetStatic<FStatic>()).ToNotEqual(nullptr);
	});

	It("CanSetDefault", []()
	{
		IdContext ctx;
		ctx.SetStatic<FStatic>();

		Expect(ctx.HasStatic<FStatic>()).ToBeTrue();
		Expect(ctx.GetStatic<FStatic>().i).ToEqual(0);
	});

	It("CanSetMultiple", []()
	{
		IdContext ctx;
		Expect(ctx.HasStatic<FStatic>()).ToBeFalse();
		Expect(ctx.HasStatic<FStaticTwo>()).ToBeFalse();

		FStatic& first   = ctx.SetStatic<FStatic>({4});
		FStaticTwo& second = ctx.SetStatic<FStaticTwo>({2});

		Expect(first.i).ToEqual(4);
		Expect(second.i).ToEqual(2);
		Expect(ctx.HasStatic<FStatic>()).ToBeTrue();
		Expect(ctx.HasStatic<FStaticTwo>()).ToBeTrue();
	});

	It("CanReplace", []()
	{
		IdContext ctx;
		ctx.SetStatic<FStatic>({4});
		ctx.SetStatic<FStatic>({2});

		Expect(ctx.GetStatic<FStatic>().i).ToEqual(2);
		Expect(ctx.HasStatic<FStatic>()).ToBeTrue();
	});

	It("CanGetOrSet", []()
	{
		IdContext ctx;
		Expect(ctx.GetOrSetStatic<FStatic>({4}).i).ToEqual(4);
		// Existing values are kept.
		Expect(ctx.GetOrSetStatic<FStatic>({10}).i).ToEqual(4);
	});

	It("CanGetOrSetDefault", []()
	{
		IdContext ctx;
		Expect(ctx.GetOrSetStatic<FStatic>().i).ToEqual(0);
		Expect(ctx.HasStatic<FStatic>()).ToBeTrue();
	});

	It("CanRemove", []()
	{
		IdContext ctx;
		ctx.SetStatic<FStatic>();
		Expect(ctx.HasStatic<FStatic>()).ToBeTrue();

		Expect(ctx.RemoveStatic<FStatic>()).ToBeTrue();
		Expect(ctx.HasStatic<FStatic>()).ToBeFalse();
		Expect(ctx.RemoveStatic<FStatic>()).ToBeFalse();
	});

	It("CanGet", []()
	{
		IdContext ctx;
		ctx.SetStatic<FStatic>({4});
		ctx.SetStatic<FStaticTwo>({2});
		Expect(ctx.GetStatic<FStatic>().i).ToEqual(4);
		Expect(ctx.GetStatic<FStaticTwo>().i).ToEqual(2);

		ctx.SetStatic<FStaticThree>({14});
		Expect(ctx.GetStatic<FStaticThree>().i).ToEqual(14);

		ctx.RemoveStatic<FStaticThree>();
		Expect(ctx.TryGetStatic<FStaticThree>()).ToEqual(nullptr);
	});

	It("CanMutateThroughGet", []()
	{
		IdContext ctx;
		ctx.SetStatic<FStatic>({4});
		ctx.GetStatic<FStatic>().i = 7;

		Expect(ctx.GetStatic<FStatic>().i).ToEqual(7);
	});

	It("CanReadFromConstContext", []()
	{
		IdContext ctx;
		ctx.SetStatic<FStatic>({4});

		const IdContext& constCtx = ctx;
		Expect(constCtx.HasStatic<FStatic>()).ToBeTrue();
		Expect(constCtx.GetStatic<FStatic>().i).ToEqual(4);
		Expect(constCtx.TryGetStatic<FStaticTwo>()).ToEqual(nullptr);
	});
});
