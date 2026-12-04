/**************************************************************************/
/*  translation_domain.cpp                                                */

#include "translation_domain.h"

#include "core/object/class_registry.h"
#include "core/string/translation.h"
#include "core/string/translation_system.h"
#include "core/variant/typed_array.h"

struct _character_accent_pair {
	const char32_t character;
	const char32_t *accented_character;
};

static _character_accent_pair _character_to_accented[] = {
	{ 'A', U"Å" },
	{ 'B', U"ß" },
	{ 'C', U"Ç" },
	{ 'D', U"Ð" },
	{ 'E', U"É" },
	{ 'F', U"F́" },
	{ 'G', U"Ĝ" },
	{ 'H', U"Ĥ" },
	{ 'I', U"Ĩ" },
	{ 'J', U"Ĵ" },
	{ 'K', U"ĸ" },
	{ 'L', U"Ł" },
	{ 'M', U"Ḿ" },
	{ 'N', U"й" },
	{ 'O', U"Ö" },
	{ 'P', U"Ṕ" },
	{ 'Q', U"Q́" },
	{ 'R', U"Ř" },
	{ 'S', U"Ŝ" },
	{ 'T', U"Ŧ" },
	{ 'U', U"Ũ" },
	{ 'V', U"Ṽ" },
	{ 'W', U"Ŵ" },
	{ 'X', U"X́" },
	{ 'Y', U"Ÿ" },
	{ 'Z', U"Ž" },
	{ 'a', U"á" },
	{ 'b', U"ḅ" },
	{ 'c', U"ć" },
	{ 'd', U"d́" },
	{ 'e', U"é" },
	{ 'f', U"f́" },
	{ 'g', U"ǵ" },
	{ 'h', U"h̀" },
	{ 'i', U"í" },
	{ 'j', U"ǰ" },
	{ 'k', U"ḱ" },
	{ 'l', U"ł" },
	{ 'm', U"m̀" },
	{ 'n', U"ή" },
	{ 'o', U"ô" },
	{ 'p', U"ṕ" },
	{ 'q', U"q́" },
	{ 'r', U"ŕ" },
	{ 's', U"š" },
	{ 't', U"ŧ" },
	{ 'u', U"ü" },
	{ 'v', U"ṽ" },
	{ 'w', U"ŵ" },
	{ 'x', U"x́" },
	{ 'y', U"ý" },
	{ 'z', U"ź" },
};

String TranslationDomain::_get_override_string(const String &in_message) const {
	String res;
	for (int i = 0; i < in_message.length(); i++) {
		if (pseudolocalization.skip_placeholders_enabled && _is_placeholder(in_message, i)) {
			res += in_message[i];
			res += in_message[i + 1];
			i++;
			continue;
		}
		res += '*';
	}
	return res;
}

String TranslationDomain::_double_vowels(const String &in_message) const {
	String res;
	for (int i = 0; i < in_message.length(); i++) {
		if (pseudolocalization.skip_placeholders_enabled && _is_placeholder(in_message, i)) {
			res += in_message[i];
			res += in_message[i + 1];
			i++;
			continue;
		}
		res += in_message[i];
		if (in_message[i] == 'a' || in_message[i] == 'e' || in_message[i] == 'i' || in_message[i] == 'o' || in_message[i] == 'u' ||
				in_message[i] == 'A' || in_message[i] == 'E' || in_message[i] == 'I' || in_message[i] == 'O' || in_message[i] == 'U') {
			res += in_message[i];
		}
	}
	return res;
}

String TranslationDomain::_replace_with_accented_string(const String &in_message) const {
	String res;
	for (int i = 0; i < in_message.length(); i++) {
		if (pseudolocalization.skip_placeholders_enabled && _is_placeholder(in_message, i)) {
			res += in_message[i];
			res += in_message[i + 1];
			i++;
			continue;
		}
		const char32_t *accented = _get_accented_version(in_message[i]);
		if (accented) {
			res += accented;
		} else {
			res += in_message[i];
		}
	}
	return res;
}

