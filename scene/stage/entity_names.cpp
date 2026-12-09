/**************************************************************************/
/*  entity_names.cpp                                                      */

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

// Numbers unnamed children across the whole process.
static SafeRefCount node_hrcr_count;

void Entity::init_node_hrcr() {
	node_hrcr_count.init(1);
}

StringName Entity::get_name() const {
	return data.name;
}

void Entity::_set_name_nocheck(const StringName &in_name_arg) {
	data.name = in_name_arg;
}

void Entity::set_name(const StringName &in_name_arg) {
	RETURN_IF_MSG(data.tree && !Thread::is_main_thread(), "Changing the name to nodes inside the Stage is only allowed from the main thread. Use `set_name.call_deferred(new_name)`.");
	RETURN_IF(in_name_arg.is_empty());

	const StringName old_name = data.name;
	// The unique name scope is keyed by name, so this entity leaves it and joins again.
	if (data.unique_name_in_owner && data.owner) {
		_release_unique_name_in_owner();
	}

	// Most names are already valid. Keeping the given StringName then saves interning it again.
	const String requested = in_name_arg;
	const String valid = requested.validate_node_name();
	data.name = valid == requested ? in_name_arg : StringName(valid);

	if (data.parent) {
		data.parent->_validate_child_name(this, true);
		const bool success = data.parent->data.children.replace_key(old_name, data.name);
		RETURN_IF_MSG(!success, "Renaming child in hashtable failed, this is a bug.");
	}

	if (data.unique_name_in_owner && data.owner) {
		_acquire_unique_name_in_owner();
	}

	propagate_notification(NOTIFICATION_PATH_RENAMED);

	if (is_inside_stage()) {
		emit_signal(CACHED_NAME("renamed"));
		data.tree->entity_renamed(this);
		data.tree->stage_changed();
	}
}

// The path inside a stage. Outside one, the best name there is, for error messages.
String Entity::get_description(bool in_show_not_in_tree) const {
	if (is_inside_stage()) {
		return String(get_path());
	}

	String description = get_name();
	if (description.is_empty()) {
		description = get_class();
	}
	if (in_show_not_in_tree) {
		description += " (not inside tree)";
	}
	return description;
}

#ifdef TOOLS_ENABLED
// The name `in_child` would end up with here, without renaming it.
String Entity::validate_child_name(Entity *in_child) {
	StringName name = in_child->data.name;
	_generate_serial_child_name(in_child, name);
	return name;
}

String Entity::prevalidate_child_name(Entity *in_child, StringName in_name_arg) {
	_generate_serial_child_name(in_child, in_name_arg);
	return in_name_arg;
}
#endif

String Entity::adjust_name_casing(const String &in_name_arg) {
	switch (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int()) {
		case NAME_CASING_PASCAL_CASE:
			return in_name_arg.to_pascal_case();
		case NAME_CASING_CAMEL_CASE:
			return in_name_arg.to_camel_case();
		case NAME_CASING_SNAKE_CASE:
			return in_name_arg.to_snake_case();
		case NAME_CASING_KEBAB_CASE:
			return in_name_arg.to_kebab_case();
		default:
			return in_name_arg;
	}
}

// The project setting picks one of four separators. Any other value means a space.
String Entity::_get_name_num_separator() {
	static const char *const separators[] = { "", " ", "_", "-" };
	const int choice = GET_PROJECT_SETTING("editor/naming/node_name_num_separator").operator int();
	return choice >= 0 && choice < 4 ? separators[choice] : " ";
}

// "@Class@7" written straight into one buffer. Unnamed children are added in bulk, so no strings are joined.
static String entity_counter_name(const String &in_class, uint32_t in_count) {
	const uint32_t class_length = in_class.length();
	const uint32_t length = 2 + class_length + String::num_characters(in_count);
	char32_t *buffer = (char32_t *)alloca(sizeof(char32_t) * (length + 1));
	buffer[0] = '@';
	memcpy(buffer + 1, in_class.ptr(), sizeof(char32_t) * class_length);
	buffer[class_length + 1] = '@';
	buffer[length] = 0;
	// The count is never zero. Its digits are written last to first.
	uint32_t slot = length;
	for (uint32_t rest = in_count; rest; rest /= 10) {
		buffer[--slot] = '0' + (rest % 10);
	}
	return String(buffer);
}

// A readable name is numbered after its siblings. The fast kind takes the class and a counter, marked with '@'.
void Entity::_validate_child_name(Entity *in_child, bool in_force_human_readable) {
	if (in_force_human_readable) {
		// Readable but slow: it may try many names.
		StringName name = in_child->data.name;
		_generate_serial_child_name(in_child, name);
		in_child->data.name = name;
		return;
	}

	if (in_child->data.name != StringName()) {
		Entity *const *holder = data.children.getptr(in_child->data.name);
		if (!holder || *holder == in_child) {
			return;
		}
	}
	RETURN_IF(!node_hrcr_count.ref());
	in_child->data.name = entity_counter_name(in_child->get_class_name().string(), node_hrcr_count.get());
}

// Adds one to a string of digits and keeps its leading zeros.
static String entity_increment_digits(const String &in_digits) {
	String result = in_digits;
	for (int i = result.length() - 1; i >= 0; i--) {
		if (in_digits[i] != '9') {
			result[i] = in_digits[i] + 1;
			return result;
		}
		result[i] = '0';
	}
	return result.is_empty() ? result : "1" + result;
}

// Digits that end the name and follow the separator are a counter. It is cut off the stem and returned.
static String entity_split_counter(String &out_stem, const String &in_separator) {
	int digits_start = out_stem.length();
	while (digits_start > 0 && is_digit(out_stem[digits_start - 1])) {
		digits_start--;
	}

	const String number = out_stem.substr(digits_start);
	if (number.is_empty() || out_stem.substr(digits_start - in_separator.length(), in_separator.length()) != in_separator) {
		return String();
	}
	out_stem = out_stem.substr(0, digits_start);
	return number;
}

// The first free name like the given one: the same stem with the number counted up.
void Entity::_generate_serial_child_name(const Entity *in_child, StringName &name) const {
	if (name == StringName()) {
		name = in_child->get_class();
	}
	const auto taken = [this, in_child](const StringName &in_candidate) {
		Entity *const *holder = data.children.getptr(in_candidate);
		return holder && *holder != in_child;
	};
	if (!taken(name)) {
		return;
	}

	const String separator = _get_name_num_separator();
	String stem = name;
	String number = entity_split_counter(stem, separator);
	StringName candidate = stem + number;
	while (taken(candidate)) {
		if (number.is_empty()) {
			// The first twin of a bare name is the second of its kind.
			number = "2";
			stem += separator;
		} else {
			number = entity_increment_digits(number);
		}
		candidate = stem + number;
	}
	name = candidate;
}
