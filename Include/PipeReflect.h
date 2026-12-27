// Copyright 2015-2026 Piperift. All Rights Reserved.

#pragma once

#include "Pipe/Core/EnumFlags.h"
#include "Pipe/Core/Guid.h"
#include "Pipe/Core/Macros.h"
#include "Pipe/Core/StringView.h"
#include "Pipe/Core/Tag.h"
#include "Pipe/Extern/magic_enum.hpp"
#include "Pipe/Files/STDFileSystem.h"
#include "PipeColor.h"
#include "PipeMath.h"
#include "PipeSerialize.h"
#include "PipeStrings.h"
#include "PipeType.h"


#ifndef P_AUTOREGISTER_ENABLED
	#define P_AUTOREGISTER_ENABLED 1
#endif


namespace p
{
	class Object;
	class BaseObject;

#pragma region Traits
	template<typename T>
	consteval bool HasSuper()
	{
		return requires { typename T::Super; };
	}

	template<typename T>
	concept HasStaticFlags = requires { T::staticFlags; };

	template<u32 N>
	struct MetaCounter : MetaCounter<N - 1>
	{
		static constexpr u32 value = N;
	};
	template<>
	struct MetaCounter<0>
	{
		static constexpr u32 value = 0;
	};
#pragma endregion Traits


#pragma region Enums
	template<typename T>
	constexpr sizet GetEnumSize()
	{
		return magic_enum::enum_count<T>();
	}

	template<typename T>
	constexpr std::optional<T> GetEnumValue(StringView str)
	{
		return magic_enum::enum_cast<T>(str);
	}

	template<typename T>
	constexpr auto GetEnumValues()
	{
		return magic_enum::enum_values<T>();
	}

	template<typename T>
	constexpr StringView GetEnumName(T value)
	{
		return magic_enum::enum_name(value);
	}

	template<typename T>
	constexpr auto GetEnumNames()
	{
		return magic_enum::enum_names<T>();
	}

	template<typename T>
	constexpr void GetEnumFlagName(T value, String& outName)
	{
		bool hasAny = false;
		for (auto v : GetEnumValues<T>())
		{
			if (static_cast<UnderlyingType<T>>(v) != 0 && HasFlag(value, v))
			{
				outName.append(GetEnumName(v));
				outName.append(" | ");
				hasAny = true;
			}
		}
		if (hasAny)
		{
			outName.resize(outName.size() - 3);
		}
	}
#pragma endregion Enums

#pragma region Serialization
	template<typename T>
	consteval bool HasReadProperties()
	{
		return requires(T v, p::Reader reader) { v.ReadProperties(reader); };
	}
	template<typename T>
	consteval bool HasWriteProperties()
	{
		return requires(const T v, p::Writer writer) { v.WriteProperties(writer); };
	}

	P_API void Read(Reader& r, TypeId& val);
	P_API void Write(Writer& w, TypeId val);

	template<typename T>
	void Read(Reader& ct, T& value) requires(
	    HasReadProperties<T>() && !TFlags<T>::HasMemberSerialize && !TFlags<T>::HasSingleSerialize)
	{
		ct.BeginObject();
		value.ReadProperties(ct);
	}

	template<typename T>
	void Write(Writer& ct, const T& value) requires(
	    HasWriteProperties<T>() && !TFlags<T>::HasMemberSerialize && !TFlags<T>::HasSingleSerialize)
	{
		ct.BeginObject();
		value.WriteProperties(ct);
	}

	template<typename T>
	consteval bool HasFlagEnumTag()
	{
		using D = std::remove_cv_t<T>;
		return requires(D* ptr) { PipeFlagEnumTag(ptr); };
	}