String TranslationDomain::_wrap_with_fakebidi_characters(const String &in_message) const {
	String res;
	char32_t fakebidiprefix = U'\u202e';
	char32_t fakebidisuffix = U'\u202c';
	res += fakebidiprefix;
	// The fake bidi unicode gets popped at every newline so pushing it back at every newline.
	for (int i = 0; i < in_message.length(); i++) {
		if (in_message[i] == '\n') {
			res += fakebidisuffix;
			res += in_message[i];
			res += fakebidiprefix;
		} else if (pseudolocalization.skip_placeholders_enabled && _is_placeholder(in_message, i)) {
			res += fakebidisuffix;
			res += in_message[i];
			res += in_message[i + 1];
			res += fakebidiprefix;
			i++;
		} else {
			res += in_message[i];
		}
	}
	res += fakebidisuffix;
	return res;
}

String TranslationDomain::_add_padding(const String &in_message, int in_length_arg) const {
	String underscores = String("_").repeat(in_length_arg * pseudolocalization.expansion_ratio / 2);
	String prefix = pseudolocalization.prefix + underscores;
	String suffix = underscores + pseudolocalization.suffix;

	return prefix + in_message + suffix;
}

const char32_t *TranslationDomain::_get_accented_version(char32_t in_character) const {
	if (!is_ascii_alphabet_char(in_character)) {
		return nullptr;
	}

	for (unsigned int i = 0; i < std_size(_character_to_accented); i++) {
		if (_character_to_accented[i].character == in_character) {
			return _character_to_accented[i].accented_character;
		}
	}

	return nullptr;
}

bool TranslationDomain::_is_placeholder(const String &in_message, int in_index) const {
	return in_index < in_message.length() - 1 && in_message[in_index] == '%' &&
			(in_message[in_index + 1] == 's' || in_message[in_index + 1] == 'c' || in_message[in_index + 1] == 'd' ||
					in_message[in_index + 1] == 'o' || in_message[in_index + 1] == 'x' || in_message[in_index + 1] == 'X' || in_message[in_index + 1] == 'f');
}

StringName TranslationDomain::get_message_from_translations(const String &in_locale, const StringName &in_message, const StringName &in_context_arg) const {
	StringName res;
	int best_score = 0;

	for (const Ref<Translation> &E : translations) {
		int score = TranslationSystem::get_singleton()->compare_locales(in_locale, E->get_locale());
		if (score > 0 && score >= best_score) {
			const StringName r = E->get_message(in_message, in_context_arg);
			if (!r) {
				continue;
			}
			res = r;
			best_score = score;
			if (score == 10) {
				break; // Exact match, skip the rest.
			}
		}
	}

	return res;
}

StringName TranslationDomain::get_message_from_translations(const String &in_locale, const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg) const {
	StringName res;
	int best_score = 0;

	for (const Ref<Translation> &E : translations) {
		int score = TranslationSystem::get_singleton()->compare_locales(in_locale, E->get_locale());
		if (score > 0 && score >= best_score) {
			const StringName r = E->get_plural_message(in_message, in_message_plural, in_n, in_context_arg);
			if (!r) {
				continue;
			}
			res = r;
			best_score = score;
			if (score == 10) {
				break; // Exact match, skip the rest.
			}
		}
	}

	return res;
}

PackedStringArray TranslationDomain::get_loaded_locales() const {
	PackedStringArray locales;
	for (const Ref<Translation> &E : translations) {
		const String &locale = E->get_locale();
		if (!locales.has(locale)) {
			locales.push_back(locale);
		}
	}
	return locales;
}

void TranslationDomain::add_translation(const Ref<Translation> &in_translation) {
	RETURN_IF_MSG(in_translation.is_null(), "Invalid translation provided.");
	translations.insert(in_translation);
}

void TranslationDomain::remove_translation(const Ref<Translation> &in_translation) {
	translations.erase(in_translation);
}

