/**************************************************************************/
/*  skeleton_modification_stack_planar.cpp                                    */

#include "skeleton_modification_stack_planar.h"

#include "core/object/class_registry.h"
#include "scene/planar/skeleton_planar.h"

void SkeletonModificationStack2D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (int i = 0; i < modifications.size(); i++) {
		in_list_arg->push_back(
				PropertyInfo(Variant::OBJECT, "modifications/" + itos(i),
						PROPERTY_HINT_RESOURCE_TYPE,
						"SkeletonModification2D",
						PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ALWAYS_DUPLICATE));
	}
}

bool SkeletonModificationStack2D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("modifications/")) {
		int mod_idx = path.get_slicec('/', 1).to_int();
		set_modification(mod_idx, in_value);
		return true;
	}
	return false;
}

bool SkeletonModificationStack2D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("modifications/")) {
		int mod_idx = path.get_slicec('/', 1).to_int();
		out_ret = get_modification(mod_idx);
		return true;
	}
	return false;
}

void SkeletonModificationStack2D::setup() {
	if (is_setup) {
		return;
	}

	if (skeleton != nullptr) {
		is_setup = true;
		for (int i = 0; i < modifications.size(); i++) {
			if (modifications[i].is_null()) {
				continue;
			}
			modifications.get(i)->_setup_modification(this);
		}

#ifdef TOOLS_ENABLED
		set_editor_gizmos_dirty(true);
#endif // TOOLS_ENABLED

	} else {
		PRINT_WARNING("Cannot setup SkeletonModificationStack2D: no Skeleton2D set!");
	}
}

void SkeletonModificationStack2D::execute(float in_delta_arg, int in_execution_mode) {
	RETURN_IF_MSG(!is_setup || skeleton == nullptr || is_queued_for_deletion(),
			"Modification stack is not properly setup and therefore cannot execute!");

	if (!skeleton->is_inside_stage()) {
		PRINT_ERROR_ONCE("Skeleton is not inside Stage! Cannot execute modification!");
		return;
	}

	if (!enabled) {
		return;
	}

	for (int i = 0; i < modifications.size(); i++) {
		if (modifications[i].is_null()) {
			continue;
		}

		if (modifications[i]->get_execution_mode() == in_execution_mode) {
			modifications.get(i)->_execute(in_delta_arg);
		}
	}
}

void SkeletonModificationStack2D::draw_editor_gizmos() {
	if (!is_setup) {
		return;
	}

	if (editor_gizmo_dirty) {
		for (int i = 0; i < modifications.size(); i++) {
			if (modifications[i].is_null()) {
				continue;
			}

			if (modifications[i]->editor_draw_gizmo) {
				modifications.get(i)->_draw_editor_gizmo();
			}
		}
		skeleton->draw_set_transform(Vector2(0, 0));
		editor_gizmo_dirty = false;
	}
}

void SkeletonModificationStack2D::set_editor_gizmos_dirty(bool in_dirty) {
	if (!is_setup) {
		return;
	}

	if (!editor_gizmo_dirty && in_dirty) {
		editor_gizmo_dirty = in_dirty;
		if (skeleton) {
			skeleton->queue_redraw();
		}
	} else {
		editor_gizmo_dirty = in_dirty;
	}
}

void SkeletonModificationStack2D::enable_all_modifications(bool in_enabled) {
	for (int i = 0; i < modifications.size(); i++) {
		if (modifications[i].is_null()) {
			continue;
		}
		modifications.get(i)->set_enabled(in_enabled);
	}
}

Ref<SkeletonModification2D> SkeletonModificationStack2D::get_modification(int in_mod_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_mod_idx, modifications.size(), nullptr);
	return modifications[in_mod_idx];
}

void SkeletonModificationStack2D::add_modification(Ref<SkeletonModification2D> in_mod) {
	RETURN_IF(in_mod.is_null());

	in_mod->_setup_modification(this);
	modifications.push_back(in_mod);

#ifdef TOOLS_ENABLED
	set_editor_gizmos_dirty(true);
#endif // TOOLS_ENABLED
}

