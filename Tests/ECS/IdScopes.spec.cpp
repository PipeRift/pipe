// Copyright 2015-2026 Piperift. All Rights Reserved.

#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


namespace
{
	struct FScopeA
	{};

	struct FScopeB
	{
		bool data = false;
	};

	struct FScopeModified
	{
		P_STRUCT(FScopeModified, TF_ECS_ModifyOnEdit)

		bool data = false;
	};

	struct FScopeStored
	{
		P_STRUCT(FScopeStored, TF_ECS_ModifyAndStoreOnEdit)

		P_PROP(value)
		String value;
	};
}    // namespace


P_SPEC("ECS.IdScopes", []()
{
	It("CanCachePools", []()
	{
		IdContext ctx;
		TIdScope<Writes<FScopeA, FScopeB>> scope{ctx};

		Expect(scope.GetPool<FScopeA>()).ToEqual(ctx.GetPool<FScopeA>());
		Expect(scope.GetPool<const FScopeA>()).ToEqual(ctx.GetPool<FScopeA>());
		Expect(scope.GetPool<const FScopeB>()).ToEqual(ctx.GetPool<FScopeB>());
	});

	It("CanCheckContained", []()
	{
		IdContext ctx;
		ctx.AssurePool<FScopeA>();
		TIdScope<Writes<FScopeA>> writable{ctx};
		TIdScope<FScopeA> readOnly{ctx};

		Expect(writable.Has<FScopeA>(NoId)).ToBeFalse();
		Expect(readOnly.Has<FScopeA>(NoId)).ToBeFalse();

		const Id id = AddId(ctx);
		Expect(writable.Has<FScopeA>(id)).ToBeFalse();
		Expect(readOnly.Has<FScopeA>(id)).ToBeFalse();

		ctx.Add<FScopeA>(id);
		Expect(writable.Has<FScopeA>(id)).ToBeTrue();
		Expect(readOnly.Has<FScopeA>(id)).ToBeTrue();

		TIdScope<FScopeA, FScopeB> multiple{ctx};
		ctx.Add<FScopeB>(id);
		Expect(multiple.Has<FScopeB>(id)).ToBeTrue();
	});

	It("CanInitializeSuperset", []()
	{
		IdContext ctx;
		TPool<FScopeA>& pool = ctx.AssurePool<FScopeA>();

		TIdScope<Writes<FScopeA, FScopeB>> writable{ctx};
		TIdScope<Writes<FScopeA>> writableSuperset{writable};
		Expect(writableSuperset.GetPool<FScopeA>()).ToEqual(&pool);

		TIdScope<FScopeA> readOnlySuperset{writable};
		Expect(readOnlySuperset.GetPool<const FScopeA>()).ToEqual(&pool);
	});

	It("CanGetOrAdd", []()
	{
		IdContext ctx;
		const Id id    = AddId(ctx);
		const Id other = AddId(ctx);
		TIdScope<Writes<FScopeB>> scope{ctx};

		Expect(scope.TryGet<const FScopeB>(id)).ToEqual(nullptr);
		scope.GetOrAdd<FScopeB>(id).data = true;
		Expect(scope.Has<FScopeB>(id)).ToBeTrue();

		// Getting an existing component keeps its value.
		Expect(scope.GetOrAdd<FScopeB>(id).data).ToBeTrue();

		// Missing components return null instead of asserting.
		Expect(scope.TryGet<const FScopeB>(other)).ToEqual(nullptr);
	});

	It("CanMarkModified", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		TIdScope<Writes<CMdfd<FScopeModified>>> scope{ctx};

		Expect(scope.Has<CMdfd<FScopeModified>>(id)).ToBeFalse();
		scope.Modify<FScopeModified>(id);
		Expect(scope.Has<CMdfd<FScopeModified>>(id)).ToBeTrue();
		Expect(scope.IsModified<FScopeModified>(id)).ToBeTrue();

		scope.Remove<CMdfd<FScopeModified>>(id);
		Expect(scope.Has<CMdfd<FScopeModified>>(id)).ToBeFalse();
		Expect(scope.IsModified<FScopeModified>(id)).ToBeFalse();

		scope.Modify<FScopeModified>(id);
		Expect(scope.Has<CMdfd<FScopeModified>>(id)).ToBeTrue();
		Expect(scope.IsModified<FScopeModified>(id)).ToBeTrue();
	});

	It("StoresLastValueWhenModified", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		TIdScope<Writes<FScopeStored>, CMdfd<FScopeStored>> scope{ctx};
		scope.Add<FScopeStored>(id, FScopeStored{String{"hello"}});

		// Simulate the dirty pool having been flushed, so the next get is the
		// first one to store the last value.
		scope.ClearPool<CMdfd<FScopeStored>>();

		// Reading it marks it modified without consuming the live value.
		Expect(scope.Get<FScopeStored>(id).value == String{"hello"}).ToBeTrue();
		Expect(scope.IsModified<FScopeStored>(id)).ToBeTrue();
		Expect(scope.Get<CMdfd<FScopeStored>>(id).Last.value == String{"hello"}).ToBeTrue();

		// Removing it stores its value, since it is gone right after.
		scope.ClearPool<CMdfd<FScopeStored>>();
		scope.Remove<FScopeStored>(id);
		Expect(scope.Has<FScopeStored>(id)).ToBeFalse();
		Expect(scope.Get<CMdfd<FScopeStored>>(id).Last.value == String{"hello"}).ToBeTrue();
	});

	It("CanAutoMarkModified", []()
	{
		IdContext ctx;
		const Id id = AddId(ctx);
		using FMyScope = TIdScope<Writes<FScopeModified, FScopeB>, CMdfd<FScopeB>>;
		FMyScope scope{ctx};

		Expect(FMyScope::WDependencies::Contains<CMdfd<FScopeModified>>()).ToBeTrue();
		Expect(FMyScope::WDependencies::Contains<CMdfd<FScopeB>>()).ToBeFalse();
		Expect(FMyScope::RWDependencies::Contains<CMdfd<FScopeModified>>()).ToBeTrue();
		Expect(FMyScope::RWDependencies::Contains<CMdfd<FScopeB>>()).ToBeTrue();

		scope.Add<FScopeModified>(id);    // B is auto modified
		Expect(scope.IsModified<FScopeModified>(id)).ToBeTrue();
		scope.Add<FScopeB>(id);    // B is not auto modified
		Expect(scope.IsModified<FScopeB>(id)).ToBeFalse();

		scope.ClearPool<CMdfd<FScopeModified>>();
		Expect(scope.IsModified<FScopeModified>(id)).ToBeFalse();

		scope.Has<FScopeModified>(id);    // Has never marks modified
		Expect(scope.IsModified<FScopeModified>(id)).ToBeFalse();

		scope.Get<const FScopeModified>(id);
		Expect(scope.IsModified<FScopeModified>(id)).ToBeFalse();
		scope.Get<FScopeModified>(id);
		Expect(scope.IsModified<FScopeModified>(id)).ToBeTrue();

		scope.Add<FScopeB>(id);    // B is not auto modified
		Expect(scope.IsModified<FScopeB>(id)).ToBeFalse();

		scope.ClearPool<CMdfd<FScopeModified>>();

		scope.Remove<FScopeModified>(id);
		Expect(scope.Has<FScopeModified>(id)).ToBeFalse();
		Expect(scope.IsModified<FScopeModified>(id)).ToBeTrue();

		scope.Remove<FScopeB>(id);    // B is not auto modified
		Expect(scope.Has<FScopeB>(id)).ToBeFalse();
		Expect(scope.IsModified<FScopeB>(id)).ToBeFalse();
	});
});
