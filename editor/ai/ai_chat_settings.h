/**************************************************************************/
/*  ai_chat_settings.h                                                    */

#pragma once

#include "core/containers/vector.h"
#include "core/error/error_list.h"
#include "core/string/ustring.h"

#include <functional>

// An AI service the chat can talk to: the id the project file holds, its name, the variable that may hold its key
// and the model the chat starts on.
struct AiService {
	String id;
	String name;
	String key_variable;
	String default_model;
};

class AiServices {
public:
	// shortcut: the default models are not checked against each service's own list. Replace one when its service retires it.
	static Vector<AiService> get_all();
	// The service with this id. An id the editor does not know gives the first service.
	static AiService find(const String &in_id_arg);
};

// Where a setting lives. An empty value takes the entry away. The editor wires one store to the user's settings and
// one to the project, and a test wires a map.
struct AiStore {
	std::function<String(const String &in_key)> get;
	std::function<Error(const String &in_key, const String &in_value)> set;
};

// The API keys the person typed, kept per user and never in the project, so a key does not follow a project to
// someone else's machine. A variable fills in for a key that was not typed and is never written anywhere.
class AiKeys {
	AiStore store;
	std::function<String(const String &)> get_environment;

public:
	AiKeys(const AiStore &in_store, const std::function<String(const String &)> &in_get_environment) :
			store(in_store), get_environment(in_get_environment) {}

	// A key has no spaces, so a paste with a trailing newline or a stray space is cleaned.
	static String clean(const String &in_key);

	// The key the person typed for the service, or an empty string. A variable never shows here.
	String get_stored_key(const AiService &in_service) const;
	// The key a request uses: the typed one, else the one in the service's variable, else an empty string.
	String get_key(const AiService &in_service) const;
	// Whether the key in use comes from the service's variable, because none was typed.
	bool is_using_variable(const AiService &in_service) const;

	// An empty key takes the stored one away.
	Error set_key(const AiService &in_service, const String &in_key);
};

// Which service and model this project's chat uses. No key goes here, so a project can be shared with the choice and
// without anything secret.
class AiChoice {
	AiStore store;

public:
	explicit AiChoice(const AiStore &in_store) :
			store(in_store) {}

	// The service the project chose, or the first one when it has not chosen.
	AiService get_service() const;
	// The model the project chose for the service, or the service's own default.
	String get_model(const AiService &in_service) const;

	Error set_service(const AiService &in_service);
	Error set_model(const AiService &in_service, const String &in_model);
};
