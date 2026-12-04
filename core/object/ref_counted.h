/**************************************************************************/
/*  ref_counted.h                                                         */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/object/object.h"

class RefCounted : public Object {
	ORBLIT_CLASS(RefCounted, Object);
	SafeRefCount refcount;
	SafeRefCount refcount_init;
	SafeNumeric<uint32_t> dereference_count;

protected:
	static void register_members();

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::REF_COUNTED;

	_FORCE_INLINE_ bool is_referenced() const { return refcount_init.get() != 1; }
	bool init_ref();
	void deinit_ref(); // Effectively decrements refcount by increasing refcount_init by one.
	bool reference(); // returns false if refcount is at zero and didn't get increased
	bool unreference();
	int get_reference_count() const;

	RefCounted();
};

template <typename T>
class Ref {
	T *reference = nullptr;

	_FORCE_INLINE_ void ref(const Ref &in_from) {
		ref_pointer<false>(in_from.reference);
	}

	template <bool Init>
	_FORCE_INLINE_ void ref_pointer(T *in_refcounted) {
		if (in_refcounted == reference) {
			return;
		}

		// This will go out of scope and get unref'd.
		Ref cleanup_ref;
		cleanup_ref.reference = reference;
		reference = in_refcounted;
		if (reference) {
			if constexpr (Init) {
				if (!reference->init_ref()) {
					reference = nullptr;
				}
			} else {
				if (!reference->reference()) {
					reference = nullptr;
				}
			}
		}
	}

	//virtual RefCounted * get_reference() const { return reference; }
public:
	static _FORCE_INLINE_ String get_static_class_name() {
		return T::get_static_class_name();
	}

	_FORCE_INLINE_ bool operator==(const T *in_ptr_arg) const {
		return reference == in_ptr_arg;
	}
	_FORCE_INLINE_ bool operator!=(const T *in_ptr_arg) const {
		return reference != in_ptr_arg;
	}
#ifdef STRICT_CHECKS
	// Delete these to prevent raw comparisons with `nullptr`.
	bool operator==(std::nullptr_t) const = delete;
	bool operator!=(std::nullptr_t) const = delete;
#endif // STRICT_CHECKS

	_FORCE_INLINE_ bool operator<(const Ref<T> &in_r_arg) const {
		return reference < in_r_arg.reference;
	}
	_FORCE_INLINE_ bool operator==(const Ref<T> &in_r_arg) const {
		return reference == in_r_arg.reference;
	}
	_FORCE_INLINE_ bool operator!=(const Ref<T> &in_r_arg) const {
		return reference != in_r_arg.reference;
	}

	_FORCE_INLINE_ T *operator*() const {
		return reference;
	}

	_FORCE_INLINE_ T *operator->() const {
		return reference;
	}

	_FORCE_INLINE_ T *ptr() const {
		return reference;
	}

	operator Variant() const {
		static_assert(std::is_base_of_v<RefCounted, T>, "T is not a RefCounted type or is an incomplete type.");
		return Variant(reference);
	}

	void operator=(const Ref &in_from) {
		ref(in_from);
	}

	void operator=(Ref &&in_from) {
		if (reference == in_from.reference) {
			return;
		}
		unref();
		reference = in_from.reference;
		in_from.reference = nullptr;
	}

	template <typename T_Other>
	void operator=(const Ref<T_Other> &in_from) {
		ref_pointer<false>(Object::cast_to<T>(in_from.ptr()));
	}

	void operator=(T *in_from) {
		ref_pointer<true>(in_from);
	}

	void operator=(const Variant &in_variant) {
		Object *object = in_variant.get_validated_object();

		if (object == reference) {
			return;
		}

		ref_pointer<false>(Object::cast_to<T>(object));
	}

	template <typename T_Other>
	void reference_ptr(T_Other *in_ptr_arg) {
		if (reference == in_ptr_arg) {
			return;
		}

		ref_pointer<true>(Object::cast_to<T>(in_ptr_arg));
	}

	Ref(const Ref &in_from) {
		this->operator=(in_from);
	}

	Ref(Ref &&in_from) {
		reference = in_from.reference;
		in_from.reference = nullptr;
	}

	template <typename T_Other>
	Ref(const Ref<T_Other> &in_from) {
		this->operator=(in_from);
	}

	Ref(T *in_from) {
		this->operator=(in_from);
	}

	Ref(const Variant &in_from) {
		this->operator=(in_from);
	}

	inline bool is_valid() const { return reference != nullptr; }
	inline bool is_null() const { return reference == nullptr; }

	void unref() {
		// TODO: this should be moved to mutexes, since this engine does not really
		// do a lot of referencing on references and stuff
		// mutexes will avoid more crashes?

		if (reference) {
			// NOTE: `reinterpret_cast` is "safe" here because we know `T` has simple linear
			// inheritance to `RefCounted`. This guarantees that `T * == `RefCounted *`, which
			// allows us to declare `Ref<T>` with forward declared `T` types.
			if (reinterpret_cast<RefCounted *>(reference)->unreference()) {
				heap_delete(reinterpret_cast<RefCounted *>(reference));
			}
			reference = nullptr;
		}
	}

	template <typename... Args>
	void instantiate(Args &&...in_params) {
		Ref<T> ref = heap_new(T(std::forward<Args>(in_params)...));
		// Appropriate the new Ref, and if the previous one was set, free it.
		SWAP(reference, ref.reference);
	}

	uint32_t hash() const { return HashMapHasherDefault::hash(reference); }

	Ref() = default;

	~Ref() {
		unref();
	}
};

template <typename T>
struct memnew_result<T, std::enable_if_t<std::is_base_of_v<RefCounted, T>>> {
	using class_name = Ref<T>;
};

template <typename T>
void postinitialize_handler(Ref<T> &in_object) {
	postinitialize_handler(in_object.ptr());
}

// Zero-constructing Ref initializes reference to nullptr (and thus empty).
template <typename T>
struct is_zero_constructible<Ref<T>> : std::true_type {};

template <typename T>
Ref<T> ObjectRegistry::get_ref(ObjectID in_instance_id) {
	return Ref<T>(get_instance(in_instance_id));
}
