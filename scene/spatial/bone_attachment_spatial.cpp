/**************************************************************************/
/*  bone_attachment_spatial.cpp                                                */

#include "bone_attachment_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

void BoneAttachment3D::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && in_property.name == "bone_name") {
		// Because it is a constant function, we cannot use the get_skeleton function.
		const Skeleton3D *parent = nullptr;
		if (use_external_skeleton) {
			if (external_skeleton_node_cache.is_valid()) {
				parent = ObjectRegistry::get_instance<Skeleton3D>(external_skeleton_node_cache);
			}
		} else {
			parent = Object::cast_to<Skeleton3D>(get_parent());
		}

		if (parent) {
			in_property.hint = PROPERTY_HINT_ENUM;
			in_property.hint_string = parent->get_concatenated_bone_names();
		} else {
			in_property.hint = PROPERTY_HINT_NONE;
			in_property.hint_string = "";
		}
		return;
	}

	if (in_property.name == "external_skeleton" && !use_external_skeleton) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	// Don't save overridden `transform` to reduce VCS diffs.
	// BoneAttachment3D's transform is set dynamically,
	// so we don't need to store its actual `transform` property
	// to have it function the same way between editor and runtime.
	if (in_property.name == "transform" && !override_pose && bone_idx >= 0 && const_cast<BoneAttachment3D *>(this)->get_skeleton()) {
		in_property.usage &= ~PROPERTY_USAGE_STORAGE;
	}
}

PackedStringArray BoneAttachment3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (use_external_skeleton) {
		if (external_skeleton_node_cache.is_null()) {
			warnings.push_back(RTR("External Skeleton3D node not set! Please set a path to an external Skeleton3D node."));
		}
	} else {
		Skeleton3D *parent = Object::cast_to<Skeleton3D>(get_parent());
		if (!parent) {
			warnings.push_back(RTR("Parent node is not a Skeleton3D node! Please use an external Skeleton3D if you intend to use the BoneAttachment3D without it being a child of a Skeleton3D node."));
		}
	}

	if (bone_idx == -1) {
		warnings.push_back(RTR("BoneAttachment3D node is not bound to any bones! Please select a bone to attach this node."));
	}

	if (Stage::is_fti_enabled_in_project() && is_physics_interpolated()) {
		warnings.push_back(RTR("BoneAttachment3D should have physics_interpolation_mode set to OFF in order to avoid jitter."));
	}

	return warnings;
}

void BoneAttachment3D::_update_external_skeleton_cache() {
	external_skeleton_node_cache = ObjectID();
	if (has_entity(external_skeleton_node)) {
		Entity *node = get_entity(external_skeleton_node);
		RETURN_IF_NULL_MSG(node, "Cannot update external skeleton cache: Entity cannot be found!");

		// Make sure it's a Skeleton3D.
		Skeleton3D *sk = Object::cast_to<Skeleton3D>(node);
		RETURN_IF_NULL_MSG(sk, "Cannot update external skeleton cache: Skeleton3D Nodepath does not point to a Skeleton3D node!");

		external_skeleton_node_cache = node->get_instance_id();
	} else {
		if (external_skeleton_node.is_empty()) {
			BoneAttachment3D *parent_attachment = Object::cast_to<BoneAttachment3D>(get_parent());
			if (parent_attachment) {
				parent_attachment->_update_external_skeleton_cache();
				if (parent_attachment->has_entity(parent_attachment->external_skeleton_node)) {
					Entity *node = parent_attachment->get_entity(parent_attachment->external_skeleton_node);
					RETURN_IF_NULL_MSG(node, "Cannot update external skeleton cache: Parent's Skeleton3D node cannot be found!");

					// Make sure it's a Skeleton3D.
					Skeleton3D *sk = Object::cast_to<Skeleton3D>(node);
					RETURN_IF_NULL_MSG(sk, "Cannot update external skeleton cache: Parent Skeleton3D Nodepath does not point to a Skeleton3D node!");

					external_skeleton_node_cache = node->get_instance_id();
					external_skeleton_node = get_path_to(node);
				}
			}
		}
	}
}

