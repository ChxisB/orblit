/**************************************************************************/
/*  animation_library.cpp                                                 */

#include "animation_library.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/scene_string_names.h"

bool AnimationLibrary::is_valid_animation_name(const String &in_name_arg) {
	return !(in_name_arg.is_empty() || in_name_arg.contains_char('/') || in_name_arg.contains_char(':') || in_name_arg.contains_char(',') || in_name_arg.contains_char('['));
}

bool AnimationLibrary::is_valid_library_name(const String &in_name_arg) {
	return !(in_name_arg.contains_char('/') || in_name_arg.contains_char(':') || in_name_arg.contains_char(',') || in_name_arg.contains_char('['));
}

String AnimationLibrary::validate_library_name(const String &in_name_arg) {
	return in_name_arg.replace_chars("/:,[", '_');
}

Error AnimationLibrary::add_animation(const StringName &in_name_arg, const Ref<Animation> &in_animation) {
	RETURN_VALUE_IF_MSG(!is_valid_animation_name(in_name_arg), ERR_INVALID_PARAMETER, "Invalid animation name: '" + String(in_name_arg) + "'.");
	RETURN_VALUE_IF(in_animation.is_null(), ERR_INVALID_PARAMETER);

	if (animations.has(in_name_arg)) {
		animations[in_name_arg]->disconnect_changed(member_callable(this, &AnimationLibrary::_animation_changed));
		animations.erase(in_name_arg);
		emit_signal(CACHED_NAME("animation_removed"), in_name_arg);
	}

	animations.insert(in_name_arg, in_animation);
	animations[in_name_arg]->connect_changed(member_callable(this, &AnimationLibrary::_animation_changed).bind(in_name_arg));
	emit_signal(CACHED_NAME("animation_added"), in_name_arg);
	notify_property_list_changed();
	return OK;
}

void AnimationLibrary::remove_animation(const StringName &in_name_arg) {
	RETURN_IF_MSG(!animations.has(in_name_arg), vformat("Animation not found: %s.", in_name_arg));

	animations[in_name_arg]->disconnect_changed(member_callable(this, &AnimationLibrary::_animation_changed));
	animations.erase(in_name_arg);
	emit_signal(CACHED_NAME("animation_removed"), in_name_arg);
	notify_property_list_changed();
}

void AnimationLibrary::rename_animation(const StringName &in_name_arg, const StringName &in_new_name) {
	RETURN_IF_MSG(!animations.has(in_name_arg), vformat("Animation not found: %s.", in_name_arg));
	RETURN_IF_MSG(!is_valid_animation_name(in_new_name), "Invalid animation name: '" + String(in_new_name) + "'.");
	RETURN_IF_MSG(animations.has(in_new_name), vformat("Animation name \"%s\" already exists in library.", in_new_name));

	animations[in_name_arg]->disconnect_changed(member_callable(this, &AnimationLibrary::_animation_changed));
	animations[in_name_arg]->connect_changed(member_callable(this, &AnimationLibrary::_animation_changed).bind(in_new_name));
	animations.insert(in_new_name, animations[in_name_arg]);
	animations.erase(in_name_arg);
	emit_signal(CACHED_NAME("animation_renamed"), in_name_arg, in_new_name);
}

bool AnimationLibrary::has_animation(const StringName &in_name_arg) const {
	return animations.has(in_name_arg);
}

Ref<Animation> AnimationLibrary::get_animation(const StringName &in_name_arg) const {
	RETURN_VALUE_IF_MSG(!animations.has(in_name_arg), Ref<Animation>(), vformat("Animation not found: \"%s\".", in_name_arg));

	return animations[in_name_arg];
}

TypedArray<StringName> AnimationLibrary::_get_animation_list() const {
	TypedArray<StringName> ret;
	LocalVector<StringName> names;
	get_animation_list(&names);
	for (const StringName &K : names) {
		ret.push_back(K);
	}
	return ret;
}

void AnimationLibrary::_animation_changed(const StringName &in_name_arg) {
	emit_signal(SCENE_NAME(animation_changed), in_name_arg);
}

void AnimationLibrary::get_animation_list(LocalVector<StringName> *in_animations) const {
	LocalVector<StringName> anims;

	for (const KeyValue<StringName, Ref<Animation>> &E : animations) {
		anims.push_back(E.key);
	}

	anims.sort_custom<StringName::AlphCompare>();

	for (const StringName &E : anims) {
		in_animations->push_back(E);
	}
}

int AnimationLibrary::get_animation_list_size() const {
	return animations.size();
}

void AnimationLibrary::_set_data(const Dictionary &in_data_arg) {
	for (KeyValue<StringName, Ref<Animation>> &K : animations) {
		K.value->disconnect_changed(member_callable(this, &AnimationLibrary::_animation_changed));
	}
	animations.clear();
	for (const KeyValue<Variant, Variant> &kv : in_data_arg) {
		add_animation(kv.key, kv.value);
	}
}

Dictionary AnimationLibrary::_get_data() const {
	Dictionary ret;
	for (const KeyValue<StringName, Ref<Animation>> &K : animations) {
		ret[K.key] = K.value;
	}
	return ret;
}

#ifdef TOOLS_ENABLED
void AnimationLibrary::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0 && (pf == "get_animation" || pf == "has_animation" || pf == "rename_animation" || pf == "remove_animation")) {
		LocalVector<StringName> names;
		get_animation_list(&names);
		for (const StringName &E : names) {
			out_options->push_back(E.string().quote());
		}
	}
	Resource::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimationLibrary::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_animation", "name", "animation"), &AnimationLibrary::add_animation);
	ClassRegistry::bind_method(D_METHOD("remove_animation", "name"), &AnimationLibrary::remove_animation);
	ClassRegistry::bind_method(D_METHOD("rename_animation", "name", "newname"), &AnimationLibrary::rename_animation);
	ClassRegistry::bind_method(D_METHOD("has_animation", "name"), &AnimationLibrary::has_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation", "name"), &AnimationLibrary::get_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation_list"), &AnimationLibrary::_get_animation_list);
	ClassRegistry::bind_method(D_METHOD("get_animation_list_size"), &AnimationLibrary::get_animation_list_size);

	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &AnimationLibrary::_set_data);
	ClassRegistry::bind_method(D_METHOD("_get_data"), &AnimationLibrary::_get_data);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_data", "_get_data");

	ADD_SIGNAL(MethodInfo("animation_added", PropertyInfo(Variant::STRING_NAME, "anim_name")));
	ADD_SIGNAL(MethodInfo("animation_removed", PropertyInfo(Variant::STRING_NAME, "anim_name")));
	ADD_SIGNAL(MethodInfo("animation_renamed", PropertyInfo(Variant::STRING_NAME, "old_name"), PropertyInfo(Variant::STRING_NAME, "new_name")));
	ADD_SIGNAL(MethodInfo("animation_changed", PropertyInfo(Variant::STRING_NAME, "anim_name")));
}
AnimationLibrary::AnimationLibrary() {
}
