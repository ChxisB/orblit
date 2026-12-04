/**************************************************************************/
/*  translation_domain.h                                                  */

#pragma once

#include "core/object/ref_counted.h"

class Translation;

class TranslationDomain : public RefCounted {
	ORBLIT_CLASS(TranslationDomain, RefCounted);

	struct PseudolocalizationConfig {
		bool enabled = false;
		bool accents_enabled = true;
		bool double_vowels_enabled = false;
		bool fake_bidi_enabled = false;
		bool override_enabled = false;
		bool skip_placeholders_enabled = true;
		float expansion_ratio = 0.0;
		String prefix = "[";
		String suffix = "]";
	};

	bool enabled = true;

	String locale_override;
	HashSet<Ref<Translation>> translations;
	PseudolocalizationConfig pseudolocalization;

	String _get_override_string(const String &in_message) const;
	String _double_vowels(const String &in_message) const;
	String _replace_with_accented_string(const String &in_message) const;
	String _wrap_with_fakebidi_characters(const String &in_message) const;
	String _add_padding(const String &in_message, int in_length_arg) const;
	const char32_t *_get_accented_version(char32_t in_character) const;
	bool _is_placeholder(const String &in_message, int in_index) const;

protected:
	static void register_members();

public:
	// Methods in this section are not intended for scripting.
	StringName get_message_from_translations(const String &in_locale, const StringName &in_message, const StringName &in_context_arg) const;
	StringName get_message_from_translations(const String &in_locale, const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg) const;
	PackedStringArray get_loaded_locales() const;

public:
	// These two methods are public for easier TranslationSystem bindings.
	TypedArray<Translation> get_translations_bind() const;
	TypedArray<Translation> find_translations_bind(const String &in_locale, bool in_exact) const;

	void add_translation(const Ref<Translation> &in_translation);
	void remove_translation(const Ref<Translation> &in_translation);
	void clear();

	bool has_translation(const Ref<Translation> &in_translation) const;
	const HashSet<Ref<Translation>> get_translations() const;
	HashSet<Ref<Translation>> find_translations(const String &in_locale, bool in_exact) const;
	bool has_translation_for_locale(const String &in_locale, bool in_exact) const;

	StringName translate(const StringName &in_message, const StringName &in_context_arg) const;
	StringName translate_plural(const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg) const;

	String get_locale_override() const;
	void set_locale_override(const String &in_locale);

	bool is_enabled() const;
	void set_enabled(bool in_enabled);

	bool is_pseudolocalization_enabled() const;
	void set_pseudolocalization_enabled(bool in_enabled);
	bool is_pseudolocalization_accents_enabled() const;
	void set_pseudolocalization_accents_enabled(bool in_enabled);
	bool is_pseudolocalization_double_vowels_enabled() const;
	void set_pseudolocalization_double_vowels_enabled(bool in_enabled);
	bool is_pseudolocalization_fake_bidi_enabled() const;
	void set_pseudolocalization_fake_bidi_enabled(bool in_enabled);
	bool is_pseudolocalization_override_enabled() const;
	void set_pseudolocalization_override_enabled(bool in_enabled);
	bool is_pseudolocalization_skip_placeholders_enabled() const;
	void set_pseudolocalization_skip_placeholders_enabled(bool in_enabled);
	float get_pseudolocalization_expansion_ratio() const;
	void set_pseudolocalization_expansion_ratio(float in_ratio);
	String get_pseudolocalization_prefix() const;
	void set_pseudolocalization_prefix(const String &in_prefix);
	String get_pseudolocalization_suffix() const;
	void set_pseudolocalization_suffix(const String &in_suffix);

	StringName pseudolocalize(const StringName &in_message) const;
};