	template<typename T>
	void Read(Reader& r, T& val) requires(IsEnum<T>)
	{
		if constexpr (HasFlagEnumTag<T>())
		{
			using U = UnderlyingType<std::remove_cv_t<T>>;
			U raw = static_cast<U>(val);
			r.Serialize(raw);
			val = static_cast<T>(raw);
		}
		else if constexpr (GetEnumSize<T>() > 0)
		{
			StringView typeStr;
			r.Serialize(typeStr);
			if (std::optional<T> value = GetEnumValue<T>(typeStr))
			{
				val = value.value();
			}
		}
	}
	template<typename T>
	void Write(Writer& w, T& val) requires IsEnum<T>
	{
		if constexpr (HasFlagEnumTag<T>())
		{
			using U = UnderlyingType<std::remove_cv_t<T>>;
			w.Serialize(static_cast<U>(val));
		}
		else if constexpr (GetEnumSize<T>() > 0)
		{
			// Might not be necessary to cache string since enum name is static
			w.PushAddFlags(FF_W_CacheStringValues);
			w.Serialize(GetEnumName(val));
			w.PopFlags();
		}
	}
#pragma endregion Serialization


#pragma region Flags
	using TypeFlags = u64;
	enum TypeFlags_
	{
		TF_None = 0,    // -> No flags

		TF_Native    = 1 << 0,
		TF_Enum      = 1 << 1,
		TF_Struct    = 1 << 2,
		TF_Object    = 1 << 3,
		TF_Container = 1 << 4,

		TF_NotSerialized = 1 << 5,    // -> This type ignores serialization
		TF_Abstract      = 1 << 6,    // -> Reflection cant create instances on this type
		TF_NoDefault     = 1 << 7,    // -> Dont create a default-constructed value (e.g. arenas)

		// -> In ECS, should this type's last value be stored in the CMdfd component before being
		// removed?
		TF_ECS_StoreLastModified = 1 << 16,
		// -> In ECS, should this type be marked modified automatically on add?
		TF_ECS_ModifyOnAdd = 1 << 17,
		// -> In ECS, should this type be marked modified automatically on get?
		TF_ECS_ModifyOnGet = 1 << 18,
		// -> In ECS, should this type be marked modified automatically on remove?
		TF_ECS_ModifyOnRm = 1 << 19,
		// -> In ECS, should this type be marked modified automatically on add, get or remove?
		TF_ECS_ModifyOnEdit = TF_ECS_ModifyOnAdd | TF_ECS_ModifyOnGet | TF_ECS_ModifyOnRm,
		// -> In ECS, syntax sugar for flags TF_ECS_StoreLastModified and TF_ECS_ModifyOnEdit
		TF_ECS_ModifyAndStoreOnEdit = TF_ECS_StoreLastModified | TF_ECS_ModifyOnEdit,

		// Any other flags up to 64 bytes are available to the user
	};
	P_DEFINE_FLAG_OPERATORS(TypeFlags_)

	template<typename T>
	concept HasTypeDefault =
	    !IsPointer<T> && !std::is_abstract_v<T> && std::is_default_constructible_v<T>
	    && requires { requires !HasStaticFlags<T> || (T::staticFlags & TF_NoDefault) == TF_None; };

	using PropertyFlags = u64;
	enum PropertyFlags_
	{
		PF_None          = 0,
		PF_NotSerialized = 1 << 0,
		PF_View          = 1 << 1,
		PF_Edit          = 1 << 2 | PF_View,

		// Internal use only
		PF_Array   = 1 << 3,    // Assigned automatically when a property is an array
		PF_Pointer = 1 << 4     // Assigned automatically when a property is a pointer
	};
	P_DEFINE_FLAG_OPERATORS(PropertyFlags_)

	struct Metadata
	{
		p::StringView category;
		p::StringView hint;
	};

	struct PropertyArgs
	{
		PropertyFlags flags = PF_None;
		Metadata metadata;

		constexpr PropertyArgs(PropertyFlags value = PF_None, Metadata meta = {})
		    : flags{value}, metadata{meta}
		{}
		constexpr PropertyArgs(Metadata meta, PropertyFlags value = PF_None)
		    : flags{value}, metadata{meta}
		{}
	};

