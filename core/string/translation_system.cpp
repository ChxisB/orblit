/**************************************************************************/
/*  translation_system.cpp                                                */

#include "translation_system.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "core/string/locales.h"
#include "core/variant/typed_array.h"

void TranslationSystem::init_locale_info() {
	// Init locale info.
	language_map.clear();
	int idx = 0;
	while (language_list[idx][0] != nullptr) {
		language_map[language_list[idx][0]] = String::utf8(language_list[idx][1]);
		idx++;
	}

	// Init locale-script map.
	locale_script_info.clear();
	idx = 0;
	while (locale_scripts[idx][0] != nullptr) {
		LocaleScriptInfo info;
		info.name = locale_scripts[idx][0];
		info.script = locale_scripts[idx][1];
		info.default_country = locale_scripts[idx][2];
		Vector<String> supported_countries = String(locale_scripts[idx][3]).split(",", false);
		for (int i = 0; i < supported_countries.size(); i++) {
			info.supported_countries.insert(supported_countries[i]);
		}
		locale_script_info.push_back(info);
		idx++;
	}

	// Init supported script list.
	script_map.clear();
	idx = 0;
	while (script_list[idx][0] != nullptr) {
		script_map[script_list[idx][1]] = String::utf8(script_list[idx][0]);
		idx++;
	}

	// Init regional variant map.
	variant_map.clear();
	idx = 0;
	while (locale_variants[idx][0] != nullptr) {
		variant_map[locale_variants[idx][0]] = locale_variants[idx][1];
		idx++;
	}

	// Init locale renames.
	locale_rename_map.clear();
	idx = 0;
	while (locale_renames[idx][0] != nullptr) {
		if (!String(locale_renames[idx][1]).is_empty()) {
			locale_rename_map[locale_renames[idx][0]] = locale_renames[idx][1];
		}
		idx++;
	}

	// Init locale scripts.
	language_script_map.clear();
	idx = 0;
	while (language_script_list[idx][0] != nullptr) {
		HashSet<String> &set = language_script_map[language_script_list[idx][0]];
		Vector<String> scripts = String(language_script_list[idx][1]).split(" ");
		for (const String &s : scripts) {
			set.insert(s);
		}
		idx++;
	}

	// Init country names.
	country_name_map.clear();
	idx = 0;
	while (country_names[idx][0] != nullptr) {
		country_name_map[String(country_names[idx][0])] = String::utf8(country_names[idx][1]);
		idx++;
	}

	// Init country renames.
	country_rename_map.clear();
	idx = 0;
	while (country_renames[idx][0] != nullptr) {
		if (!String(country_renames[idx][1]).is_empty()) {
			country_rename_map[country_renames[idx][0]] = country_renames[idx][1];
		}
		idx++;
	}

	// Init plural rules.
	plural_rules_map.clear();
	idx = 0;
	while (plural_rules[idx][0] != nullptr) {
		const Vector<String> rule_locs = String(plural_rules[idx][0]).split(" ");
		const String rule = String(plural_rules[idx][1]);
		for (const String &l : rule_locs) {
			plural_rules_map[l] = rule;
		}
		idx++;
	}

	// Init number systems.
	num_system_map.clear();
	idx = 0;
	while (num_system_data[idx].locales != nullptr) {
		const NumSystemData &nsd = num_system_data[idx];

		// These fields must not be empty.
		ASSERT_IN_DEV_BUILD(nsd.percent_sign && nsd.percent_sign[0] != '\0');
		ASSERT_IN_DEV_BUILD(nsd.digits && nsd.digits[0] != '\0');
		ASSERT_IN_DEV_BUILD(nsd.exp_l && nsd.exp_l[0] != '\0');
		ASSERT_IN_DEV_BUILD(nsd.exp_u && nsd.exp_u[0] != '\0');
		ASSERT_IN_DEV_BUILD(strlen(nsd.digits) == 11);

		const Vector<String> locales = String(nsd.locales).split(" ");
		for (const String &l : locales) {
			num_system_map[l] = idx;
		}
		idx++;
	}
}