void BoneAttachment3D::_check_bind() {
	Skeleton3D *sk = get_skeleton();

	if (sk && !bound) {
		if (bone_idx <= -1) {
			bone_idx = sk->find_bone(bone_name);
		}
		if (bone_idx != -1) {
			sk->connect(SCENE_NAME(skeleton_updated), member_callable(this, &BoneAttachment3D::on_skeleton_update));
			bound = true;
			on_skeleton_update();
		}
	}
}

Skeleton3D *BoneAttachment3D::get_skeleton() {
	if (use_external_skeleton) {
		if (external_skeleton_node_cache.is_valid()) {
			return ObjectRegistry::get_instance<Skeleton3D>(external_skeleton_node_cache);
		} else {
			_update_external_skeleton_cache();
			if (external_skeleton_node_cache.is_valid()) {
				return ObjectRegistry::get_instance<Skeleton3D>(external_skeleton_node_cache);
			}
		}
	} else {
		return Object::cast_to<Skeleton3D>(get_parent());
	}
	return nullptr;
}

void BoneAttachment3D::_check_unbind() {
	if (bound) {
		Skeleton3D *sk = get_skeleton();

		if (sk) {
			sk->disconnect(SCENE_NAME(skeleton_updated), member_callable(this, &BoneAttachment3D::on_skeleton_update));
		}
		bound = false;
	}
}

void BoneAttachment3D::_transform_changed() {
	if (!is_inside_stage()) {
		return;
	}

	if (override_pose && !overriding) {
		Skeleton3D *sk = get_skeleton();

		RETURN_IF_NULL_MSG(sk, "Cannot override pose: Skeleton not found!");
		RETURN_IF_BAD_INDEX_MSG(bone_idx, sk->get_bone_count(), "Cannot override pose: Bone index is out of range!");

		Transform3D our_trans = get_transform();
		if (use_external_skeleton) {
			if (!sk->is_inside_stage()) {
				return;
			}
			our_trans = sk->get_global_transform().affine_inverse() * get_global_transform();
		}

		overriding = true;
		sk->set_bone_global_pose(bone_idx, our_trans);
		sk->force_update_all_dirty_bones();
	}
	overriding = false;
}

void BoneAttachment3D::set_bone_name(const String &in_name_arg) {
	bone_name = in_name_arg;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_bone_idx(sk->find_bone(bone_name));
	}
}

String BoneAttachment3D::get_bone_name() const {
	return bone_name;
}

void BoneAttachment3D::set_bone_idx(const int &in_idx_arg) {
	if (is_inside_stage()) {
		_check_unbind();
	}

	bone_idx = in_idx_arg;

	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (bone_idx <= -1 || bone_idx >= sk->get_bone_count()) {
			PRINT_WARNING("Bone index " + itos(bone_idx) + " out of range! Cannot connect BoneAttachment to node!");
			bone_idx = -1;
		} else {
			bone_name = sk->get_bone_name(bone_idx);
		}
	}

	if (is_inside_stage()) {
		_check_bind();
	} else {
		on_skeleton_update();
	}

	notify_property_list_changed();
}

int BoneAttachment3D::get_bone_idx() const {
	return bone_idx;
}

void BoneAttachment3D::set_override_pose(bool in_override_pose) {
	if (override_pose == in_override_pose) {
		return;
	}

	override_pose = in_override_pose;
	set_notify_transform(override_pose);
	set_internal_frame_enabled(override_pose);
	if (!override_pose && bone_idx >= 0) {
		Skeleton3D *sk = get_skeleton();
		if (sk) {
			sk->reset_bone_pose(bone_idx);
		}
	}

	notify_property_list_changed();
}

bool BoneAttachment3D::get_override_pose() const {
	return override_pose;
}

void BoneAttachment3D::set_use_external_skeleton(bool in_use_external_skeleton) {
	use_external_skeleton = in_use_external_skeleton;

	if (use_external_skeleton) {
		_check_unbind();
		_update_external_skeleton_cache();
		_check_bind();
		_transform_changed();
	}

	notify_property_list_changed();
}

bool BoneAttachment3D::get_use_external_skeleton() const {
	return use_external_skeleton;
}

void BoneAttachment3D::set_external_skeleton(EntityPath in_external_skeleton) {
	external_skeleton_node = in_external_skeleton;
	_update_external_skeleton_cache();
	notify_property_list_changed();
}

EntityPath BoneAttachment3D::get_external_skeleton() const {
	return external_skeleton_node;
}

