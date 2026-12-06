/**************************************************************************/
/*  ai_memory_store.h                                                     */

#pragma once

#ifdef TOOLS_ENABLED

#include "core/containers/hash_map.h"
#include "editor/ai/ai_chat_settings.h"

// An in-memory store for the keys, the choice and the link, so a test never touches the editor settings.
class AiMemoryStore {
	HashMap<String, String> values;

public:
	AiStore get_store() {
		AiStore store;
		store.get = [this](const String &p_key) { return values.has(p_key) ? values[p_key] : String(); };
		store.set = [this](const String &p_key, const String &p_value) {
			if (p_value.is_empty()) {
				values.erase(p_key);
			} else {
				values[p_key] = p_value;
			}
			return OK;
		};
		return store;
	}

	bool has(const String &p_key) const { return values.has(p_key); }
};

#endif // TOOLS_ENABLED