TranslationSystem::Locale::operator String() const {
	String out = language;
	if (!script.is_empty()) {
		out = out + "_" + script;
	}
	if (!country.is_empty()) {
		out = out + "_" + country;
	}
	if (!variant.is_empty()) {
		out = out + "_" + variant;
	}
	return out;
}

TranslationSystem::Locale::Locale(const TranslationSystem &in_server, const String &in_locale, bool in_add_defaults) {
	// Replaces '-' with '_' for macOS style locales.
	String univ_locale = in_locale.replace_char('-', '_');

	// Extract locale elements.
	Vector<String> locale_elements = univ_locale.get_slicec('@', 0).split("_");
	language = locale_elements[0];
	if (locale_elements.size() >= 2) {
		if (locale_elements[1].length() == 4 && is_ascii_upper_case(locale_elements[1][0]) && is_ascii_lower_case(locale_elements[1][1]) && is_ascii_lower_case(locale_elements[1][2]) && is_ascii_lower_case(locale_elements[1][3])) {
			script = locale_elements[1];
		}
		if (locale_elements[1].length() == 2 && is_ascii_upper_case(locale_elements[1][0]) && is_ascii_upper_case(locale_elements[1][1])) {
			country = locale_elements[1];
		}
	}
	if (locale_elements.size() >= 3) {
		if (locale_elements[2].length() == 2 && is_ascii_upper_case(locale_elements[2][0]) && is_ascii_upper_case(locale_elements[2][1])) {
			country = locale_elements[2];
		} else if (in_server.variant_map.has(locale_elements[2].to_lower()) && in_server.variant_map[locale_elements[2].to_lower()] == language) {
			variant = locale_elements[2].to_lower();
		}
	}
	if (locale_elements.size() >= 4) {
		if (in_server.variant_map.has(locale_elements[3].to_lower()) && in_server.variant_map[locale_elements[3].to_lower()] == language) {
			variant = locale_elements[3].to_lower();
		}
	}

	// Try extract script and variant from the extra part.
	Vector<String> script_extra = univ_locale.get_slicec('@', 1).split(";");
	for (int i = 0; i < script_extra.size(); i++) {
		if (script_extra[i].to_lower() == "cyrillic") {
			script = "Cyrl";
			break;
		} else if (script_extra[i].to_lower() == "latin") {
			script = "Latn";
			break;
		} else if (script_extra[i].to_lower() == "devanagari") {
			script = "Deva";
			break;
		} else if (in_server.variant_map.has(script_extra[i].to_lower()) && in_server.variant_map[script_extra[i].to_lower()] == language) {
			variant = script_extra[i].to_lower();
		}
	}

	// Handles known non-ISO language names used e.g. on Windows.
	if (in_server.locale_rename_map.has(language)) {
		language = in_server.locale_rename_map[language];
	}

	// Handle country renames.
	if (in_server.country_rename_map.has(country)) {
		country = in_server.country_rename_map[country];
	}

	// Remove unsupported script codes.
	if (!in_server.script_map.has(script)) {
		script = "";
	}

	// Add script code base on language and country codes for some ambiguous cases.
	if (in_add_defaults) {
		if (script.is_empty()) {
			for (int i = 0; i < in_server.locale_script_info.size(); i++) {
				const LocaleScriptInfo &info = in_server.locale_script_info[i];
				if (info.name == language) {
					if (country.is_empty() || info.supported_countries.has(country)) {
						script = info.script;
						break;
					}
				}
			}
		}
		if (!script.is_empty() && country.is_empty()) {
			// Add conntry code based on script for some ambiguous cases.
			for (int i = 0; i < in_server.locale_script_info.size(); i++) {
				const LocaleScriptInfo &info = in_server.locale_script_info[i];
				if (info.name == language && info.script == script) {
					country = info.default_country;
					break;
				}
			}
		}
	}
}

