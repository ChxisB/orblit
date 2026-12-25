/**************************************************************************/
/*  ai_reference_tools.cpp                                                */

#include "ai_reference_tools.h"

#include "editor/ai/ai_catalogue.h"

namespace {

String _sign_arguments(const Vector<DocData::ArgumentDoc> &in_arguments) {
	PackedStringArray parts;
	for (const DocData::ArgumentDoc &argument : in_arguments) {
		String part = argument.name + ": " + argument.type;
		if (!argument.default_value.is_empty()) {
			part += " = " + argument.default_value;
		}
		parts.push_back(part);
	}
	return "(" + String(", ").join(parts) + ")";
}

String _sign(const DocData::MethodDoc &in_method) {
	const String returned = in_method.return_type.is_empty() ? String() : " -> " + in_method.return_type;
	return in_method.name + _sign_arguments(in_method.arguments) + returned;
}

String _sign(const DocData::PropertyDoc &in_property) {
	const String value = in_property.default_value.is_empty() ? String() : " = " + in_property.default_value;
	return in_property.name + ": " + in_property.type + value;
}

String _sign(const DocData::ConstantDoc &in_constant) {
	return in_constant.name + " = " + in_constant.value;
}

// Every signature, or with a filter the matching ones, each with its description.
template <typename T>
Array _list(const Vector<T> &in_entries, const String &in_filter) {
	Array found;
	for (const T &entry : in_entries) {
		if (in_filter.is_empty()) {
			found.push_back(_sign(entry));
		} else if (entry.name.findn(in_filter) >= 0) {
			Dictionary shape;
			shape["signature"] = _sign(entry);
			shape["description"] = entry.description.strip_edges();
			found.push_back(shape);
		}
	}
	return found;
}

} // namespace

AiResult AiReferenceTools::_read(const AiArgs &in_args) const {
	const String name = in_args.get_text("class");
	const DocData::ClassDoc *doc = hooks.find_class(name);
	if (!doc) {
		return AiResult::fail("not_found", vformat("There is no class %s. The classes tool lists them.", name));
	}
	const String filter = in_args.get_text("filter", String());
	Dictionary answer;
	answer["class"] = doc->name;
	answer["inherits"] = doc->inherits;
	if (filter.is_empty()) {
		answer["brief"] = doc->brief_description.strip_edges();
		answer["description"] = doc->description.strip_edges();
	}
	answer["properties"] = _list(doc->properties, filter);
	answer["methods"] = _list(doc->methods, filter);
	answer["signals"] = _list(doc->signals, filter);
	answer["constants"] = _list(doc->constants, filter);
	return AiResult::ok(answer);
}

void AiReferenceTools::add_tools(AiCatalogue &in_catalogue) {
	in_catalogue.add({ "class_reference", "Reads the reference of an engine class: its description, and the signatures of its own properties, methods, signals and constants. Inherited ones are on the class it inherits. With filter, only the members with that in their name, each with its description.", { AiArg::text("class", "The class, such as CharacterBody3D."), AiArg::text("filter", "Part of a member's name.").optional() }, AiKind::READ, [this](const AiArgs &a) { return _read(a); } });
}
