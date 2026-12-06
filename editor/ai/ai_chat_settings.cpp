/**************************************************************************/
/*  ai_chat_settings.cpp                                                  */

#include "ai_chat_settings.h"

namespace {

const char *KEY_PREFIX = "key_";
const char *SERVICE_ENTRY = "chat_service";
const char *MODEL_PREFIX = "chat_model_";

} // namespace

Vector<AiService> AiServices::get_all() {
	Vector<AiService> all;
	all.push_back({ "claude", "Claude", "ANTHROPIC_API_KEY", "claude-sonnet-5-5" });
	all.push_back({ "gemini", "Gemini", "GEMINI_API_KEY", "gemini-2.5-pro" });
	all.push_back({ "openai", "OpenAI", "OPENAI_API_KEY", "gpt-5" });
	return all;
}

AiService AiServices::find(const String &p_id) {
	const Vector<AiService> all = get_all();
	for (const AiService &service : all) {
		if (service.id == p_id) {
			return service;
		}
	}
	return all[0];
}

String AiKeys::clean(const String &p_key) {
	String cleaned;
	for (int i = 0; i < p_key.length(); i++) {
		if (!is_whitespace(p_key[i])) {
			cleaned += p_key[i];
		}
	}
	return cleaned;
}

String AiKeys::get_stored_key(const AiService &p_service) const {
	return store.get(KEY_PREFIX + p_service.id);
}

String AiKeys::get_key(const AiService &p_service) const {
	const String stored = get_stored_key(p_service);
	return stored.is_empty() ? get_environment(p_service.key_variable).strip_edges() : stored;
}

bool AiKeys::is_using_variable(const AiService &p_service) const {
	return get_stored_key(p_service).is_empty() && !get_key(p_service).is_empty();
}

Error AiKeys::set_key(const AiService &p_service, const String &p_key) {
	return store.set(KEY_PREFIX + p_service.id, clean(p_key));
}

AiService AiChoice::get_service() const {
	return AiServices::find(store.get(SERVICE_ENTRY));
}

String AiChoice::get_model(const AiService &p_service) const {
	const String model = store.get(MODEL_PREFIX + p_service.id);
	return model.is_empty() ? p_service.default_model : model;
}

Error AiChoice::set_service(const AiService &p_service) {
	return store.set(SERVICE_ENTRY, p_service.id);
}

Error AiChoice::set_model(const AiService &p_service, const String &p_model) {
	// A model id has no spaces, so a paste with a line break cannot reach the project file.
	return store.set(MODEL_PREFIX + p_service.id, AiKeys::clean(p_model));
}