String TranslationSystem::format_number(const String &in_string_arg, const String &in_locale) const {
	RETURN_VALUE_IF(in_locale.is_empty(), in_string_arg);
	if (!num_system_map.has(in_locale)) {
		return in_string_arg;
	}

	int index = num_system_map[in_locale];
	const NumSystemData &nsd = num_system_data[index];

	String res = in_string_arg;
	res = res.replace("e", nsd.exp_l);
	res = res.replace("E", nsd.exp_u);
	char32_t *data = res.ptrw();
	for (int j = 0; j < res.length(); j++) {
		if (data[j] >= 0x30 && data[j] <= 0x39) {
			data[j] = nsd.digits[data[j] - 0x30];
		} else if (data[j] == '.' || data[j] == ',') {
			data[j] = nsd.digits[10];
		}
	}
	return res;
}

String TranslationSystem::parse_number(const String &in_string_arg, const String &in_locale) const {
	RETURN_VALUE_IF(in_locale.is_empty(), in_string_arg);
	if (!num_system_map.has(in_locale)) {
		return in_string_arg;
	}

	int index = num_system_map[in_locale];
	const NumSystemData &nsd = num_system_data[index];

	String res = in_string_arg;
	res = res.replace(nsd.exp_l, "e");
	res = res.replace(nsd.exp_u, "E");
	char32_t *data = res.ptrw();
	for (int j = 0; j < res.length(); j++) {
		if (data[j] == nsd.digits[10]) {
			data[j] = '.';
		} else {
			for (int k = 0; k < 10; k++) {
				if (data[j] == nsd.digits[k]) {
					data[j] = 0x30 + k;
				}
			}
		}
	}
	return res;
}

String TranslationSystem::get_percent_sign(const String &in_locale) const {
	RETURN_VALUE_IF(in_locale.is_empty(), "%");
	if (!num_system_map.has(in_locale)) {
		return "%";
	}

	int index = num_system_map[in_locale];
	return num_system_data[index].percent_sign;
}

String TranslationSystem::standardize_locale(const String &in_locale, bool in_add_defaults) const {
	return Locale(*this, in_locale, in_add_defaults).operator String();
}

int TranslationSystem::compare_locales(const String &in_locale_a, const String &in_locale_b) const {
	if (in_locale_a == in_locale_b) {
		// Exact match.
		return 10;
	}

	const String cache_key = in_locale_a + "|" + in_locale_b;
	const int *cached_result = locale_compare_cache.getptr(cache_key);
	if (cached_result) {
		return *cached_result;
	}

	Locale locale_a = Locale(*this, in_locale_a, true);
	Locale locale_b = Locale(*this, in_locale_b, true);

	if (locale_a == locale_b) {
		// Exact match.
		locale_compare_cache.insert(cache_key, 10);
		return 10;
	}

	if (locale_a.language != locale_b.language) {
		// No match.
		locale_compare_cache.insert(cache_key, 0);
		return 0;
	}

	// Matching language, both locales have extra parts. Compare the
	// remaining elements. If both elements are non-empty, check the
	// match to increase or decrease the score. If either element or
	// both are empty, leave the score as is.
	int score = 5;
	if (!locale_a.script.is_empty() && !locale_b.script.is_empty()) {
		if (locale_a.script == locale_b.script) {
			score++;
		} else {
			score--;
		}
	}
	if (!locale_a.country.is_empty() && !locale_b.country.is_empty()) {
		if (locale_a.country == locale_b.country) {
			score++;
		} else {
			score--;
		}
	}
	if (!locale_a.variant.is_empty() && !locale_b.variant.is_empty()) {
		if (locale_a.variant == locale_b.variant) {
			score++;
		} else {
			score--;
		}
	}

	locale_compare_cache.insert(cache_key, score);
	return score;
}

