/**************************************************************************/
/*  optimized_translation.h                                               */

#pragma once

#include "core/string/translation.h"

class OptimizedTranslation : public Translation {
	ORBLIT_CLASS(OptimizedTranslation, Translation);

	// This translation uses a sort of modified perfect hash algorithm
	// it requires hashing strings twice and then does a binary search,
	// so it's slower, but at the same time it has an extremely high chance
	// of catching untranslated strings.

	// `hash_table[hash(0, text)]` produces a `bucket_table` index or 0xFFFFFFFF if not found.
	Vector<int> hash_table;

	// Continuous `Bucket`s in a flat layout.
	Vector<int> bucket_table;

	// Data for translated strings, UTF-8 encoded, either compressed or uncompressed.
	Vector<uint8_t> strings;

	struct Bucket {
		// Number of `Elem` objects at `elem`.
		int size;

		// Use `hash(func, text)` to generate the unique `Elem::key` in this bucket.
		uint32_t func;

		struct Elem {
			// Unique key for the text.
			uint32_t key;

			// Used to index into `strings`.
			uint32_t str_offset;

			// The string is not compressed if `comp_size` equals `uncomp_size`.
			uint32_t comp_size;
			uint32_t uncomp_size;
		};

		Elem elem[1];
	};

	_FORCE_INLINE_ uint32_t hash(uint32_t in_d, const char *in_str) const {
		if (in_d == 0) {
			in_d = 0x1000193;
		}
		while (*in_str) {
			in_d = (in_d * 0x1000193) ^ static_cast<uint8_t>(*in_str);
			in_str++;
		}

		return in_d;
	}

	// Helpers to guard against corrupted resources.
	const Bucket *_get_bucket(uint32_t in_offset_arg) const;
	String _get_string(const Bucket::Elem &in_elem) const;

	virtual Vector<String> _get_message_list() const override;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	static void register_members();

public:
	virtual StringName get_message(const StringName &in_src_text, const StringName &in_context_arg = "") const override; //overridable for other implementations
	virtual StringName get_plural_message(const StringName &in_src_text, const StringName &in_plural_text, int in_n, const StringName &in_context_arg = "") const override;
	virtual Vector<String> get_translated_message_list() const override;
	bool generate(const Ref<Translation> &in_from);

	virtual void get_message_list(List<StringName> *out_messages) const override;
	virtual int get_message_count() const override;
};
