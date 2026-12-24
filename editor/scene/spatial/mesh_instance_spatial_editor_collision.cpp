/**************************************************************************/
/*  mesh_instance_spatial_editor_collision.cpp                            */

// The "Create Collision Shape" dialog of the mesh menu.

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/mesh_instance_spatial_editor_plugin.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"

struct MeshShapeChoice {
	const char *label;
	const char *tooltip;
	const char *failure;
};

// Indexed by MeshShapeKind.
static const MeshShapeChoice MESH_SHAPE_CHOICES[] = {
	{ TTRC("Trimesh"),
			TTRC("Creates a polygon-based collision shape.\nThis is the most accurate (but slowest) option for collision detection."),
			TTRC("Couldn't create a Trimesh collision shape.") },
	{ TTRC("Single Convex"),
			TTRC("Creates a single convex collision shape.\nThis is the faster than the trimesh or multiple convex option, but is less accurate for collision detection."),
			TTRC("Couldn't create a single collision shape.") },
	{ TTRC("Simplified Convex"),
			TTRC("Creates a simplified convex collision shape.\nThis is similar to single collision shape, but can result in a simpler geometry in some cases, at the cost of accuracy."),
			TTRC("Couldn't create a simplified collision shape.") },
	{ TTRC("Multiple Convex"),
			TTRC("Creates multiple convex collision shapes. These are decomposed from the original mesh.\nThis is a performance and accuracy middle-ground between a single convex collision and a polygon-based trimesh collision."),
			TTRC("Couldn't create any collision shapes.") },
	{ TTRC("Bounding Box"),
			TTRC("Creates an bounding box collision shape.\nThis will use the mesh's AABB if the shape is not a built-in BoxMesh.\nThis is faster than the convex collision shape option for collision detection."),
			TTRC("Couldn't create a bounding box shape.") },
	{ TTRC("Capsule"),
			TTRC("Creates a capsule collision shape.\nThis will use the mesh's AABB if the shape is not a built-in CapsuleMesh.\nThis is faster than the convex collision shape option for collision detection."),
			TTRC("Couldn't create a capsule shape.") },
	{ TTRC("Cylinder"),
			TTRC("Creates a cylinder collision shape.\nThis will use the mesh's AABB if the shape is not a built-in CylinderMesh.\nThis is faster than the convex collision shape option for collision detection."),
			TTRC("Couldn't create a cylinder shape.") },
	{ TTRC("Sphere"),
			TTRC("Creates a sphere collision shape.\nThis will use the mesh's AABB if the shape is not a built-in SphereMesh.\nThis is faster than the convex collision shape option for collision detection."),
			TTRC("Couldn't create a sphere shape.") },
	{ TTRC("Primitive"),
			TTRC("Creates a box, capsule, cylinder, or sphere primitive collision shape if the mesh is a primitive.\nThe mesh must use the built-in BoxMesh, CapsuleMesh, CylinderMesh, or SphereMesh primitive.\nThis is faster than the convex collision shape option for collision detection."),
			TTRC("Couldn't create a primitive collision shape.") },
};

struct MeshAxisChoice {
	MeshShapeAxis axis;
	const char *label;
	const char *tooltip;
};

static const MeshAxisChoice MESH_AXIS_CHOICES[] = {
	{ MeshShapeAxis::LONGEST, TTRC("Longest Axis"), TTRC("Create the shape along the longest axis of the mesh's AABB.") },
	{ MeshShapeAxis::X, TTRC("X-Axis"), TTRC("Create the shape along the local X-Axis.") },
	{ MeshShapeAxis::Y, TTRC("Y-Axis"), TTRC("Create the shape along the local Y-Axis.") },
	{ MeshShapeAxis::Z, TTRC("Z-Axis"), TTRC("Create the shape along the local Z-Axis.") },
};

static OptionButton *add_wide_option_button(Control *in_parent) {
	OptionButton *button = heap_new(OptionButton);
	button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(button);
	return button;
}

static Label *add_heading(Control *in_parent, const String &in_text) {
	Label *label = heap_new(Label);
	label->set_text(in_text);
	in_parent->add_child(label);
	return label;
}

void MeshInstance3DEditor::_add_shape_dialog() {
	shape_dialog = _new_create_dialog(TTR("Create Collision Shape"));
	shape_dialog->connect("about_to_popup", member_callable(this, &MeshInstance3DEditor::_shape_dialog_about_to_popup));
	shape_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &MeshInstance3DEditor::_create_collision_shape));

	VBoxContainer *rows = heap_new(VBoxContainer);
	shape_dialog->add_child(rows);

	add_heading(rows, TTR("Collision Shape Placement"));
	shape_placement = add_wide_option_button(rows);
	shape_placement->set_accessibility_name(TTRC("Collision Shape Placement"));
	shape_placement->add_item(TTR("Sibling"), SHAPE_PLACEMENT_SIBLING);
	shape_placement->set_item_tooltip(-1, TTR("Creates collision shapes as Sibling."));
	shape_placement->add_item(TTR("Static Body Child"), SHAPE_PLACEMENT_STATIC_BODY_CHILD);
	shape_placement->set_item_tooltip(-1, TTR("Creates a StaticBody3D as child and assigns collision shapes to it."));

	add_heading(rows, TTR("Collision Shape Type"));
	shape_type = add_wide_option_button(rows);
	shape_type->set_accessibility_name(TTRC("Collision Shape Type"));
	for (int i = 0; i < static_cast<int>(std_size(MESH_SHAPE_CHOICES)); i++) {
		shape_type->add_item(TTR(MESH_SHAPE_CHOICES[i].label), i);
		shape_type->set_item_tooltip(-1, TTR(MESH_SHAPE_CHOICES[i].tooltip));
	}
	shape_type->connect(SCENE_NAME(item_selected), member_callable(this, &MeshInstance3DEditor::_shape_type_selected));

	shape_axis_label = add_heading(rows, TTR("Alignment Axis"));
	shape_axis = add_wide_option_button(rows);
	for (const MeshAxisChoice &choice : MESH_AXIS_CHOICES) {
		shape_axis->add_item(TTR(choice.label), static_cast<int>(choice.axis));
		shape_axis->set_item_tooltip(-1, TTR(choice.tooltip));
	}
}

