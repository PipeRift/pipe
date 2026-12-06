// Copyright 2015-2026 Piperift. All Rights Reserved.


#include <PipeECS.h>
#include <PipeTest.h>


using namespace p;


namespace
{
	IdContext ctx;
	Id root;
	Id child1;
	Id child2;
	Id child3;
	Id grandchild;
}    // namespace


P_SPEC("ECS.Hierarchy", []()
{
	BeforeEach([]()
	{
		ctx        = {};
		root       = AddId(ctx);
		child1     = AddId(ctx);
		child2     = AddId(ctx);
		child3     = AddId(ctx);
		grandchild = AddId(ctx);
	});

	It("CanAttachChild", []()
	{
		AttachId({ctx}, root, child1);

		Expect(ctx.Has<CParent>(root)).ToBeTrue();
		Expect(ctx.Has<CChild>(child1)).ToBeTrue();
		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(1);
		Expect(ctx.Get<CParent>(root).children[0]).ToEqual(child1);
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(root);
	});

	It("CanAttachManyChildren", []()
	{
		AttachId({ctx}, root, {child1, child2, child3});

		Expect(ctx.Has<CParent>(root)).ToBeTrue();
		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(3);
		Expect(ctx.Get<CParent>(root).children[0]).ToEqual(child1);
		Expect(ctx.Get<CParent>(root).children[1]).ToEqual(child2);
		Expect(ctx.Get<CParent>(root).children[2]).ToEqual(child3);
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(root);
		Expect(ctx.Get<CChild>(child2).parent).ToEqual(root);
		Expect(ctx.Get<CChild>(child3).parent).ToEqual(root);
	});

	It("AttachTwiceDoesNotDuplicate", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, root, child1);

		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(1);
		Expect(ctx.Get<CParent>(root).children[0]).ToEqual(child1);
	});

	It("CanInsertAfterSibling", []()
	{
		AttachId({ctx}, root, {child1, child3});
		AttachIdAfter({ctx}, root, child2, child1);

		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(3);
		Expect(ctx.Get<CParent>(root).children.FindIndex(child2)).ToEqual(1);
		Expect(ctx.Get<CChild>(child2).parent).ToEqual(root);
	});

	It("AppendsWhenSiblingIsMissing", []()
	{
		AttachId({ctx}, root, {child1, child2});
		// prevChild is not part of the parent list: append instead of inserting at 0.
		AttachIdAfter({ctx}, root, child3, grandchild);

		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(3);
		Expect(ctx.Get<CParent>(root).children[0]).ToEqual(child1);
		Expect(ctx.Get<CParent>(root).children[2]).ToEqual(child3);
	});

	It("CanTransferChildren", []()
	{
		const Id newRoot = AddId(ctx);
		AttachId({ctx}, root, {child1, child2});

		TransferIdChildren({ctx}, {child1, child2}, newRoot);

		Expect(ctx.Get<CParent>(root).children.IsEmpty()).ToBeTrue();
		Expect(ctx.Has<CParent>(newRoot)).ToBeTrue();
		Expect(ctx.Get<CParent>(newRoot).children.Size()).ToEqual(2);
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(newRoot);
		Expect(ctx.Get<CChild>(child2).parent).ToEqual(newRoot);
	});

	It("CanDetachKeepingComponents", []()
	{
		AttachId({ctx}, root, {child1, child2});

		DetachIdParent({ctx}, child1, true);

		Expect(ctx.Has<CChild>(child1)).ToBeTrue();
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(NoId);
		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(1);
		Expect(ctx.Get<CParent>(root).children.Contains(child1)).ToBeFalse();
	});

	It("CanDetachRemovingComponents", []()
	{
		AttachId({ctx}, root, {child1, child2});

		DetachIdParent({ctx}, child1, false);

		Expect(ctx.Has<CChild>(child1)).ToBeFalse();
		Expect(ctx.Get<CParent>(root).children.Contains(child1)).ToBeFalse();
	});

	It("RemovesEmptyParentWhenDetachingAll", []()
	{
		AttachId({ctx}, root, {child1, child2});

		DetachIdParent({ctx}, {child1, child2}, false);

		Expect(ctx.Has<CChild>(child1)).ToBeFalse();
		Expect(ctx.Has<CChild>(child2)).ToBeFalse();
		Expect(ctx.Has<CParent>(root)).ToBeFalse();
	});

	It("DetachingUnknownChildIsNoOp", []()
	{
		AttachId({ctx}, root, child1);

		DetachIdParent({ctx}, child2, true);

		Expect(ctx.Get<CParent>(root).children.Size()).ToEqual(1);
		Expect(ctx.Has<CChild>(child2)).ToBeFalse();
	});

	It("CanDetachAllKeepingComponents", []()
	{
		AttachId({ctx}, root, {child1, child2});

		DetachIdChildren({ctx}, root, true);

		Expect(ctx.Has<CChild>(child1)).ToBeTrue();
		Expect(ctx.Has<CChild>(child2)).ToBeTrue();
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(NoId);
		Expect(ctx.Get<CChild>(child2).parent).ToEqual(NoId);
		Expect(ctx.Get<CParent>(root).children.IsEmpty()).ToBeTrue();
	});

	It("CanDetachAllRemovingComponents", []()
	{
		AttachId({ctx}, root, {child1, child2});

		DetachIdChildren({ctx}, root, false);

		Expect(ctx.Has<CChild>(child1)).ToBeFalse();
		Expect(ctx.Has<CChild>(child2)).ToBeFalse();
		Expect(ctx.Has<CParent>(root)).ToBeFalse();
	});

	It("DetachingChildrenOfMissingParentIsNoOp", []()
	{
		DetachIdChildren({ctx}, child1, false);

		Expect(ctx.Has<CParent>(child1)).ToBeFalse();
		Expect(ctx.Has<CChild>(child2)).ToBeFalse();
	});

	It("CanGetChildren", []()
	{
		AttachId({ctx}, root, {child1, child2});
		AttachId({ctx}, child1, grandchild);

		const auto* children = GetIdChildren({ctx}, root);
		Expect(children).ToNotEqual(nullptr);
		Expect(children->Size()).ToEqual(2);
		Expect(children->Contains(child1)).ToBeTrue();
		Expect(children->Contains(child2)).ToBeTrue();
	});

	It("CanGetChildrenOfManyParents", []()
	{
		AttachId({ctx}, root, {child1, child2});
		AttachId({ctx}, child1, grandchild);

		TArray<Id> children;
		GetIdChildren({ctx}, {root, child1}, children);

		Expect(children.Size()).ToEqual(3);
		Expect(children.Contains(grandchild)).ToBeTrue();
	});

	It("GetChildrenReturnsNullWithoutParent", []()
	{
		AttachId({ctx}, root, {child1, child2});

		Expect(GetIdChildren({ctx}, child2)).ToEqual(nullptr);
	});

	It("CanGetAllDescendants", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> children;
		GetAllIdChildren({ctx}, root, children);

		Expect(children.Size()).ToEqual(2);
		Expect(children.Contains(child1)).ToBeTrue();
		Expect(children.Contains(grandchild)).ToBeTrue();
	});

	It("RespectsDepthLimit", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> immediate;
		GetAllIdChildren({ctx}, root, immediate, 1);
		Expect(immediate.Size()).ToEqual(1);
		Expect(immediate.Contains(child1)).ToBeTrue();
		Expect(immediate.Contains(grandchild)).ToBeFalse();

		TArray<Id> none;
		GetAllIdChildren({ctx}, root, none, 0);
		Expect(none.IsEmpty()).ToBeTrue();
	});

	It("CanGetEmptyDescendants", []()
	{
		TArray<Id> children;
		GetAllIdChildren({ctx}, TView<const Id>{}, children);
		Expect(children.IsEmpty()).ToBeTrue();

		GetAllIdChildren({ctx}, child2, children);
		Expect(children.IsEmpty()).ToBeTrue();
	});

	It("CanGetDescendantsByDepth", []()
	{
		const Id level1 = child1;
		const Id level2 = grandchild;
		const Id level3 = AddId(ctx);
		AttachId({ctx}, root, level1);
		AttachId({ctx}, level1, level2);
		AttachId({ctx}, level2, level3);

		TArray<Id> depth2;
		GetAllIdChildren({ctx}, root, depth2, 2);
		Expect(depth2.Size()).ToEqual(2);
		Expect(depth2.Contains(level1)).ToBeTrue();
		Expect(depth2.Contains(level2)).ToBeTrue();

		TArray<Id> depth3;
		GetAllIdChildren({ctx}, root, depth3, 3);
		Expect(depth3.Size()).ToEqual(3);
		Expect(depth3.Contains(level3)).ToBeTrue();

		TArray<Id> whole;
		GetAllIdChildren({ctx}, root, whole, -1);
		Expect(whole.Size()).ToEqual(3);
	});

	It("CanGetDescendantsOfWideTree", []()
	{
		TArray<Id> children;
		TArray<Id> grandchildren;
		for (i32 i = 0; i < 8; ++i)
		{
			const Id child = AddId(ctx);
			children.Add(child);

			TArray<Id> own;
			for (i32 j = 0; j < 8; ++j)
			{
				own.Add(AddId(ctx));
			}
			grandchildren.Append(own);
			AttachId({ctx}, child, own);
		}
		AttachId({ctx}, root, children);

		TArray<Id> all;
		GetAllIdChildren({ctx}, root, all, -1);
		Expect(all.Size()).ToEqual(72);
		for (Id child : children)
		{
			Expect(all.Contains(child)).ToBeTrue();
		}
		for (Id grandchildId : grandchildren)
		{
			Expect(all.Contains(grandchildId)).ToBeTrue();
		}

		TArray<Id> direct;
		GetAllIdChildren({ctx}, root, direct, 1);
		Expect(direct.Size()).ToEqual(8);
		for (Id id : direct)
		{
			Expect(children.Contains(id)).ToBeTrue();
		}
	});

	It("CanGetParent", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		Expect(GetIdParent({ctx}, child1)).ToEqual(root);
		Expect(GetIdParent({ctx}, grandchild)).ToEqual(child1);
	});

	It("CanGetUniqueParents", []()
	{
		AttachId({ctx}, root, {child1, child2});

		TArray<Id> parents;
		GetIdParent({ctx}, {child1, child2}, parents);
		Expect(parents.Size()).ToEqual(1);
		Expect(parents[0]).ToEqual(root);
	});

	It("GetParentReturnsNoIdForRoots", []()
	{
		AttachId({ctx}, root, child1);

		Expect(GetIdParent({ctx}, root)).ToEqual(NoId);
		Expect(GetIdParent({ctx}, NoId)).ToEqual(NoId);

		TArray<Id> parents;
		GetIdParent({ctx}, {root, child2}, parents);
		Expect(parents.IsEmpty()).ToBeTrue();
	});

	It("CanGetAncestry", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> parents;
		GetAllIdParents({ctx}, grandchild, parents);
		Expect(parents.Size()).ToEqual(2);
		Expect(parents[0]).ToEqual(child1);
		Expect(parents[1]).ToEqual(root);
	});

	It("GetAncestryOfRootIsEmpty", []()
	{
		AttachId({ctx}, root, child1);

		TArray<Id> parents;
		GetAllIdParents({ctx}, {root, child2}, parents);
		Expect(parents.IsEmpty()).ToBeTrue();
	});

	It("CanFindAncestor", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		Expect(FindIdParent({ctx}, grandchild, [&](Id id)
		{
			return id == root;
		})).ToEqual(root);

		Expect(FindIdParent({ctx}, grandchild, [&](Id id)
		{
			return id == child1;
		})).ToEqual(child1);
	});

	It("FindAncestorReturnsNoIdWhenMissing", []()
	{
		AttachId({ctx}, root, child1);

		Expect(IsNone(FindIdParent({ctx}, child1, [](Id)
		{
			return false;
		}))).ToBeTrue();

		Expect(IsNone(FindIdParent({ctx}, child2, [&](Id id)
		{
			return id == root;
		}))).ToBeTrue();
	});

	It("FindAncestorsReturnsNearestMatch", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> parents;
		FindIdParents({ctx}, grandchild, parents, [&](Id id)
		{
			return id == root || id == child1;
		});
		Expect(parents.Size()).ToEqual(1);
		Expect(parents[0]).ToEqual(child1);

		FindIdParents({ctx}, grandchild, parents, [&](Id id)
		{
			return id == root;
		});
		Expect(parents.Size()).ToEqual(1);
		Expect(parents[0]).ToEqual(root);
	});

	It("FindAncestorsWithNoMatchIsEmpty", []()
	{
		AttachId({ctx}, root, child1);

		TArray<Id> parents;
		FindIdParents({ctx}, child1, parents, [](Id)
		{
			return false;
		});
		Expect(parents.IsEmpty()).ToBeTrue();

		FindIdParents({ctx}, child2, parents, [](Id)
		{
			return true;
		});
		Expect(parents.IsEmpty()).ToBeTrue();
	});

	It("GetRootsWithoutHierarchyIsEmpty", []()
	{
		TArray<Id> roots;
		GetIdRoots({ctx}, roots);
		Expect(roots.IsEmpty()).ToBeTrue();
	});

	It("CanGetRoots", []()
	{
		AttachId({ctx}, root, {child1, child2});

		TArray<Id> roots;
		GetIdRoots({ctx}, roots);
		Expect(roots.Size()).ToEqual(1);
		Expect(roots[0]).ToEqual(root);
	});

	It("CanGetMultipleRoots", []()
	{
		const Id root2 = AddId(ctx);
		AttachId({ctx}, root, {child1, child2});
		AttachId({ctx}, root2, child3);

		TArray<Id> roots;
		GetIdRoots({ctx}, roots);
		Expect(roots.Size()).ToEqual(2);
		Expect(roots.Contains(root)).ToBeTrue();
		Expect(roots.Contains(root2)).ToBeTrue();
	});

	It("RootsExcludeEntitiesWithParents", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> roots;
		GetIdRoots({ctx}, roots);
		Expect(roots.Size()).ToEqual(1);
		Expect(roots.Contains(root)).ToBeTrue();
		Expect(roots.Contains(child1)).ToBeFalse();
		Expect(roots.Contains(grandchild)).ToBeFalse();
	});

	It("CanGetRootFromLeaf", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> roots;
		GetIdParentRoots({ctx}, grandchild, roots, false);
		Expect(roots.Size()).ToEqual(1);
		Expect(roots[0]).ToEqual(root);
	});

	It("CanGetRootsFromLeavesOfDifferentTrees", []()
	{
		const Id root2    = AddId(ctx);
		const Id childOf2 = AddId(ctx);
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);
		AttachId({ctx}, root2, childOf2);

		TArray<Id> roots;
		GetIdParentRoots({ctx}, {grandchild, childOf2}, roots, false);
		Expect(roots.Size()).ToEqual(2);
		Expect(roots.Contains(root)).ToBeTrue();
		Expect(roots.Contains(root2)).ToBeTrue();
	});

	It("CanConsiderInputAsRoots", []()
	{
		AttachId({ctx}, root, child1);
		AttachId({ctx}, child1, grandchild);

		TArray<Id> roots;
		GetIdParentRoots({ctx}, {root, grandchild}, roots, true);
		Expect(roots.Size()).ToEqual(1);
		Expect(roots.Contains(root)).ToBeTrue();
	});

	It("GetParentRootsOfEmptyInputIsEmpty", []()
	{
		TArray<Id> roots;
		GetIdParentRoots({ctx}, TView<const Id>{}, roots, false);
		Expect(roots.IsEmpty()).ToBeTrue();
	});

	It("GetParentRootsWithoutParentsIsEmpty", []()
	{
		AttachId({ctx}, root, child1);

		TArray<Id> roots;
		GetIdParentRoots({ctx}, {root, child2}, roots, false);
		Expect(roots.IsEmpty()).ToBeTrue();
	});

	It("FixReturnsFalseForValidLinks", []()
	{
		AttachId({ctx}, root, child1);
		Expect(FixParentIdLinks({ctx}, root)).ToBeFalse();
		Expect(ValidateParentIdLinks({ctx}, root)).ToBeTrue();
	});

	It("FixRepairsMismatchedParent", []()
	{
		AttachId({ctx}, root, child1);
		ctx.Get<CChild>(child1).parent = NoId;

		Expect(ValidateParentIdLinks({ctx}, root)).ToBeFalse();
		Expect(FixParentIdLinks({ctx}, root)).ToBeTrue();
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(root);
		Expect(ValidateParentIdLinks({ctx}, root)).ToBeTrue();
	});

	It("FixAddsMissingChildComponent", []()
	{
		AttachId({ctx}, root, child1);
		ctx.Remove<CChild>(child1);
		Expect(ctx.Has<CChild>(child1)).ToBeFalse();

		Expect(ValidateParentIdLinks({ctx}, root)).ToBeFalse();
		Expect(FixParentIdLinks({ctx}, root)).ToBeTrue();
		Expect(ctx.Has<CChild>(child1)).ToBeTrue();
		Expect(ctx.Get<CChild>(child1).parent).ToEqual(root);
	});

	It("ValidateIgnoresMissingParents", []()
	{
		Expect(FixParentIdLinks({ctx}, child2)).ToBeFalse();
		Expect(ValidateParentIdLinks({ctx}, child2)).ToBeTrue();
	});
});