void SkeletonModificationStack2D::delete_modification(int in_mod_idx) {
	RETURN_IF_BAD_INDEX(in_mod_idx, modifications.size());
	modifications.remove_at(in_mod_idx);

#ifdef TOOLS_ENABLED
	set_editor_gizmos_dirty(true);
#endif // TOOLS_ENABLED
}

void SkeletonModificationStack2D::set_modification(int in_mod_idx, Ref<SkeletonModification2D> in_mod) {
	RETURN_IF_BAD_INDEX(in_mod_idx, modifications.size());

	if (in_mod.is_null()) {
		modifications.write[in_mod_idx] = Ref<SkeletonModification2D>();
	} else {
		modifications.write[in_mod_idx] = in_mod;
		in_mod->_setup_modification(this);
	}

#ifdef TOOLS_ENABLED
	set_editor_gizmos_dirty(true);
#endif // TOOLS_ENABLED
}

void SkeletonModificationStack2D::set_modification_count(int in_count) {
	RETURN_IF_MSG(in_count < 0, "Modification count cannot be less than zero.");
	modifications.resize(in_count);
	notify_property_list_changed();

#ifdef TOOLS_ENABLED
	set_editor_gizmos_dirty(true);
#endif // TOOLS_ENABLED
}

int SkeletonModificationStack2D::get_modification_count() const {
	return modifications.size();
}

void SkeletonModificationStack2D::set_skeleton(Skeleton2D *in_skeleton) {
	skeleton = in_skeleton;
}

Skeleton2D *SkeletonModificationStack2D::get_skeleton() const {
	return skeleton;
}

bool SkeletonModificationStack2D::get_is_setup() const {
	return is_setup;
}

void SkeletonModificationStack2D::set_enabled(bool in_enabled) {
	enabled = in_enabled;
}

bool SkeletonModificationStack2D::get_enabled() const {
	return enabled;
}

void SkeletonModificationStack2D::set_strength(float in_strength) {
	RETURN_IF_MSG(in_strength < 0, "Strength cannot be less than zero!");
	RETURN_IF_MSG(in_strength > 1, "Strength cannot be more than one!");
	strength = in_strength;
}

float SkeletonModificationStack2D::get_strength() const {
	return strength;
}

void SkeletonModificationStack2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("setup"), &SkeletonModificationStack2D::setup);
	ClassRegistry::bind_method(D_METHOD("execute", "delta", "execution_mode"), &SkeletonModificationStack2D::execute);

	ClassRegistry::bind_method(D_METHOD("enable_all_modifications", "enabled"), &SkeletonModificationStack2D::enable_all_modifications);
	ClassRegistry::bind_method(D_METHOD("get_modification", "mod_idx"), &SkeletonModificationStack2D::get_modification);
	ClassRegistry::bind_method(D_METHOD("add_modification", "modification"), &SkeletonModificationStack2D::add_modification);
	ClassRegistry::bind_method(D_METHOD("delete_modification", "mod_idx"), &SkeletonModificationStack2D::delete_modification);
	ClassRegistry::bind_method(D_METHOD("set_modification", "mod_idx", "modification"), &SkeletonModificationStack2D::set_modification);

	ClassRegistry::bind_method(D_METHOD("set_modification_count", "count"), &SkeletonModificationStack2D::set_modification_count);
	ClassRegistry::bind_method(D_METHOD("get_modification_count"), &SkeletonModificationStack2D::get_modification_count);

	ClassRegistry::bind_method(D_METHOD("get_is_setup"), &SkeletonModificationStack2D::get_is_setup);

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &SkeletonModificationStack2D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("get_enabled"), &SkeletonModificationStack2D::get_enabled);

	ClassRegistry::bind_method(D_METHOD("set_strength", "strength"), &SkeletonModificationStack2D::set_strength);
	ClassRegistry::bind_method(D_METHOD("get_strength"), &SkeletonModificationStack2D::get_strength);

	ClassRegistry::bind_method(D_METHOD("get_skeleton"), &SkeletonModificationStack2D::get_skeleton);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "get_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength", PROPERTY_HINT_RANGE, "0, 1, 0.001"), "set_strength", "get_strength");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "modification_count", PROPERTY_HINT_RANGE, "0, 100, 1", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Modifications,modifications/"), "set_modification_count", "get_modification_count");
}

SkeletonModificationStack2D::SkeletonModificationStack2D() {
}