	struct TypeArgs
	{
		TypeFlags flags = TF_None;
		Metadata metadata;

		constexpr TypeArgs(TypeFlags value = TF_None, Metadata meta = {})
		    : flags{value}, metadata{meta}
		{}
		constexpr TypeArgs(Metadata meta, TypeFlags value = TF_None) : flags{value}, metadata{meta}
		{}
	};

	// Functions used to surround macro flag values making them template safe
	constexpr TypeFlags InitTypeFlags()
	{
		return TF_None;
	}
	constexpr TypeFlags InitTypeFlags(TypeFlags flags)
	{
		return flags;
	}
#pragma endregion Flags


#pragma region Runtime
	struct P_API TypeProperty
	{
		using AccessFunc = void*(void*);

		TypeId typeId;
		u64 flags          = 0;
		AccessFunc* access = nullptr;
		Tag name;
		Metadata meta;

		bool HasFlag(PropertyFlags flag) const;
		bool HasAllFlags(PropertyFlags inFlags) const;
		bool HasAnyFlags(PropertyFlags inFlags) const;
	};


	struct P_API TypeOps
	{
		using ReadFunc  = void(Reader&, void*);
		using WriteFunc = void(Writer&, void*);
		using EqualFunc = bool(const void*, const void*);
		using CopyFunc  = void(void*, const void*);

		ReadFunc* read   = nullptr;
		WriteFunc* write = nullptr;
		EqualFunc* equal = nullptr;
		CopyFunc* copy   = nullptr;
	};

	struct P_API EnumTypeOps : public TypeOps
	{
		u32 valueSize = 0;
		TArray<u8> values;
		TArray<Tag> names;


		void SetValueFromIndex(void* data, i32 index) const;
		void SetValue(void* data, Tag valueName) const;
		template<Integral T>
		void SetValue(void* data, T value) const
		{
			P_Check(sizeof(T) == valueSize);
			CopyMem(data, &value, valueSize);
		}

		const void* GetValuePtrByIndex(i32 index) const;
		template<Integral T>
		const T& GetValueByIndex(i32 index) const
		{
			return *reinterpret_cast<T*>(GetValuePtrByIndex(index));
		}
		Tag GetNameByIndex(i32 index) const;

		i32 Size() const;
	};

	struct P_API ObjectTypeOps : public TypeOps
	{
		using NewFunc = BaseObject*(Arena& arena);

		NewFunc* onNew = nullptr;
	};

	struct P_API ContainerTypeOps : public TypeOps
	{
		using GetDataFunc    = void*(void*);
		using GetSizeFunc    = i32(void*);
		using GetItemFunc    = void*(void*, i32);
		using AddItemFunc    = void(void*, void*);
		using RemoveItemFunc = void(void*, i32);
		using ClearFunc      = void(void*);

		TypeId itemType            = TypeId::None();
		GetDataFunc* getData       = nullptr;
		GetSizeFunc* getSize       = nullptr;
		GetItemFunc* getItem       = nullptr;
		AddItemFunc* addItem       = nullptr;
		RemoveItemFunc* removeItem = nullptr;
		ClearFunc* clear           = nullptr;


		void* GetData(void* container) const;
		i32 GetSize(void* container) const;
		void* GetItem(void* container, i32 index) const;
		void AddItem(void* container, void* item) const;
		void RemoveItem(void* container, i32 index) const;
		void Clear(void* container) const;
	};

	struct TypeRegistry;
	namespace details
	{
		P_API i32 GetTypeIndex(const TypeRegistry& registry, TypeId id);
		P_API bool HasTypeFlags(const TypeRegistry& registry, i32 index, TypeFlags flags);
		P_API bool HasAnyTypeFlags(const TypeRegistry& registry, i32 index, TypeFlags flags);
	}    // namespace details

	P_API bool InitializeReflect();
	P_API bool ShutdownReflect();
	P_API void OnReflectInit(void (*callback)());