void TranslationDomain::clear() {
	translations.clear();
}

const HashSet<Ref<Translation>> TranslationDomain::get_translations() const {
	return HashSet<Ref<Translation>>(translations);
}

HashSet<Ref<Translation>> TranslationDomain::find_translations(const String &in_locale, bool in_exact) const {
	HashSet<Ref<Translation>> res;
	if (in_exact) {
		for (const Ref<Translation> &E : translations) {
			if (E->get_locale() == in_locale) {
				res.insert(E);
			}
		}
	} else {
		for (const Ref<Translation> &E : translations) {
			if (TranslationSystem::get_singleton()->compare_locales(in_locale, E->get_locale()) > 0) {
				res.insert(E);
			}
		}
	}
	return res;
}

bool TranslationDomain::has_translation(const Ref<Translation> &in_translation) const {
	return translations.has(in_translation);
}

bool TranslationDomain::has_translation_for_locale(const String &in_locale, bool in_exact) const {
	if (in_exact) {
		for (const Ref<Translation> &E : translations) {
			if (E->get_locale() == in_locale) {
				return true;
			}
		}
	} else {
		for (const Ref<Translation> &E : translations) {
			if (TranslationSystem::get_singleton()->compare_locales(in_locale, E->get_locale()) > 0) {
				return true;
			}
		}
	}
	return false;
}

TypedArray<Translation> TranslationDomain::get_translations_bind() const {
	TypedArray<Translation> res;
	res.reserve(translations.size());
	for (const Ref<Translation> &E : translations) {
		res.push_back(E);
	}
	return res;
}

TypedArray<Translation> TranslationDomain::find_translations_bind(const String &in_locale, bool in_exact) const {
	const HashSet<Ref<Translation>> &found = find_translations(in_locale, in_exact);

	TypedArray<Translation> res;
	res.reserve(found.size());
	for (const Ref<Translation> &E : found) {
		res.push_back(E);
	}
	return res;
}

StringName TranslationDomain::translate(const StringName &in_message, const StringName &in_context_arg) const {
	if (!enabled) {
		return in_message;
	}

	const String &locale = locale_override.is_empty() ? TranslationSystem::get_singleton()->get_locale() : locale_override;
	StringName res = get_message_from_translations(locale, in_message, in_context_arg);

	const String &fallback = TranslationSystem::get_singleton()->get_fallback_locale();
	if (!res && fallback.length() >= 2) {
		res = get_message_from_translations(fallback, in_message, in_context_arg);
	}

	if (!res) {
		return pseudolocalization.enabled ? pseudolocalize(in_message) : in_message;
	}
	return pseudolocalization.enabled ? pseudolocalize(res) : res;
}

StringName TranslationDomain::translate_plural(const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg) const {
	if (!enabled) {
		return in_n == 1 ? in_message : in_message_plural;
	}

	const String &locale = locale_override.is_empty() ? TranslationSystem::get_singleton()->get_locale() : locale_override;
	StringName res = get_message_from_translations(locale, in_message, in_message_plural, in_n, in_context_arg);

	const String &fallback = TranslationSystem::get_singleton()->get_fallback_locale();
	if (!res && fallback.length() >= 2) {
		res = get_message_from_translations(fallback, in_message, in_message_plural, in_n, in_context_arg);
	}

	if (!res) {
		if (in_n == 1) {
			return in_message;
		}
		return in_message_plural;
	}
	return res;
}

String TranslationDomain::get_locale_override() const {
	return locale_override;
}

void TranslationDomain::set_locale_override(const String &in_locale) {
	locale_override = in_locale.is_empty() ? in_locale : TranslationSystem::get_singleton()->standardize_locale(in_locale);
}

bool TranslationDomain::is_enabled() const {
	return enabled;
}

void TranslationDomain::set_enabled(bool in_enabled) {
	enabled = in_enabled;
}

bool TranslationDomain::is_pseudolocalization_enabled() const {
	return pseudolocalization.enabled;
}

