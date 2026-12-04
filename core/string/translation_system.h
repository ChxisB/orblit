/**************************************************************************/
/*  translation_system.h                                                  */

#pragma once

#include "core/string/translation.h"
#include "core/string/translation_domain.h"

class TranslationSystem : public Object {
	ORBLIT_CLASS(TranslationSystem, Object);

	String locale = "en";
	String fallback;

	Ref<TranslationDomain> main_domain;
#ifdef TOOLS_ENABLED
	Ref<TranslationDomain> editor_domain;
	Ref<TranslationDomain> property_domain;
	Ref<TranslationDomain> doc_domain;
#endif // TOOLS_ENABLED
	HashMap<StringName, Ref<TranslationDomain>> custom_domains;

	mutable HashMap<String, int> locale_compare_cache;

	static inline TranslationSystem *singleton = nullptr;

	static void register_members();

	struct LocaleScriptInfo {
		String name;
		String script;
		String default_country;
		HashSet<String> supported_countries;
	};
	static inline Vector<LocaleScriptInfo> locale_script_info;

	struct Locale {
		String language;
		String script;
		String country;
		String variant;

		bool operator==(const Locale &in_locale) const {
			return (in_locale.language == language) &&
					(in_locale.script == script) &&
					(in_locale.country == country) &&
					(in_locale.variant == variant);
		}

		explicit operator String() const;

		Locale(const TranslationSystem &in_server, const String &in_locale, bool in_add_defaults);
	};

	static inline HashMap<String, String> language_map;
	static inline HashMap<String, String> script_map;
	static inline HashMap<String, String> locale_rename_map;
	static inline HashMap<String, String> country_name_map;
	static inline HashMap<String, String> country_rename_map;
	static inline HashMap<String, String> variant_map;
	static inline HashMap<String, String> plural_rules_map;
	static inline HashMap<String, int> num_system_map;
	static inline HashMap<String, HashSet<String>> language_script_map;

	void init_locale_info();

public:
	_FORCE_INLINE_ static TranslationSystem *get_singleton() { return singleton; }

	// Built-in domain accessors. For engine code only, user code should use `get_or_add_domain()` instead.
	Ref<TranslationDomain> get_main_domain() const { return main_domain; }
#ifdef TOOLS_ENABLED
	Ref<TranslationDomain> get_editor_domain() const { return editor_domain; }
	Ref<TranslationDomain> get_property_domain() const { return property_domain; }
	Ref<TranslationDomain> get_doc_domain() const { return doc_domain; }
#endif // TOOLS_ENABLED

	void set_locale(const String &in_locale);
	String get_locale() const;
	void set_fallback_locale(const String &in_locale);
	String get_fallback_locale() const;

	bool has_translation(const Ref<Translation> &in_translation) const;
	TypedArray<Translation> get_translations() const;
	TypedArray<Translation> find_translations(const String &in_locale, bool in_exact) const;
	bool has_translation_for_locale(const String &in_locale, bool in_exact) const;

	Vector<String> get_all_languages() const;
	String get_language_name(const String &in_language) const;

	Vector<String> get_all_scripts() const;
	String get_script_name(const String &in_script) const;

	Vector<String> get_all_countries() const;
	String get_country_name(const String &in_country) const;

	String get_locale_name(const String &in_locale) const;
	String get_plural_rules(const String &in_locale) const;

	bool is_script_suppored_by_locale(const String &in_locale, const String &in_script) const;

	PackedStringArray get_loaded_locales() const;

	void add_translation(const Ref<Translation> &in_translation);
	void remove_translation(const Ref<Translation> &in_translation);

	StringName translate(const StringName &in_message, const StringName &in_context_arg = "") const;
	StringName translate_plural(const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg = "") const;

	StringName pseudolocalize(const StringName &in_message) const;

	bool is_pseudolocalization_enabled() const;
	void set_pseudolocalization_enabled(bool in_enabled);
	void reload_pseudolocalization();

	String format_number(const String &in_string_arg, const String &in_locale) const;
	String parse_number(const String &in_string_arg, const String &in_locale) const;
	String get_percent_sign(const String &in_locale) const;

	String standardize_locale(const String &in_locale, bool in_add_defaults = false) const;

	int compare_locales(const String &in_locale_a, const String &in_locale_b) const;

	String get_tool_locale();

	bool has_domain(const StringName &in_domain) const;
	Ref<TranslationDomain> get_or_add_domain(const StringName &in_domain);
	void remove_domain(const StringName &in_domain);

	void setup();

	void clear();

	void load_project_translations(Ref<TranslationDomain> in_domain);

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif // TOOLS_ENABLED

	TranslationSystem();
};