	P_API TView<TypeId> GetRegisteredTypeIds();
	P_API bool IsTypeRegistered(TypeId id);
	P_API TypeId GetTypeParent(TypeId id);
	P_API bool IsTypeParentOf(TypeId parentId, TypeId childId);
	P_API sizet GetTypeSize(TypeId id);
	P_API StringView GetTypeName(TypeId id);
	P_API TypeFlags GetTypeFlags(TypeId id);
	P_API bool HasTypeFlags(TypeId id, TypeFlags flags);
	P_API bool HasAnyTypeFlags(TypeId id, TypeFlags flags);
	template<typename T>
	constexpr bool HasTypeStaticFlags(TypeFlags flags)
	{
		if constexpr (HasStaticFlags<T>)
		{
			return HasAllFlags(T::staticFlags, flags);
		}
		return false;
	}
	template<typename T>
	constexpr bool HasAnyTypeStaticFlags(TypeFlags flags)
	{
		if constexpr (HasStaticFlags<T>)
		{
			return HasAnyFlags(T::staticFlags, flags);
		}
		return false;
	}
	/// @return the properties of this type, excluding those of the parent (if any)
	P_API TView<const TypeProperty> GetOwnTypeProperties(TypeId id);
	/// @return the properties of this type
	P_API TView<const TypeProperty*> GetTypeProperties(TypeId id);
	P_API const TypeOps* GetTypeOps(TypeId id);
	P_API const Metadata* GetTypeMeta(TypeId id);
	P_API const void* GetTypeDefault(TypeId id);
	P_API bool EqualsType(TypeId id, const void* a, const void* b);
	/** Is the value the type's registered default-constructed value? Pointer comparison only. */
	P_API bool IsTypeDefault(TypeId id, const void* data);
	template<typename T>
	inline bool IsTypeDefault(const T& value)
	{
		return IsTypeDefault(GetTypeId<T>(), &value);
	}
	P_API void CopyType(TypeId id, void* dest, const void* source);
	P_API const ObjectTypeOps* GetTypeObjectOps(TypeId id);
	P_API const ContainerTypeOps* GetTypeContainerOps(TypeId id);


#pragma region Registration
	/** To register types, define either of the following functions for that type:
	 * - A member static function BuildType() inside of the type to register.
	 * - An external function BuildType(const T*) where T is the type.
	 *   The parameter is used as a dummy for overloading. Will always be null.
	 *
	 * NOTE: BuildType() is optional! Only needed to add properties, operations, etc.
	 *       Types can also be of any kind, including templates.
	 *
	 * Examples:
	 * - A member BuildType():
	 *     struct A {
	 *         bool value = false;
	 *         static void BuildType()
	 *         {
	 *             SetTypeName("A");
	 *             AddTypeProperty("value", &A::value);
	 *         }
	 *     };
	 *
	 * - An external BuildType():
	 *     struct B {
	 *         bool value = false;
	 *     };
	 *     // NOTE: Should be placed outside of any namespaces (except "p" which is optional)
	 *     void BuildType(const B*)
	 *     {
	 *         SetTypeName("B");
	 *         AddTypeProperty("value", &B::value);
	 *     }
	 */


	template<typename T>
	TypeId RegisterTypeId();    // Forward declaration

	P_API bool BeginTypeId(TypeId id);
	P_API void EndTypeId();
	P_API void SetTypeParent(TypeId parentId);
	P_API void SetTypeSize(sizet size);
	P_API void SetTypeName(StringView name);
	P_API void SetTypeMeta(const Metadata& meta);
	P_API void SetTypeDefault(const void* value);
	P_API void SetTypeFlags(TypeFlags flags);
	P_API void AddTypeFlags(TypeFlags flags);
	P_API void RemoveTypeFlags(TypeFlags flags);
	P_API void AddTypeProperty(const TypeProperty& property);
	template<typename T>
	constexpr void AddTypeProperty(TypeProperty::AccessFunc* access, StringView name,
	    PropertyFlags flags = PF_None, Metadata meta = {})
	{
		using PropType = std::remove_pointer_t<T>;
		if constexpr (IsPointer<T>)
		{
			static_assert(
			    !IsPointer<PropType>, "Nested pointers (T**) are not supported in reflection");
			flags |= PF_Pointer;
		}
		AddTypeProperty(TypeProperty{.typeId = RegisterTypeId<PropType>(),
		    .flags                           = flags,
		    .access                          = access,
		    .name                            = name,
		    .meta                            = Move(meta)});
	}

