/**************************************************************************/
/*  translation.cpp                                                       */

#include "translation.h"

#include "core/object/class_registry.h"
#include "core/os/thread.h"
#include "core/string/plural_rules.h"
#include "core/string/translation_system.h"

void _check_for_incompatibility(const String &in_msgctxt, const String &in_msgid) {
	// Gettext PO and MO files use an empty untranslated string without context
	// to store metadata.
	if (in_msgctxt.is_empty() && in_msgid.is_empty()) {
		PRINT_WARNING("Both context and the untranslated string are empty. This may cause issues with the translation system and external tools.");
	}

	// The EOT character (0x04) is used as a separator between context and
	// untranslated string in the MO file format. This convention is also used
	// by `get_message_list()`.
	//
	// It's unusual to have this character in the context or untranslated
	// string. But it doesn't do any harm as long as you are aware of this when
	// using the relevant APIs and tools.
	if (in_msgctxt.contains_char(0x04)) {
		PRINT_WARNING(vformat("Found EOT character (0x04) within context '%s'. This may cause issues with the translation system and external tools.", in_msgctxt));
	}
	if (in_msgid.contains_char(0x04)) {
		PRINT_WARNING(vformat("Found EOT character (0x04) within untranslated string '%s'. This may cause issues with the translation system and external tools.", in_msgid));
	}
}

Dictionary Translation::_get_messages() const {
	Dictionary d;
	for (const KeyValue<MessageKey, Vector<StringName>> &E : translation_map) {
		const Array &storage_key = { E.key.msgctxt, E.key.msgid };

		Array storage_value;
		storage_value.resize(E.value.size());
		for (int i = 0; i < E.value.size(); i++) {
			storage_value[i] = E.value[i];
		}
		d[storage_key] = storage_value;
	}
	return d;
}

void Translation::_set_messages(const Dictionary &in_messages) {
	translation_map.clear();

	for (const KeyValue<Variant, Variant> &kv : in_messages) {
		switch (kv.key.get_type()) {
			// Old version, no context or plural support.
			case Variant::STRING:
			case Variant::STRING_NAME: {
				const MessageKey msg_key = { StringName(), kv.key };
				_check_for_incompatibility(msg_key.msgctxt, msg_key.msgid);
				translation_map[msg_key] = { kv.value };
			} break;

			// Current version.
			case Variant::ARRAY: {
				const Array &storage_key = kv.key;
				const MessageKey msg_key = { storage_key[0], storage_key[1] };

				const Array &storage_value = kv.value;
				CONTINUE_IF_MSG(storage_value.is_empty(), vformat("No translated strings for untranslated string '%s' with context '%s'.", msg_key.msgid, msg_key.msgctxt));

				Vector<StringName> msgstrs;
				msgstrs.resize(storage_value.size());
				for (int i = 0; i < storage_value.size(); i++) {
					msgstrs.write[i] = storage_value[i];
				}

				_check_for_incompatibility(msg_key.msgctxt, msg_key.msgid);
				translation_map[msg_key] = msgstrs;
			} break;

			default: {
				PRINT_WARNING(vformat("Invalid key type in messages dictionary: %s.", Variant::get_type_name(kv.key.get_type())));
				continue;
			}
		}
	}
}

Vector<String> Translation::_get_message_list() const {
	List<StringName> msgstrs;
	get_message_list(&msgstrs);

	Vector<String> keys;
	keys.resize(msgstrs.size());
	int idx = 0;
	for (const StringName &msgstr : msgstrs) {
		keys.write[idx++] = msgstr;
	}
	return keys;
}

Vector<String> Translation::get_translated_message_list() const {
	Vector<String> msgstrs;
	for (const KeyValue<MessageKey, Vector<StringName>> &E : translation_map) {
		for (const StringName &msgstr : E.value) {
			msgstrs.push_back(msgstr);
		}
	}
	return msgstrs;
}

void Translation::set_locale(const String &in_locale) {
	locale = TranslationSystem::get_singleton()->standardize_locale(in_locale);

	if (plural_rules_cache && plural_rules_override.is_empty()) {
		heap_delete(plural_rules_cache);
		plural_rules_cache = nullptr;
	}
}

void Translation::add_message(const StringName &in_src_text, const StringName &in_xlated_text, const StringName &in_context_arg) {
	_check_for_incompatibility(in_context_arg, in_src_text);
	translation_map[{ in_context_arg, in_src_text }] = { in_xlated_text };
}

void Translation::add_plural_message(const StringName &in_src_text, const Vector<String> &in_plural_xlated_texts, const StringName &in_context_arg) {
	RETURN_IF_MSG(in_plural_xlated_texts.is_empty(), "Parameter vector p_plural_xlated_texts passed in is empty.");

	Vector<StringName> msgstrs;
	msgstrs.resize(in_plural_xlated_texts.size());
	for (int i = 0; i < in_plural_xlated_texts.size(); i++) {
		msgstrs.write[i] = in_plural_xlated_texts[i];
	}

	_check_for_incompatibility(in_context_arg, in_src_text);
	translation_map[{ in_context_arg, in_src_text }] = msgstrs;
}