void MeshInstance3DEditor::_show_shape_axis_row(MeshShapeKind in_kind) {
	const bool has_axis = in_kind == MeshShapeKind::CAPSULE || in_kind == MeshShapeKind::CYLINDER;
	shape_axis->set_visible(has_axis);
	shape_axis_label->set_visible(has_axis);
}

void MeshInstance3DEditor::_shape_type_selected(int in_option) {
	_show_shape_axis_row(static_cast<MeshShapeKind>(in_option));
}

bool MeshInstance3DEditor::_selection_has_built_in_shape() const {
	List<Entity *> targets = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	if (targets.is_empty()) {
		targets.push_back(node);
	}

	for (Entity *target : targets) {
		const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(target);
		if (instance && instance->get_mesh().is_valid() && MeshCollisionShapes::has_built_in_shape(instance->get_mesh())) {
			return true;
		}
	}
	return false;
}

void MeshInstance3DEditor::_shape_dialog_about_to_popup() {
	const int primitive = static_cast<int>(MeshShapeKind::PRIMITIVE);
	const bool disable_primitive = !_selection_has_built_in_shape();
	if (disable_primitive && shape_type->get_selected() == primitive) {
		shape_type->select(static_cast<int>(MeshShapeKind::TRIMESH));
	}
	shape_type->set_item_disabled(shape_type->get_popup()->get_item_index(primitive), disable_primitive);

	_show_shape_axis_row(static_cast<MeshShapeKind>(shape_type->get_selected_id()));
}

void MeshInstance3DEditor::_record_added(Entity *in_added) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(in_added, "set_owner", get_stage()->get_edited_scene_root());
	undo_redo->add_do_method(Entity3DEditor::get_singleton(), SCENE_NAME(_request_gizmo), in_added);
}

void MeshInstance3DEditor::_add_static_body(MeshInstance3D *in_instance, const MeshShapeFit &in_fit) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	StaticBody3D *body = heap_new(StaticBody3D);
	body->set_transform(in_fit.offset);

	undo_redo->add_do_method(in_instance, "add_child", body, true);
	_record_added(body);

	for (const Ref<Shape3D> &shape : in_fit.shapes) {
		CollisionShape3D *collider = heap_new(CollisionShape3D);
		collider->set_shape(shape);
		body->add_child(collider, true);
		_record_added(collider);
	}
	undo_redo->add_do_reference(body);
	undo_redo->add_undo_method(in_instance, "remove_child", body);
}

void MeshInstance3DEditor::_add_sibling_shapes(MeshInstance3D *in_instance, const MeshShapeFit &in_fit) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (const Ref<Shape3D> &shape : in_fit.shapes) {
		CollisionShape3D *collider = heap_new(CollisionShape3D);
		collider->set_shape(shape);
		collider->set_name("CollisionShape3D");
		collider->set_transform(in_instance->get_transform() * in_fit.offset);
		undo_redo->add_do_method(in_instance, "add_sibling", collider, true);
		_record_added(collider);
		undo_redo->add_do_reference(collider);
		undo_redo->add_undo_method(in_instance->get_parent(), "remove_child", collider);
	}
}

void MeshInstance3DEditor::_create_shapes_for(Entity *in_target, const ShapeRequest &in_request) {
	if (in_request.sibling && in_target == get_stage()->get_edited_scene_root()) {
		_show_error(TTR("Can't create a collision shape as sibling for the scene root."));
		return;
	}

	MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_target);
	if (!instance || instance->get_mesh().is_null()) {
		return;
	}

	const MeshShapeFit fit = MeshCollisionShapes::fit(instance->get_mesh(), in_request.kind, in_request.axis);
	if (fit.shapes.is_empty()) {
		if (in_request.report_failures) {
			_show_error(TTR(MESH_SHAPE_CHOICES[static_cast<int>(in_request.kind)].failure));
		}
	} else if (in_request.sibling) {
		_add_sibling_shapes(instance, fit);
	} else {
		_add_static_body(instance, fit);
	}
}

static String get_shape_action_name(bool in_sibling, MeshShapeKind in_kind) {
	String action = in_sibling ? TTR("Create %s Collision Shape Sibling") : TTR("Create %s Static Body Child");
	if (in_kind == MeshShapeKind::MULTIPLE_CONVEX) {
		action = in_sibling ? TTR("Create %s Collision Shape Siblings") : TTR("Create %s Static Body Children");
	}
	return vformat(action, TTR(MESH_SHAPE_CHOICES[static_cast<int>(in_kind)].label));
}

void MeshInstance3DEditor::_create_collision_shape() {
	ShapeRequest request;
	request.sibling = shape_placement->get_selected() == SHAPE_PLACEMENT_SIBLING;
	request.kind = static_cast<MeshShapeKind>(shape_type->get_selected());
	request.axis = static_cast<MeshShapeAxis>(shape_axis->get_selected_id());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(get_shape_action_name(request.sibling, request.kind));

	List<Entity *> targets = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	// Failures are only reported for the single edited mesh, not for each of a selection.
	request.report_failures = targets.is_empty();
	if (request.report_failures) {
		targets.push_back(node);
	}

	for (Entity *target : targets) {
		_create_shapes_for(target, request);
	}

	undo_redo->commit_action();
}