	P_API void SetTypeOps(const TypeOps* operations);
	template<typename T>
	void AssignSerializableTypeOps(TypeOps& ops)
	{
		ops.read = [](Reader& r, void* instance)
		{
			if constexpr (Readable<T>)
			{
				r.Serialize(*static_cast<T*>(instance));
			}
		};
		ops.write = [](Writer& w, void* instance)
		{
			if constexpr (Writable<T>)
			{
				w.Serialize(*static_cast<T*>(instance));
			}
		};
		if constexpr (!IsArray<T>() && !requires { typename T::ItemType; }
		              && requires(const T& a, const T& b) { a == b; })
		{
			ops.equal = [](const void* a, const void* b)
			{
				return static_cast<bool>(*static_cast<const T*>(a) == *static_cast<const T*>(b));
			};
		}
		if constexpr (IsCopyAssignable<T>)
		{
			ops.copy = [](void* dest, const void* source)
			{
				*static_cast<T*>(dest) = *static_cast<const T*>(source);
			};
		}
	}
	template<typename T>
	void AssignEnumTypeOps(EnumTypeOps& ops)
	{
		if constexpr (GetEnumSize<T>() > 0)
		{
			const auto valueNames = GetEnumNames<T>();
			ops.names.Reserve(valueNames.size());
			for (StringView valueName : valueNames)
			{
				ops.names.Add(Tag{valueName});
			}

			const auto values = GetEnumValues<T>();
			ops.valueSize     = sizeof(T);
			ops.values.Resize(values.size() * ops.valueSize);
			for (i32 i = 0; i < values.size(); ++i)
			{
				// Copy value into the correct entry index
				memcpy(ops.values.Data() + (i * ops.valueSize), &values[i], ops.valueSize);
			}
		}
		AddTypeFlags(TF_Enum);
	}
	template<typename T>
	void AssignObjectTypeOps(ObjectTypeOps& ops)
	{
		ops.onNew = [](Arena& arena) -> BaseObject*
		{
			if constexpr (!IsAbstract<T> && !IsSame<T, BaseObject>)
			{
				return new (p::Alloc<T>(arena)) T();
			}
			return nullptr;    // Can't create instances of abstract objects
		};
		AddTypeFlags(TF_Object);
	}


	// Build array types
	template<typename T>
	inline void BuildType(const T*) requires(p::IsArray<T>())
	{
		// clang-format off
		static p::ContainerTypeOps ops{
			.itemType = p::RegisterTypeId<typename T::ItemType>(),
			.getData = [](void* data) {
				return (void*)static_cast<T*>(data)->Data();
			},
			.getSize = [](void* data) {
				return static_cast<T*>(data)->Size();
			},
			.getItem = [](void* data, p::i32 index) {
				return (void*)(static_cast<T*>(data)->Data() + index);
			},
			.addItem = [](void* data, void* item) {
				if (item)
				{
					auto& itemRef = *static_cast<typename T::ItemType*>(item);
					if constexpr (p::IsCopyAssignable<typename T::ItemType>)
					{
						static_cast<T*>(data)->Add(itemRef);
					}
					else
					{
						static_cast<T*>(data)->Add(p::Move(itemRef));
					}
				}
				else
				{
					static_cast<T*>(data)->Add();
				}
			},
			.removeItem = [](void* data, p::i32 index) {
				static_cast<T*>(data)->RemoveAt(index);
			},
			.clear = [](void* data) {
				static_cast<T*>(data)->Clear();
			}
		};
		// clang-format on
		p::AddTypeFlags(p::TF_Container);
		p::SetTypeOps(&ops);
	};