String TranslationSystem::get_locale_name(const String &in_locale) const {
	String lang_name, script_name, country_name;
	Vector<String> locale_elements = standardize_locale(in_locale).split("_");
	lang_name = locale_elements[0];
	if (locale_elements.size() >= 2) {
		if (locale_elements[1].length() == 4 && is_ascii_upper_case(locale_elements[1][0]) && is_ascii_lower_case(locale_elements[1][1]) && is_ascii_lower_case(locale_elements[1][2]) && is_ascii_lower_case(locale_elements[1][3])) {
			script_name = locale_elements[1];
		}
		if (locale_elements[1].length() == 2 && is_ascii_upper_case(locale_elements[1][0]) && is_ascii_upper_case(locale_elements[1][1])) {
			country_name = locale_elements[1];
		}
	}
	if (locale_elements.size() >= 3) {
		if (locale_elements[2].length() == 2 && is_ascii_upper_case(locale_elements[2][0]) && is_ascii_upper_case(locale_elements[2][1])) {
			country_name = locale_elements[2];
		}
	}

	String name = get_language_name(lang_name);
	if (!script_name.is_empty()) {
		name = name + " (" + get_script_name(script_name) + ")";
	}
	if (!country_name.is_empty()) {
		name = name + ", " + get_country_name(country_name);
	}
	return name;
}

String TranslationSystem::get_plural_rules(const String &in_locale) const {
	const String *rule = plural_rules_map.getptr(in_locale);
	if (rule) {
		return *rule;
	}

	Locale l = Locale(*this, in_locale, false);
	if (!l.country.is_empty()) {
		rule = plural_rules_map.getptr(l.language + "_" + l.country);
		if (rule) {
			return *rule;
		}
	}
	rule = plural_rules_map.getptr(l.language);
	if (rule) {
		return *rule;
	}
	return String();
}

Vector<String> TranslationSystem::get_all_languages() const {
	Vector<String> languages;

	for (const KeyValue<String, String> &E : language_map) {
		languages.push_back(E.key);
	}

	return languages;
}

String TranslationSystem::get_language_name(const String &in_language) const {
	if (language_map.has(in_language)) {
		return language_map[in_language];
	} else {
		return in_language;
	}
}

Vector<String> TranslationSystem::get_all_scripts() const {
	Vector<String> scripts;

	for (const KeyValue<String, String> &E : script_map) {
		scripts.push_back(E.key);
	}

	return scripts;
}

String TranslationSystem::get_script_name(const String &in_script) const {
	if (script_map.has(in_script)) {
		return script_map[in_script];
	} else {
		return in_script;
	}
}

Vector<String> TranslationSystem::get_all_countries() const {
	Vector<String> countries;

	for (const KeyValue<String, String> &E : country_name_map) {
		countries.push_back(E.key);
	}

	return countries;
}

String TranslationSystem::get_country_name(const String &in_country) const {
	if (country_name_map.has(in_country)) {
		return country_name_map[in_country];
	} else {
		return in_country;
	}
}

void TranslationSystem::set_locale(const String &in_locale) {
	RETURN_IF_MSG(in_locale.is_empty(), "Locale cannot be an empty string.");

	String new_locale = standardize_locale(in_locale);
	if (locale == new_locale) {
		return;
	}

	locale = new_locale;
	ResourceLoader::reload_translation_remaps();

	if (OS::get_singleton()->get_main_loop()) {
		OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_TRANSLATION_CHANGED);
	}
}

String TranslationSystem::get_locale() const {
	return locale;
}

void TranslationSystem::set_fallback_locale(const String &in_locale) {
	fallback = in_locale;
}

String TranslationSystem::get_fallback_locale() const {
	return fallback;
}

bool TranslationSystem::is_script_suppored_by_locale(const String &in_locale, const String &in_script) const {
	Locale l = Locale(*this, in_locale, true);
	if (l.script == in_script) {
		return true;
	}
	if (!language_script_map.has(l.language)) {
		return false;
	}
	return language_script_map[l.language].has(in_script);
}

PackedStringArray TranslationSystem::get_loaded_locales() const {
	return main_domain->get_loaded_locales();
}

void TranslationSystem::add_translation(const Ref<Translation> &in_translation) {
	main_domain->add_translation(in_translation);
}

