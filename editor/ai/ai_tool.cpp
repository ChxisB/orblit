/**************************************************************************/
/*  ai_tool.cpp                                                           */

#include "ai_tool.h"

#include "core/io/json.h"

namespace {

const char *PICTURE_KEY = "image";

const char *_get_type_name(AiArg::Type in_type_arg) {
	switch (in_type_arg) {
		case AiArg::WHOLE:
			return "integer";
		case AiArg::NUMBER:
			return "number";
		case AiArg::FLAG:
			return "boolean";
		case AiArg::OBJECT:
			return "object";
		case AiArg::ARRAY:
			return "array";
		case AiArg::TEXT:
		case AiArg::ANY:
			break;
	}
	return "string";
}

bool _is_whole(const Variant &in_value) {
	return in_value.get_type() == Variant::INT || (in_value.get_type() == Variant::FLOAT && Math::floor(double(in_value)) == double(in_value));
}

} // namespace

AiResult AiResult::ok(const Variant &in_value) {
	AiResult result;
	result.value = in_value;
	return result;
}

AiResult AiResult::fail(const String &in_code_arg, const String &in_message) {
	AiResult result;
	result.failed = true;
	result.code = in_code_arg;
	result.message = in_message;
	return result;
}

String AiResult::get_text() const {
	if (!failed) {
		if (value.get_type() != Variant::DICTIONARY || !Dictionary(value).has(PICTURE_KEY)) {
			return JSON::stringify(value);
		}
		Dictionary words = Dictionary(value).duplicate();
		words.erase(PICTURE_KEY);
		return JSON::stringify(words);
	}
	Dictionary answer;
	answer["error"] = code;
	answer["message"] = message;
	return JSON::stringify(answer);
}

Dictionary AiResult::get_picture() const {
	if (failed || value.get_type() != Variant::DICTIONARY) {
		return Dictionary();
	}
	const Variant picture = Dictionary(value).get(PICTURE_KEY, Variant());
	return picture.get_type() == Variant::DICTIONARY ? Dictionary(picture) : Dictionary();
}

AiArg AiArg::optional() const {
	AiArg copy = *this;
	copy.optional_argument = true;
	return copy;
}

AiArg AiArg::with_choices(const Vector<String> &in_choices) const {
	AiArg copy = *this;
	copy.choices = in_choices;
	return copy;
}

AiArg AiArg::with_items(const Dictionary &in_items) const {
	AiArg copy = *this;
	copy.items = in_items;
	return copy;
}

Dictionary AiArg::get_schema() const {
	Dictionary schema;
	if (type != ANY) {
		schema["type"] = _get_type_name(type);
	}
	schema["description"] = description;
	if (!choices.is_empty()) {
		Array names;
		for (const String &choice : choices) {
			names.push_back(choice);
		}
		schema["enum"] = names;
	}
	if (!items.is_empty()) {
		schema["items"] = items;
	}
	return schema;
}

String AiArg::get_problem(const Variant &in_value) const {
	const bool fits = (type == TEXT && in_value.get_type() == Variant::STRING) ||
			(type == WHOLE && _is_whole(in_value)) ||
			(type == NUMBER && (in_value.get_type() == Variant::FLOAT || in_value.get_type() == Variant::INT)) ||
			(type == FLAG && in_value.get_type() == Variant::BOOL) ||
			(type == OBJECT && in_value.get_type() == Variant::DICTIONARY) ||
			(type == ARRAY && in_value.get_type() == Variant::ARRAY) || type == ANY;
	if (!fits) {
		return vformat("The argument %s must be a %s.", name, _get_type_name(type));
	}
	if (!choices.is_empty() && !choices.has(String(in_value))) {
		return vformat("The argument %s must be one of %s.", name, String(", ").join(choices));
	}
	return String();
}

bool AiArgs::has(const String &in_name_arg) const {
	return values.has(in_name_arg) && values[in_name_arg].get_type() != Variant::NIL;
}

String AiArgs::get_text(const String &in_name_arg, const String &in_default) const {
	return has(in_name_arg) ? String(values[in_name_arg]) : in_default;
}

int AiArgs::get_whole(const String &in_name_arg, int in_default) const {
	return has(in_name_arg) ? int(values[in_name_arg]) : in_default;
}

double AiArgs::get_number(const String &in_name_arg, double in_default) const {
	return has(in_name_arg) ? double(values[in_name_arg]) : in_default;
}

bool AiArgs::get_flag(const String &in_name_arg, bool in_default) const {
	return has(in_name_arg) ? bool(values[in_name_arg]) : in_default;
}

Dictionary AiArgs::get_object(const String &in_name_arg) const {
	return has(in_name_arg) ? Dictionary(values[in_name_arg]) : Dictionary();
}

Array AiArgs::get_array(const String &in_name_arg) const {
	return has(in_name_arg) ? Array(values[in_name_arg]) : Array();
}

Variant AiArgs::get_raw(const String &in_name_arg) const {
	return has(in_name_arg) ? values[in_name_arg] : Variant();
}

Dictionary AiTool::get_schema() const {
	Dictionary properties;
	Array required;
	for (const AiArg &arg : args) {
		properties[arg.get_name()] = arg.get_schema();
		if (!arg.is_optional()) {
			required.push_back(arg.get_name());
		}
	}
	Dictionary schema;
	schema["type"] = "object";
	schema["properties"] = properties;
	if (!required.is_empty()) {
		schema["required"] = required;
	}
	return schema;
}

AiResult AiTool::check(const Dictionary &in_args) const {
	for (const AiArg &arg : args) {
		const bool given = in_args.has(arg.get_name()) && in_args[arg.get_name()].get_type() != Variant::NIL;
		if (!given && !arg.is_optional()) {
			return AiResult::fail("bad_argument", vformat("The argument %s is missing.", arg.get_name()));
		}
		const String problem = given ? arg.get_problem(in_args[arg.get_name()]) : String();
		if (!problem.is_empty()) {
			return AiResult::fail("bad_argument", problem);
		}
	}
	return AiResult::ok();
}