StringName Translation::get_message(const StringName &in_src_text, const StringName &in_context_arg) const {
	StringName ret;
	if (ORBLIT_VIRTUAL_CALL(_get_message, in_src_text, in_context_arg, ret)) {
		return ret;
	}

	const Vector<StringName> *msgstrs = translation_map.getptr({ in_context_arg, in_src_text });
	if (msgstrs == nullptr) {
		return StringName();
	}

	ASSERT_IN_DEV_BUILD(!msgstrs->is_empty()); // Should be prevented when adding messages.
	return msgstrs->get(0);
}

StringName Translation::get_plural_message(const StringName &in_src_text, const StringName &in_plural_text, int in_n, const StringName &in_context_arg) const {
	StringName ret;
	if (ORBLIT_VIRTUAL_CALL(_get_plural_message, in_src_text, in_plural_text, in_n, in_context_arg, ret)) {
		return ret;
	}

	RETURN_VALUE_IF_MSG(in_n < 0, StringName(), "N passed into translation to get a plural message should not be negative. For negative numbers, use singular translation please. Search \"gettext PO Plural Forms\" online for details on translating negative numbers.");

	const Vector<StringName> *msgstrs = translation_map.getptr({ in_context_arg, in_src_text });
	if (msgstrs == nullptr) {
		return StringName();
	}

	const int index = _get_plural_rules()->evaluate(in_n);
	RETURN_VALUE_IF_BAD_INDEX_MSG(index, msgstrs->size(), StringName(), "Plural index returned or number of plural translations is not valid.");
	return msgstrs->get(index);
}

void Translation::erase_message(const StringName &in_src_text, const StringName &in_context_arg) {
	translation_map.erase({ in_context_arg, in_src_text });
}

void Translation::get_message_list(List<StringName> *out_messages) const {
	for (const KeyValue<MessageKey, Vector<StringName>> &E : translation_map) {
		if (E.key.msgctxt.is_empty()) {
			out_messages->push_back(E.key.msgid);
		} else {
			// Separated by the EOT character. Compatible with the MO file format.
			out_messages->push_back(vformat("%s\x04%s", E.key.msgctxt, E.key.msgid));
		}
	}
}

int Translation::get_message_count() const {
	return translation_map.size();
}

PluralRules *Translation::_get_plural_rules() const {
	if (plural_rules_cache) {
		return plural_rules_cache;
	}

	if (!plural_rules_override.is_empty()) {
		plural_rules_cache = PluralRules::parse(plural_rules_override);
	}

	if (!plural_rules_cache) {
		// Locale's default plural rules.
		const String &default_rule = TranslationSystem::get_singleton()->get_plural_rules(locale);
		if (!default_rule.is_empty()) {
			plural_rules_cache = PluralRules::parse(default_rule);
		}

		// Use English plural rules as a fallback.
		if (!plural_rules_cache) {
			plural_rules_cache = PluralRules::parse("nplurals=2; plural=(n != 1);");
		}
	}

	ASSERT_IN_DEV_BUILD(plural_rules_cache != nullptr);
	return plural_rules_cache;
}

void Translation::set_plural_rules_override(const String &in_rules) {
	plural_rules_override = in_rules;
	if (plural_rules_cache) {
		heap_delete(plural_rules_cache);
		plural_rules_cache = nullptr;
	}
}

String Translation::get_plural_rules_override() const {
	return plural_rules_override;
}

int Translation::get_nplurals() const {
	return _get_plural_rules()->get_nplurals();
}

void Translation::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_locale", "locale"), &Translation::set_locale);
	ClassRegistry::bind_method(D_METHOD("get_locale"), &Translation::get_locale);
	ClassRegistry::bind_method(D_METHOD("add_message", "src_message", "xlated_message", "context"), &Translation::add_message, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("add_plural_message", "src_message", "xlated_messages", "context"), &Translation::add_plural_message, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_message", "src_message", "context"), &Translation::get_message, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_plural_message", "src_message", "src_plural_message", "n", "context"), &Translation::get_plural_message, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("erase_message", "src_message", "context"), &Translation::erase_message, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_message_list"), &Translation::_get_message_list);
	ClassRegistry::bind_method(D_METHOD("get_translated_message_list"), &Translation::get_translated_message_list);
	ClassRegistry::bind_method(D_METHOD("get_message_count"), &Translation::get_message_count);
	ClassRegistry::bind_method(D_METHOD("_set_messages", "messages"), &Translation::_set_messages);
	ClassRegistry::bind_method(D_METHOD("_get_messages"), &Translation::_get_messages);
	ClassRegistry::bind_method(D_METHOD("set_plural_rules_override", "rules"), &Translation::set_plural_rules_override);
	ClassRegistry::bind_method(D_METHOD("get_plural_rules_override"), &Translation::get_plural_rules_override);

	ORBLIT_VIRTUAL_BIND(_get_plural_message, "src_message", "src_plural_message", "n", "context");
	ORBLIT_VIRTUAL_BIND(_get_message, "src_message", "context");

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "messages", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_messages", "_get_messages");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "locale", PROPERTY_HINT_LOCALE_ID), "set_locale", "get_locale");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "plural_rules_override"), "set_plural_rules_override", "get_plural_rules_override");
}

Translation::~Translation() {
	if (plural_rules_cache) {
		heap_delete(plural_rules_cache);
		plural_rules_cache = nullptr;
	}
}
