/**************************************************************************/
/*  ai_tool.h                                                             */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

#include <functional>

// What a tool does decides how a batch treats it and what a client is told about it.
enum class AiKind {
	// Answers a question and changes nothing.
	READ,
	// Changes the open scene. The whole call is one undo step.
	EDIT,
	// Changes a graph script, which keeps its own history.
	GRAPH,
	// Writes a file, which undo cannot bring back.
	WRITES_FILE,
	// Runs a program or acts on the editor itself. Undo does not cover it.
	RUN,
};

// Starts the name of every undo step a tool makes, which tells those steps from the person's own.
inline constexpr const char *AI_STEP_PREFIX = "AI: ";

// A tool answers with a value, or with a code and words that say what to change.
class AiResult {
	bool failed = false;
	Variant value;
	String code;
	String message;

public:
	static AiResult ok(const Variant &in_value = Dictionary());
	static AiResult fail(const String &in_code_arg, const String &in_message);

	bool is_error() const { return failed; }
	const Variant &get_value() const { return value; }
	const String &get_code() const { return code; }
	const String &get_message() const { return message; }
	// The JSON a client reads: the value, or an object with the code and the message. A picture the value holds is left
	// out, so a reader does not take a screenful of base64 for words.
	String get_text() const;
	// The picture a tool answers under "image", with its mime_type and its data as base64. Empty when there is none.
	Dictionary get_picture() const;
};

// One argument of a tool, which is also its entry in the tool's JSON schema.
class AiArg {
public:
	enum Type {
		TEXT,
		WHOLE,
		NUMBER,
		FLAG,
		OBJECT,
		ARRAY,
		// Any value but null. The schema names no type, so a client may send a number or a flag as it is.
		ANY,
	};

private:
	String name;
	Type type = TEXT;
	String description;
	bool optional_argument = false;
	Vector<String> choices;
	Dictionary items;

	AiArg(const String &in_name_arg, Type in_type_arg, const String &in_description) :
			name(in_name_arg), type(in_type_arg), description(in_description) {}

public:
	static AiArg text(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, TEXT, in_description); }
	static AiArg whole(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, WHOLE, in_description); }
	static AiArg number(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, NUMBER, in_description); }
	static AiArg flag(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, FLAG, in_description); }
	static AiArg object(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, OBJECT, in_description); }
	static AiArg array(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, ARRAY, in_description); }
	static AiArg any(const String &in_name_arg, const String &in_description) { return AiArg(in_name_arg, ANY, in_description); }

	AiArg optional() const;
	AiArg with_choices(const Vector<String> &in_choices) const;
	// The JSON schema of each entry of an array argument.
	AiArg with_items(const Dictionary &in_items) const;

	const String &get_name() const { return name; }
	bool is_optional() const { return optional_argument; }
	Dictionary get_schema() const;
	// An empty string when the value fits, else the words that name the argument and what it takes.
	String get_problem(const Variant &in_value) const;
};

// The arguments of one call. The catalog checks them against the schema first, so a getter finds a value of the declared type.
class AiArgs {
	Dictionary values;

public:
	explicit AiArgs(const Dictionary &in_values_arg) :
			values(in_values_arg) {}

	bool has(const String &in_name_arg) const;
	String get_text(const String &in_name_arg, const String &in_default = String()) const;
	int get_whole(const String &in_name_arg, int in_default = 0) const;
	double get_number(const String &in_name_arg, double in_default = 0.0) const;
	bool get_flag(const String &in_name_arg, bool in_default = false) const;
	Dictionary get_object(const String &in_name_arg) const;
	Array get_array(const String &in_name_arg) const;
	Variant get_raw(const String &in_name_arg) const;
};

struct AiTool {
	String name;
	String description;
	Vector<AiArg> args;
	AiKind kind = AiKind::READ;
	std::function<AiResult(const AiArgs &)> run;
	// Runs a program apart from the editor and may take seconds. A batch refuses it.
	bool slow = false;

	// The JSON schema of the arguments. A list of required names is left out when none is required.
	Dictionary get_schema() const;
	// The first problem with the arguments, as a bad_argument failure, or a success when they fit.
	AiResult check(const Dictionary &in_args) const;
};