void TranslationDomain::set_pseudolocalization_enabled(bool in_enabled) {
	pseudolocalization.enabled = in_enabled;
}

bool TranslationDomain::is_pseudolocalization_accents_enabled() const {
	return pseudolocalization.accents_enabled;
}

void TranslationDomain::set_pseudolocalization_accents_enabled(bool in_enabled) {
	pseudolocalization.accents_enabled = in_enabled;
}

bool TranslationDomain::is_pseudolocalization_double_vowels_enabled() const {
	return pseudolocalization.double_vowels_enabled;
}

void TranslationDomain::set_pseudolocalization_double_vowels_enabled(bool in_enabled) {
	pseudolocalization.double_vowels_enabled = in_enabled;
}

bool TranslationDomain::is_pseudolocalization_fake_bidi_enabled() const {
	return pseudolocalization.fake_bidi_enabled;
}

void TranslationDomain::set_pseudolocalization_fake_bidi_enabled(bool in_enabled) {
	pseudolocalization.fake_bidi_enabled = in_enabled;
}

bool TranslationDomain::is_pseudolocalization_override_enabled() const {
	return pseudolocalization.override_enabled;
}

void TranslationDomain::set_pseudolocalization_override_enabled(bool in_enabled) {
	pseudolocalization.override_enabled = in_enabled;
}

bool TranslationDomain::is_pseudolocalization_skip_placeholders_enabled() const {
	return pseudolocalization.skip_placeholders_enabled;
}

void TranslationDomain::set_pseudolocalization_skip_placeholders_enabled(bool in_enabled) {
	pseudolocalization.skip_placeholders_enabled = in_enabled;
}

float TranslationDomain::get_pseudolocalization_expansion_ratio() const {
	return pseudolocalization.expansion_ratio;
}

void TranslationDomain::set_pseudolocalization_expansion_ratio(float in_ratio) {
	pseudolocalization.expansion_ratio = in_ratio;
}

String TranslationDomain::get_pseudolocalization_prefix() const {
	return pseudolocalization.prefix;
}

void TranslationDomain::set_pseudolocalization_prefix(const String &in_prefix) {
	pseudolocalization.prefix = in_prefix;
}

String TranslationDomain::get_pseudolocalization_suffix() const {
	return pseudolocalization.suffix;
}

void TranslationDomain::set_pseudolocalization_suffix(const String &in_suffix) {
	pseudolocalization.suffix = in_suffix;
}

StringName TranslationDomain::pseudolocalize(const StringName &in_message) const {
	if (in_message.is_empty()) {
		return in_message;
	}

	String message = in_message;
	int length = message.length();
	if (pseudolocalization.override_enabled) {
		message = _get_override_string(message);
	}

	if (pseudolocalization.double_vowels_enabled) {
		message = _double_vowels(message);
	}

	if (pseudolocalization.accents_enabled) {
		message = _replace_with_accented_string(message);
	}

	if (pseudolocalization.fake_bidi_enabled) {
		message = _wrap_with_fakebidi_characters(message);
	}

	return _add_padding(message, length);
}