	template<typename T>
	consteval bool HasMemberBuildType()
	{
		return requires() { T::BuildType(); };
	}

	template<typename T>
	consteval bool HasExternalBuildType()
	{
		return requires(const T v) { BuildType(&v); };
	}

	template<typename T>
	consteval bool CanBuildType()
	{
		return HasMemberBuildType<T>() || HasExternalBuildType<T>();
	}

	template<typename Type>
	TypeId RegisterTypeId()
	{    // Static to only register once
		using T                 = Mut<Type>;
		static bool bRegistered = false;
		const TypeId typeId     = GetTypeId<T>();
		if (!bRegistered && BeginTypeId(typeId))
		{
			bRegistered = true;

			// Obvious defaults
			if constexpr (HasSuper<T>())
			{
				SetTypeParent(RegisterTypeId<typename T::Super>());
			}
			SetTypeSize(sizeof(T));
			SetTypeName(GetTypeName<T>());

			if constexpr (HasTypeDefault<T>)
			{
				static const T defaultValue{};
				SetTypeDefault(&defaultValue);
			}

			if constexpr (IsStructOrClass<T>)
			{
				AddTypeFlags(TF_Struct);
				if constexpr (Derived<T, class BaseObject, false>)
				{
					static ObjectTypeOps objectOps;
					AssignSerializableTypeOps<T>(objectOps);
					AssignObjectTypeOps<T>(objectOps);
					SetTypeOps(&objectOps);
				}
				else
				{
					static TypeOps basicOps;
					AssignSerializableTypeOps<T>(basicOps);
					SetTypeOps(&basicOps);
				}
			}
			else if constexpr (IsEnum<T>)
			{
				static EnumTypeOps enumOps;
				AssignSerializableTypeOps<T>(enumOps);
				AssignEnumTypeOps<T>(enumOps);
				SetTypeOps(&enumOps);
			}
			else
			{
				AddTypeFlags(TF_Native);
			}

			if constexpr (CanBuildType<T>())
			{
				if constexpr (HasMemberBuildType<T>())
				{
					T::BuildType();
				}
				else
				{
					BuildType((const T*)nullptr);
				}
			}

			EndTypeId();
		}
		return typeId;
	}

	template<typename T>
	struct TTypeAutoRegister
	{
		TTypeAutoRegister()
		{
#if P_AUTOREGISTER_ENABLED
			OnReflectInit([]
			{
				RegisterTypeId<T>();
			});
#endif
		}
	};

	template<typename T>
	struct TStaticTypeAutoRegister
	{
		static inline TTypeAutoRegister<T> instance;
	};
#pragma endregion Registration
#pragma endregion Runtime


	template<typename T>
	void CallSuperReadProperties(T& /**value*/, p::Reader& /**r*/)
	{}
	template<typename T>
	void CallSuperReadProperties(const T& value, p::Reader& r) requires(p::HasSuper<T>())
	{
		if constexpr (p::HasReadProperties<typename T::Super>())
		{
			value.Super::ReadProperties(r);
		}
	}
	template<typename T>
	void CallSuperWriteProperties(const T& /**value*/, p::Writer& /**w*/)
	{}
	template<typename T>
	void CallSuperWriteProperties(const T& value, p::Writer& w) requires(p::HasSuper<T>())
	{
		if constexpr (p::HasWriteProperties<typename T::Super>())
		{
			value.Super::WriteProperties(w);
		}
	}
}    // namespace p


#pragma region Macros
#define P_AUTOREGISTER_TYPE(type)                       \
	template<>                                          \
	struct p::TStaticTypeAutoRegister<type>             \
	{                                                   \
		static inline TTypeAutoRegister<type> instance; \
	};

#define P_NATIVE(type) P_AUTOREGISTER_TYPE(type)