void TranslationSystem::remove_translation(const Ref<Translation> &in_translation) {
	main_domain->remove_translation(in_translation);
}

TypedArray<Translation> TranslationSystem::get_translations() const {
	return main_domain->get_translations_bind();
}

TypedArray<Translation> TranslationSystem::find_translations(const String &in_locale, bool in_exact) const {
	return main_domain->find_translations_bind(in_locale, in_exact);
}

bool TranslationSystem::has_translation(const Ref<Translation> &in_translation) const {
	return main_domain->has_translation(in_translation);
}

bool TranslationSystem::has_translation_for_locale(const String &in_locale, bool in_exact) const {
	return main_domain->has_translation_for_locale(in_locale, in_exact);
}

void TranslationSystem::clear() {
	main_domain->clear();
}

StringName TranslationSystem::translate(const StringName &in_message, const StringName &in_context_arg) const {
	return main_domain->translate(in_message, in_context_arg);
}

StringName TranslationSystem::translate_plural(const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg) const {
	return main_domain->translate_plural(in_message, in_message_plural, in_n, in_context_arg);
}

bool TranslationSystem::has_domain(const StringName &in_domain) const {
	if (in_domain == StringName()) {
		return true;
	}
	return custom_domains.has(in_domain);
}

Ref<TranslationDomain> TranslationSystem::get_or_add_domain(const StringName &in_domain) {
	if (in_domain == StringName()) {
		return main_domain;
	}
	const Ref<TranslationDomain> *domain = custom_domains.getptr(in_domain);
	if (domain) {
		if (domain->is_valid()) {
			return *domain;
		}
		PRINT_ERROR("Bug (please report): Found invalid translation domain.");
	}
	Ref<TranslationDomain> new_domain = heap_new(TranslationDomain);
	custom_domains[in_domain] = new_domain;
	return new_domain;
}

void TranslationSystem::remove_domain(const StringName &in_domain) {
	RETURN_IF_MSG(in_domain == StringName(), "Cannot remove main translation domain.");
	custom_domains.erase(in_domain);
}