void TranslationDomain::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_translation", "translation"), &TranslationDomain::add_translation);
	ClassRegistry::bind_method(D_METHOD("remove_translation", "translation"), &TranslationDomain::remove_translation);
	ClassRegistry::bind_method(D_METHOD("clear"), &TranslationDomain::clear);
	ClassRegistry::bind_method(D_METHOD("get_translations"), &TranslationDomain::get_translations_bind);
	ClassRegistry::bind_method(D_METHOD("has_translation_for_locale", "locale", "exact"), &TranslationDomain::has_translation_for_locale);
	ClassRegistry::bind_method(D_METHOD("has_translation", "translation"), &TranslationDomain::has_translation);
	ClassRegistry::bind_method(D_METHOD("find_translations", "locale", "exact"), &TranslationDomain::find_translations_bind);
	ClassRegistry::bind_method(D_METHOD("translate", "message", "context"), &TranslationDomain::translate, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("translate_plural", "message", "message_plural", "n", "context"), &TranslationDomain::translate_plural, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_locale_override"), &TranslationDomain::get_locale_override);
	ClassRegistry::bind_method(D_METHOD("set_locale_override", "locale"), &TranslationDomain::set_locale_override);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &TranslationDomain::is_enabled);
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &TranslationDomain::set_enabled);

	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_enabled"), &TranslationDomain::is_pseudolocalization_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_enabled", "enabled"), &TranslationDomain::set_pseudolocalization_enabled);
	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_accents_enabled"), &TranslationDomain::is_pseudolocalization_accents_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_accents_enabled", "enabled"), &TranslationDomain::set_pseudolocalization_accents_enabled);
	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_double_vowels_enabled"), &TranslationDomain::is_pseudolocalization_double_vowels_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_double_vowels_enabled", "enabled"), &TranslationDomain::set_pseudolocalization_double_vowels_enabled);
	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_fake_bidi_enabled"), &TranslationDomain::is_pseudolocalization_fake_bidi_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_fake_bidi_enabled", "enabled"), &TranslationDomain::set_pseudolocalization_fake_bidi_enabled);
	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_override_enabled"), &TranslationDomain::is_pseudolocalization_override_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_override_enabled", "enabled"), &TranslationDomain::set_pseudolocalization_override_enabled);
	ClassRegistry::bind_method(D_METHOD("is_pseudolocalization_skip_placeholders_enabled"), &TranslationDomain::is_pseudolocalization_skip_placeholders_enabled);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_skip_placeholders_enabled", "enabled"), &TranslationDomain::set_pseudolocalization_skip_placeholders_enabled);
	ClassRegistry::bind_method(D_METHOD("get_pseudolocalization_expansion_ratio"), &TranslationDomain::get_pseudolocalization_expansion_ratio);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_expansion_ratio", "ratio"), &TranslationDomain::set_pseudolocalization_expansion_ratio);
	ClassRegistry::bind_method(D_METHOD("get_pseudolocalization_prefix"), &TranslationDomain::get_pseudolocalization_prefix);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_prefix", "prefix"), &TranslationDomain::set_pseudolocalization_prefix);
	ClassRegistry::bind_method(D_METHOD("get_pseudolocalization_suffix"), &TranslationDomain::get_pseudolocalization_suffix);
	ClassRegistry::bind_method(D_METHOD("set_pseudolocalization_suffix", "suffix"), &TranslationDomain::set_pseudolocalization_suffix);
	ClassRegistry::bind_method(D_METHOD("pseudolocalize", "message"), &TranslationDomain::pseudolocalize);

	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_enabled"), "set_pseudolocalization_enabled", "is_pseudolocalization_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_accents_enabled"), "set_pseudolocalization_accents_enabled", "is_pseudolocalization_accents_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_double_vowels_enabled"), "set_pseudolocalization_double_vowels_enabled", "is_pseudolocalization_double_vowels_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_fake_bidi_enabled"), "set_pseudolocalization_fake_bidi_enabled", "is_pseudolocalization_fake_bidi_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_override_enabled"), "set_pseudolocalization_override_enabled", "is_pseudolocalization_override_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::BOOL, "pseudolocalization_skip_placeholders_enabled"), "set_pseudolocalization_skip_placeholders_enabled", "is_pseudolocalization_skip_placeholders_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::Type::FLOAT, "pseudolocalization_expansion_ratio"), "set_pseudolocalization_expansion_ratio", "get_pseudolocalization_expansion_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::Type::STRING, "pseudolocalization_prefix"), "set_pseudolocalization_prefix", "get_pseudolocalization_prefix");
	ADD_PROPERTY(PropertyInfo(Variant::Type::STRING, "pseudolocalization_suffix"), "set_pseudolocalization_suffix", "get_pseudolocalization_suffix");
}