#define P_NATIVE_NAMED(type, name)                                                  \
	template<>                                                                      \
	inline consteval p::StringView p::GetFullTypeName<type>(bool includeNamespaces) \
	{                                                                               \
		return name;                                                                \
	}                                                                               \
	P_NATIVE(type);

#define P_ENUM(type) P_AUTOREGISTER_TYPE(type)


/** Defines a Class */
#define __P_CLASS_HEADER(type, flags)                                    \
public:                                                                  \
	using Self                                = type;                    \
	static constexpr p::TypeFlags staticFlags = p::InitTypeFlags(flags); \
                                                                         \
	p::TypeId ProvideTypeId() const override                             \
	{                                                                    \
		return p::GetTypeId<Self>();                                     \
	}


/** Defines an Struct */
#define __P_STRUCT_HEADER(type, flags)                                   \
public:                                                                  \
	using Self                                = type;                    \
	static constexpr p::TypeFlags staticFlags = p::InitTypeFlags(flags); \
	static_assert(!(staticFlags & p::TF_Abstract), "Only objects can use TF_Abstract");


#define P_REFLECTION_BODY(code)                                           \
private:                                                                  \
	static inline p::TTypeAutoRegister<Self> typeAutoRegister;            \
                                                                          \
public:                                                                   \
	static void BuildType()                                               \
	{                                                                     \
		code;                                                             \
		__BuildProperty(p::MetaCounter<0>{});                             \
	}                                                                     \
	void ReadProperties(p::Reader& r)                                     \
	{                                                                     \
		if constexpr (!(staticFlags & p::TF_NotSerialized))               \
		{                                                                 \
			CallSuperReadProperties<Self>(*this, r);                      \
			__ReadProperty(r, p::MetaCounter<0>{});                       \
		}                                                                 \
	}                                                                     \
	void WriteProperties(p::Writer& w) const                              \
	{                                                                     \
		if constexpr (!(staticFlags & p::TF_NotSerialized))               \
		{                                                                 \
			CallSuperWriteProperties<Self>(*this, w);                     \
			__WriteProperty(w, p::MetaCounter<0>{});                      \
		}                                                                 \
	}                                                                     \
                                                                          \
private:                                                                  \
	static constexpr p::MetaCounter<0> __refl_Counter(p::MetaCounter<0>); \
	template<p::u32 index>                                                \
	static void __BuildProperty(p::MetaCounter<index>)                    \
	{}                                                                    \
	template<p::u32 index>                                                \
	void __ReadProperty(p::Reader&, p::MetaCounter<index>)                \
	{}                                                                    \
	template<p::u32 index>                                                \
	void __WriteProperty(p::Writer&, p::MetaCounter<index>) const         \
	{}                                                                    \
                                                                          \
public:


#define __P_PROPERTY_IMPL(name, id_name, args)                                                    \
	static constexpr p::u32 id_name = decltype(__refl_Counter(p::MetaCounter<255>{}))::value;     \
	static constexpr p::MetaCounter<(id_name) + 1> __refl_Counter(p::MetaCounter<(id_name) + 1>); \
                                                                                                  \
	static void __BuildProperty(p::MetaCounter<id_name>)                                          \
	{                                                                                             \
		p::AddTypeProperty<decltype(name)>([](void* instance)                                     \
		{                                                                                         \
			return (void*)&static_cast<Self*>(instance)->name;                                    \
		}, #name, args.flags, args.metadata);                                                     \
		/* Registry next property if any */                                                       \
		__BuildProperty(p::MetaCounter<id_name + 1>{});                                           \
	}                                                                                             \
	void __ReadProperty(p::Reader& r, p::MetaCounter<id_name>)                                    \
	{                                                                                             \
		if constexpr (!(args.flags & p::PF_NotSerialized))                                        \
		{ /* Don't serialize property if NotSerialized */                                         \
			r.Next(#name, name);                                                                  \
		}                                                                                         \
		/* Serialize next property if any */                                                      \
		__ReadProperty(r, p::MetaCounter<id_name + 1>{});                                         \
	}                                                                                             \
	void __WriteProperty(p::Writer& w, p::MetaCounter<id_name>) const                             \
	{                                                                                             \
		if constexpr (!(args.flags & p::PF_NotSerialized))                                        \
		{ /* Don't serialize property if NotSerialized */                                         \
			w.Next(#name, name);                                                                  \
		}                                                                                         \
		/* Serialize next property if any*/                                                       \
		__WriteProperty(w, p::MetaCounter<id_name + 1>{});                                        \
	}


#define P_CLASS(type, ...)                                 \
	__P_CLASS_HEADER(type, p::TypeArgs{__VA_ARGS__}.flags) \
	P_REFLECTION_BODY({ p::SetTypeMeta(p::TypeArgs{__VA_ARGS__}.metadata); })

#define P_STRUCT(type, ...)                                 \
	__P_STRUCT_HEADER(type, p::TypeArgs{__VA_ARGS__}.flags) \
	P_REFLECTION_BODY({ p::SetTypeMeta(p::TypeArgs{__VA_ARGS__}.metadata); })

#define P_PROP(name, ...) \
	__P_PROPERTY_IMPL(name, P_CAT(__refl_id_, name), (p::PropertyArgs{__VA_ARGS__}))
#pragma endregion Macros


#pragma region PipeTypesSupport
P_NATIVE_NAMED(p::u8, "u8")
P_NATIVE_NAMED(p::i8, "i8")
P_NATIVE_NAMED(p::u16, "u16")
P_NATIVE_NAMED(p::i16, "i16")
P_NATIVE_NAMED(p::u32, "u32")
P_NATIVE_NAMED(p::i32, "i32")
P_NATIVE_NAMED(p::u64, "u64")
P_NATIVE_NAMED(p::i64, "i64")
P_NATIVE(bool)
P_NATIVE(float)
P_NATIVE(double)
P_NATIVE(char)
P_NATIVE_NAMED(char*, "StringLiteral")
P_NATIVE_NAMED(p::StringView, "StringView")
P_NATIVE_NAMED(p::String, "String")
P_NATIVE_NAMED(p::Path, "Path")
P_NATIVE(p::Tag)
P_NATIVE(p::Guid)

P_NATIVE_NAMED(p::v2, "v2")
P_NATIVE_NAMED(p::v2_u32, "v2_u32")
P_NATIVE_NAMED(p::v2_i32, "v2_i32")
P_NATIVE_NAMED(p::v3, "v3")
P_NATIVE_NAMED(p::v3_u32, "v3_u32")
P_NATIVE_NAMED(p::v3_i32, "v3_i32")
P_NATIVE(p::Quat)

P_NATIVE_NAMED(p::LinearColor, "LinearColor")
P_NATIVE_NAMED(p::sRGBColor, "sRGBColor")
P_NATIVE_NAMED(p::HSVColor, "HSVColor")
P_NATIVE_NAMED(p::Color, "Color")
#pragma endregion PipeTypesSupport


namespace p
{


#pragma region Casts

	/**
	 * Cast a pointer into another type doing up-casting
	 */
	template<IsCastable To, IsCastable From>
	To* Cast(From* value) requires(Derived<From, To>)
	{
		return value;
	}

	/**
	 * Cast a pointer into another type doing down-casting
	 */
	template<IsCastable To, IsCastable From>
	To* Cast(From* value) requires(Derived<std::remove_pointer_t<To>, From, false>)
	{
		static_assert(!IsPointer<To>,
		    "Destination type of a Cast can't be a pointer. Use Cast<To>() instead of "
		    "Cast<To*>().");
		using ToValue = std::remove_pointer_t<To>;
		if (value)
		{
			const TypeId toId   = GetTypeId<ToValue>();
			const TypeId fromId = value->GetTypeId();
			if (toId == fromId || IsTypeParentOf(toId, fromId))
			{
				return static_cast<ToValue*>(value);
			}
		}
		return nullptr;
	}
#pragma endregion Casts
};    // namespace p