void TranslationSystem::setup() {
	String test = DEFINE_PROJECT_SETTING("internationalization/locale/test", "");
	test = test.strip_edges();
	if (!test.is_empty()) {
		set_locale(test);
	} else {
		set_locale(OS::get_singleton()->get_locale());
	}

	fallback = DEFINE_PROJECT_SETTING("internationalization/locale/fallback", "en");
	main_domain->set_pseudolocalization_enabled(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/use_pseudolocalization", false));
	main_domain->set_pseudolocalization_accents_enabled(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/replace_with_accents", true));
	main_domain->set_pseudolocalization_double_vowels_enabled(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/double_vowels", false));
	main_domain->set_pseudolocalization_fake_bidi_enabled(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/fake_bidi", false));
	main_domain->set_pseudolocalization_override_enabled(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/override", false));
	main_domain->set_pseudolocalization_expansion_ratio(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/expansion_ratio", 0.0));
	main_domain->set_pseudolocalization_prefix(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/prefix", "["));
	main_domain->set_pseudolocalization_suffix(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/suffix", "]"));
	main_domain->set_pseudolocalization_skip_placeholders_enabled(DEFINE_PROJECT_SETTING("internationalization/pseudolocalization/skip_placeholders", true));

#ifdef TOOLS_ENABLED
	ProjectSettings::get_singleton()->set_custom_property_info(PropertyInfo(Variant::STRING, "internationalization/locale/test", PROPERTY_HINT_LOCALE_ID, ""));
	ProjectSettings::get_singleton()->set_custom_property_info(PropertyInfo(Variant::STRING, "internationalization/locale/fallback", PROPERTY_HINT_LOCALE_ID, ""));
#endif
}

String TranslationSystem::get_tool_locale() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() || Engine::get_singleton()->is_project_manager_hint()) {
		if (editor_domain->has_translation_for_locale(locale, true)) {
			return locale;
		}
		return "en";
	}
#endif

	Ref<Translation> res;
	int best_score = 0;

	for (const Ref<Translation> &E : main_domain->get_translations()) {
		int score = TranslationSystem::get_singleton()->compare_locales(locale, E->get_locale());
		if (score > 0 && score >= best_score) {
			res = E;
			best_score = score;
			if (score == 10) {
				return locale; // Exact match.
			}
		}
	}
	return res.is_valid() ? res->get_locale() : fallback;
}

bool TranslationSystem::is_pseudolocalization_enabled() const {
	return main_domain->is_pseudolocalization_enabled();
}

void TranslationSystem::set_pseudolocalization_enabled(bool in_enabled) {
	main_domain->set_pseudolocalization_enabled(in_enabled);

	ResourceLoader::reload_translation_remaps();

	if (OS::get_singleton()->get_main_loop()) {
		OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_TRANSLATION_CHANGED);
	}
}

void TranslationSystem::reload_pseudolocalization() {
	main_domain->set_pseudolocalization_accents_enabled(GET_PROJECT_SETTING("internationalization/pseudolocalization/replace_with_accents"));
	main_domain->set_pseudolocalization_double_vowels_enabled(GET_PROJECT_SETTING("internationalization/pseudolocalization/double_vowels"));
	main_domain->set_pseudolocalization_fake_bidi_enabled(GET_PROJECT_SETTING("internationalization/pseudolocalization/fake_bidi"));
	main_domain->set_pseudolocalization_override_enabled(GET_PROJECT_SETTING("internationalization/pseudolocalization/override"));
	main_domain->set_pseudolocalization_expansion_ratio(GET_PROJECT_SETTING("internationalization/pseudolocalization/expansion_ratio"));
	main_domain->set_pseudolocalization_prefix(GET_PROJECT_SETTING("internationalization/pseudolocalization/prefix"));
	main_domain->set_pseudolocalization_suffix(GET_PROJECT_SETTING("internationalization/pseudolocalization/suffix"));
	main_domain->set_pseudolocalization_skip_placeholders_enabled(GET_PROJECT_SETTING("internationalization/pseudolocalization/skip_placeholders"));

	ResourceLoader::reload_translation_remaps();

	if (OS::get_singleton()->get_main_loop()) {
		OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_TRANSLATION_CHANGED);
	}
}

StringName TranslationSystem::pseudolocalize(const StringName &in_message) const {
	return main_domain->pseudolocalize(in_message);
}

#ifdef TOOLS_ENABLED
void TranslationSystem::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		HashMap<String, String> *target_hash_map = nullptr;
		if (pf == "get_language_name") {
			target_hash_map = &language_map;
		} else if (pf == "get_script_name") {
			target_hash_map = &script_map;
		} else if (pf == "get_country_name") {
			target_hash_map = &country_name_map;
		}

		if (target_hash_map) {
			for (const KeyValue<String, String> &E : *target_hash_map) {
				out_options->push_back(E.key.quote());
			}
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif // TOOLS_ENABLED

void TranslationSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_locale", "locale"), &TranslationSystem::set_locale);
	ClassRegistry::bind_method(D_METHOD("get_locale"), &TranslationSystem::get_locale);
	ClassRegistry::bind_method(D_METHOD("get_tool_locale"), &TranslationSystem::get_tool_locale);

	ClassRegistry::bind_method(D_METHOD("compare_locales", "locale_a", "locale_b"), &TranslationSystem::compare_locales);
	ClassRegistry::bind_method(D_METHOD("standardize_locale", "locale", "add_defaults"), &TranslationSystem::standardize_locale, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("get_all_languages"), &TranslationSystem::get_all_languages);
	ClassRegistry::bind_method(D_METHOD("get_language_name", "language"), &TranslationSystem::get_language_name);

	ClassRegistry::bind_method(D_METHOD("get_all_scripts"), &TranslationSystem::get_all_scripts);
	ClassRegistry::bind_method(D_METHOD("get_script_name", "script"), &TranslationSystem::get_script_name);

	ClassRegistry::bind_method(D_METHOD("get_all_countries"), &TranslationSystem::get_all_countries);
	ClassRegistry::bind_method(D_METHOD("get_country_name", "country"), &TranslationSystem::get_country_name);

	ClassRegistry::bind_method(D_METHOD("get_locale_name", "locale"), &TranslationSystem::get_locale_name);
	ClassRegistry::bind_method(D_METHOD("get_plural_rules", "locale"), &TranslationSystem::get_plural_rules);

	ClassRegistry::bind_method(D_METHOD("translate", "message", "context"), &TranslationSystem::translate, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("translate_plural", "message", "plural_message", "n", "context"), &TranslationSystem::translate_plural, DEFVAL(StringName()));

	ClassRegistry::bind_method(D_METHOD("add_translation", "translation"), &TranslationSystem::add_translation);
	ClassRegistry::bind_method(D_METHOD("remove_translation", "translation"), &TranslationSystem::remove_translation);

	ClassRegistry::bind_method(D_METHOD("get_translations"), &TranslationSystem::get_translations);
	ClassRegistry::bind_method(D_METHOD("find_translations", "locale", "exact"), &TranslationSystem::find_translations);
	ClassRegistry::bind_method(D_METHOD("has_translation_for_locale", "locale", "exact"), &TranslationSystem::has_translation_for_locale);
	ClassRegistry::bind_method(D_METHOD("has_translation", "translation"), &TranslationSystem::has_translation);

	ClassRegistry::bind_method(D_METHOD("has_domain", "domain"), &TranslationSystem::has_domain);
	ClassRegistry::bind_method(D_METHOD("get_or_add_domain", "domain"), &TranslationSystem::get_or_add_domain);
	ClassRegistry::bind_method(D_METHOD("remove_domain", "domain"), &TranslationSystem::remove_domain);

	ClassRegistry::bind_method(D_METHOD("clear"), &TranslationSystem::clear);

	ClassRegistry::bind_method(D_METHOD("get_loaded_locales"), &TranslationSystem::get_loaded_locales);

	ClassRegistry::bind_method(D_METHOD("format_number", "number", "locale"), &TranslationSystem::format_number);
	ClassRegistry::bind_method(D_METHOD("get_percent_sign", "locale"), &TranslationSystem::get_percent_sign);
	ClassRegistry::bind_method(D_METHOD("parse_number", "number", "locale"), &TranslationSystem::parse_number);

	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_enabled"), &TranslationSystem::is_pseudolocalization_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_enabled", "enabled"), &TranslationSystem::set_pseudolocalization_enabled);
	ClassRegistry::bind_method(D_METHOD("reload_pseudolocalization"), &TranslationSystem::reload_pseudolocalization);
	ClassRegistry::bind_method(D_METHOD("pseudolocalize", "message"), &TranslationSystem::pseudolocalize);
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_enabled"), "set_pseudolocalization_enabled", "is_pseudolocalization_enabled");
}

void TranslationSystem::load_project_translations(Ref<TranslationDomain> in_domain) {
	ASSERT_IN_DEV_BUILD(in_domain.is_valid());

	in_domain->clear();
	const String prop = "internationalization/locale/translations";
	if (!ProjectSettings::get_singleton()->has_setting(prop)) {
		return;
	}
	const Vector<String> &translations = GET_PROJECT_SETTING(prop);
	for (const String &path : translations) {
		Ref<Translation> tr = ResourceLoader::load(path);
		if (tr.is_valid()) {
			in_domain->add_translation(tr);
		}
	}
}

TranslationSystem::TranslationSystem() {
	singleton = this;

	main_domain.instantiate();

#ifdef TOOLS_ENABLED
	editor_domain = get_or_add_domain("orblit.editor");
	property_domain = get_or_add_domain("orblit.properties");
	doc_domain = get_or_add_domain("orblit.documentation");
#endif // TOOLS_ENABLED

	init_locale_info();
}