void BoneAttachment3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (use_external_skeleton) {
				_update_external_skeleton_cache();
			}
			_check_bind();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_check_unbind();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_transform_changed();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (_override_dirty) {
				_override_dirty = false;
			}
		} break;
	}
}

void BoneAttachment3D::on_skeleton_update() {
	if (updating) {
		return;
	}
	updating = true;
	if (bone_idx >= 0) {
		Skeleton3D *sk = get_skeleton();
		if (sk) {
			if (!override_pose) {
				if (use_external_skeleton) {
					if (sk->is_inside_stage()) {
						set_global_transform(sk->get_global_transform() * sk->get_bone_global_pose(bone_idx));
						// Else, do nothing, the transform will be set when the skeleton enters the tree:
						// Skeleton3D::_notification(NOTIFICATION_ENTER_STAGE) -> calls Skeleton3D::_notification(NOTIFICATION_UPDATE_SKELETON)
						// -> emits skeleton_updated signal -> connected to BoneAttachment3D::on_skeleton_update()
					}
				} else {
					set_transform(sk->get_bone_global_pose(bone_idx));
				}
			} else {
				if (!_override_dirty) {
					_transform_changed();
					_override_dirty = true;
				}
			}
		}
	}
	updating = false;
}

#ifdef TOOLS_ENABLED
void BoneAttachment3D::notify_skeleton_bones_renamed(Entity *in_base_scene, Skeleton3D *in_skeleton, Dictionary in_rename_map) {
	const Skeleton3D *parent = nullptr;
	if (use_external_skeleton) {
		if (external_skeleton_node_cache.is_valid()) {
			parent = ObjectRegistry::get_instance<Skeleton3D>(external_skeleton_node_cache);
		}
	} else {
		parent = Object::cast_to<Skeleton3D>(get_parent());
	}
	if (parent && parent == in_skeleton) {
		StringName bn = in_rename_map[bone_name];
		if (bn) {
			set_bone_name(bn);
		}
	}
}

void BoneAttachment3D::notify_rebind_required() {
	// Ensures bindings are properly updated after a scene reload.
	_check_unbind();
	if (use_external_skeleton) {
		_update_external_skeleton_cache();
	}
	bone_idx = -1;
	_check_bind();
}
#endif // TOOLS_ENABLED

BoneAttachment3D::BoneAttachment3D() {
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
}

void BoneAttachment3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_skeleton"), &BoneAttachment3D::get_skeleton);

	ClassRegistry::bind_method(D_METHOD("set_bone_name", "bone_name"), &BoneAttachment3D::set_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_bone_name"), &BoneAttachment3D::get_bone_name);

	ClassRegistry::bind_method(D_METHOD("set_bone_idx", "bone_idx"), &BoneAttachment3D::set_bone_idx);
	ClassRegistry::bind_method(D_METHOD("get_bone_idx"), &BoneAttachment3D::get_bone_idx);

	ClassRegistry::bind_method(D_METHOD("on_skeleton_update"), &BoneAttachment3D::on_skeleton_update);

	ClassRegistry::bind_method(D_METHOD("set_override_pose", "override_pose"), &BoneAttachment3D::set_override_pose);
	ClassRegistry::bind_method(D_METHOD("get_override_pose"), &BoneAttachment3D::get_override_pose);

	ClassRegistry::bind_method(D_METHOD("set_use_external_skeleton", "use_external_skeleton"), &BoneAttachment3D::set_use_external_skeleton);
	ClassRegistry::bind_method(D_METHOD("get_use_external_skeleton"), &BoneAttachment3D::get_use_external_skeleton);
	ClassRegistry::bind_method(D_METHOD("set_external_skeleton", "external_skeleton"), &BoneAttachment3D::set_external_skeleton);
	ClassRegistry::bind_method(D_METHOD("get_external_skeleton"), &BoneAttachment3D::get_external_skeleton);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "bone_name"), "set_bone_name", "get_bone_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bone_idx"), "set_bone_idx", "get_bone_idx");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "override_pose"), "set_override_pose", "get_override_pose");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_external_skeleton"), "set_use_external_skeleton", "get_use_external_skeleton");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "external_skeleton", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Skeleton3D"), "set_external_skeleton", "get_external_skeleton");
}
