/**************************************************************************/
/*  openxr_composition_layer.cpp                                          */

#include "openxr_composition_layer.h"

#include "../extensions/openxr_composition_layer_extension.h"
#include "../openxr_api.h"
#include "../openxr_interface.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/xr/xr_nodes.h"
#include "scene/stage/viewport.h"

#include "platform/android/api/java_class_wrapper.h"

Vector<OpenXRCompositionLayer *> OpenXRCompositionLayer::composition_layer_nodes;

static const char *HOLE_PUNCH_SHADER_CODE =
		"shader_type spatial;\n"
		"render_mode blend_mix, depth_draw_opaque, cull_back, shadow_to_opacity, shadows_disabled;\n"
		"void fragment() {\n"
		"\tALBEDO = vec3(0.0, 0.0, 0.0);\n"
		"}\n";

OpenXRCompositionLayer::OpenXRCompositionLayer() {
	openxr_api = OpenXRAPI::get_singleton();
	composition_layer_extension = OpenXRCompositionLayerExtension::get_singleton();

	if (openxr_api) {
		openxr_session_running = openxr_api->is_running();
	}

	Ref<OpenXRInterface> openxr_interface = XRSystem::get_singleton()->find_interface("OpenXR");
	if (openxr_interface.is_valid()) {
		openxr_interface->connect("session_begun", member_callable(this, &OpenXRCompositionLayer::_on_openxr_session_begun));
		openxr_interface->connect("session_stopping", member_callable(this, &OpenXRCompositionLayer::_on_openxr_session_stopping));
	}

	XRSystem::get_singleton()->connect("reference_frame_changed", member_callable(this, &OpenXRCompositionLayer::update_transform));
	XRSystem::get_singleton()->connect("world_origin_changed", member_callable(this, &OpenXRCompositionLayer::update_transform));

	set_internal_frame_enabled(true);

	if (Engine::get_singleton()->is_editor_hint()) {
		// In the editor, create the fallback right away.
		_create_fallback_node();
	}
}

OpenXRCompositionLayer::~OpenXRCompositionLayer() {
	Ref<OpenXRInterface> openxr_interface = XRSystem::get_singleton()->find_interface("OpenXR");
	if (openxr_interface.is_valid()) {
		openxr_interface->disconnect("session_begun", member_callable(this, &OpenXRCompositionLayer::_on_openxr_session_begun));
		openxr_interface->disconnect("session_stopping", member_callable(this, &OpenXRCompositionLayer::_on_openxr_session_stopping));
	}

	composition_layer_nodes.erase(this);

	if (composition_layer_extension && composition_layer.is_valid()) {
		composition_layer_extension->composition_layer_free(composition_layer);
	}
}

void OpenXRCompositionLayer::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_layer_viewport", "viewport"), &OpenXRCompositionLayer::set_layer_viewport);
	ClassRegistry::bind_method(D_METHOD("get_layer_viewport"), &OpenXRCompositionLayer::get_layer_viewport);

	ClassRegistry::bind_method(D_METHOD("set_use_android_surface", "enable"), &OpenXRCompositionLayer::set_use_android_surface);
	ClassRegistry::bind_method(D_METHOD("get_use_android_surface"), &OpenXRCompositionLayer::get_use_android_surface);

	ClassRegistry::bind_method(D_METHOD("set_android_surface_size", "size"), &OpenXRCompositionLayer::set_android_surface_size);
	ClassRegistry::bind_method(D_METHOD("get_android_surface_size"), &OpenXRCompositionLayer::get_android_surface_size);

	ClassRegistry::bind_method(D_METHOD("set_enable_hole_punch", "enable"), &OpenXRCompositionLayer::set_enable_hole_punch);
	ClassRegistry::bind_method(D_METHOD("get_enable_hole_punch"), &OpenXRCompositionLayer::get_enable_hole_punch);

	ClassRegistry::bind_method(D_METHOD("set_sort_order", "order"), &OpenXRCompositionLayer::set_sort_order);
	ClassRegistry::bind_method(D_METHOD("get_sort_order"), &OpenXRCompositionLayer::get_sort_order);

	ClassRegistry::bind_method(D_METHOD("set_alpha_blend", "enabled"), &OpenXRCompositionLayer::set_alpha_blend);
	ClassRegistry::bind_method(D_METHOD("get_alpha_blend"), &OpenXRCompositionLayer::get_alpha_blend);

	ClassRegistry::bind_method(D_METHOD("get_android_surface"), &OpenXRCompositionLayer::get_android_surface);
	ClassRegistry::bind_method(D_METHOD("is_natively_supported"), &OpenXRCompositionLayer::is_natively_supported);

	ClassRegistry::bind_method(D_METHOD("is_protected_content"), &OpenXRCompositionLayer::is_protected_content);
	ClassRegistry::bind_method(D_METHOD("set_protected_content", "protected_content"), &OpenXRCompositionLayer::set_protected_content);

	ClassRegistry::bind_method(D_METHOD("set_min_filter", "mode"), &OpenXRCompositionLayer::set_min_filter);
	ClassRegistry::bind_method(D_METHOD("get_min_filter"), &OpenXRCompositionLayer::get_min_filter);

	ClassRegistry::bind_method(D_METHOD("set_mag_filter", "mode"), &OpenXRCompositionLayer::set_mag_filter);
	ClassRegistry::bind_method(D_METHOD("get_mag_filter"), &OpenXRCompositionLayer::get_mag_filter);

	ClassRegistry::bind_method(D_METHOD("set_mipmap_mode", "mode"), &OpenXRCompositionLayer::set_mipmap_mode);
	ClassRegistry::bind_method(D_METHOD("get_mipmap_mode"), &OpenXRCompositionLayer::get_mipmap_mode);

	ClassRegistry::bind_method(D_METHOD("set_horizontal_wrap", "mode"), &OpenXRCompositionLayer::set_horizontal_wrap);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_wrap"), &OpenXRCompositionLayer::get_horizontal_wrap);

	ClassRegistry::bind_method(D_METHOD("set_vertical_wrap", "mode"), &OpenXRCompositionLayer::set_vertical_wrap);
	ClassRegistry::bind_method(D_METHOD("get_vertical_wrap"), &OpenXRCompositionLayer::get_vertical_wrap);

	ClassRegistry::bind_method(D_METHOD("set_red_swizzle", "mode"), &OpenXRCompositionLayer::set_red_swizzle);
	ClassRegistry::bind_method(D_METHOD("get_red_swizzle"), &OpenXRCompositionLayer::get_red_swizzle);

	ClassRegistry::bind_method(D_METHOD("set_green_swizzle", "mode"), &OpenXRCompositionLayer::set_green_swizzle);
	ClassRegistry::bind_method(D_METHOD("get_green_swizzle"), &OpenXRCompositionLayer::get_green_swizzle);

	ClassRegistry::bind_method(D_METHOD("set_blue_swizzle", "mode"), &OpenXRCompositionLayer::set_blue_swizzle);
	ClassRegistry::bind_method(D_METHOD("get_blue_swizzle"), &OpenXRCompositionLayer::get_blue_swizzle);

	ClassRegistry::bind_method(D_METHOD("set_alpha_swizzle", "mode"), &OpenXRCompositionLayer::set_alpha_swizzle);
	ClassRegistry::bind_method(D_METHOD("get_alpha_swizzle"), &OpenXRCompositionLayer::get_alpha_swizzle);

	ClassRegistry::bind_method(D_METHOD("set_max_anisotropy", "value"), &OpenXRCompositionLayer::set_max_anisotropy);
	ClassRegistry::bind_method(D_METHOD("get_max_anisotropy"), &OpenXRCompositionLayer::get_max_anisotropy);

	ClassRegistry::bind_method(D_METHOD("set_border_color", "color"), &OpenXRCompositionLayer::set_border_color);
	ClassRegistry::bind_method(D_METHOD("get_border_color"), &OpenXRCompositionLayer::get_border_color);

	ClassRegistry::bind_method(D_METHOD("set_eye_visibility", "eye_visibility"), &OpenXRCompositionLayer::set_eye_visibility);
	ClassRegistry::bind_method(D_METHOD("get_eye_visibility"), &OpenXRCompositionLayer::get_eye_visibility);

	ClassRegistry::bind_method(D_METHOD("intersects_ray", "origin", "direction"), &OpenXRCompositionLayer::intersects_ray);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "layer_viewport", PROPERTY_HINT_ENTITY_TYPE, "SubViewport"), "set_layer_viewport", "get_layer_viewport");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_android_surface", PROPERTY_HINT_NONE, ""), "set_use_android_surface", "get_use_android_surface");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "protected_content", PROPERTY_HINT_NONE, ""), "set_protected_content", "is_protected_content");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "android_surface_size", PROPERTY_HINT_NONE, ""), "set_android_surface_size", "get_android_surface_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sort_order", PROPERTY_HINT_NONE, ""), "set_sort_order", "get_sort_order");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "alpha_blend", PROPERTY_HINT_NONE, ""), "set_alpha_blend", "get_alpha_blend");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enable_hole_punch", PROPERTY_HINT_NONE, ""), "set_enable_hole_punch", "get_enable_hole_punch");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "eye_visibility", PROPERTY_HINT_ENUM, "Both,Left,Right"), "set_eye_visibility", "get_eye_visibility");

	ADD_GROUP("Swapchain State", "swapchain_state_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_min_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Cubic"), "set_min_filter", "get_min_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_mag_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Cubic"), "set_mag_filter", "get_mag_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_mipmap_mode", PROPERTY_HINT_ENUM, "Disabled,Nearest,Linear"), "set_mipmap_mode", "get_mipmap_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_horizontal_wrap", PROPERTY_HINT_ENUM, "Clamp to Border,Clamp to Edge,Repeat,Mirrored Repeat,Mirror Clamp to Edge"), "set_horizontal_wrap", "get_horizontal_wrap");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_vertical_wrap", PROPERTY_HINT_ENUM, "Clamp to Border,Clamp to Edge,Repeat,Mirrored Repeat,Mirror Clamp to Edge"), "set_vertical_wrap", "get_vertical_wrap");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_red_swizzle", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Zero,One"), "set_red_swizzle", "get_red_swizzle");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_green_swizzle", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Zero,One"), "set_green_swizzle", "get_green_swizzle");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_blue_swizzle", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Zero,One"), "set_blue_swizzle", "get_blue_swizzle");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "swapchain_state_alpha_swizzle", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Zero,One"), "set_alpha_swizzle", "get_alpha_swizzle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "swapchain_state_max_anisotropy", PROPERTY_HINT_RANGE, "1.0,16.0,0.001"), "set_max_anisotropy", "get_max_anisotropy");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "swapchain_state_border_color"), "set_border_color", "get_border_color");
	ADD_GROUP("", "");

	BIND_ENUM_VALUE(FILTER_NEAREST);
	BIND_ENUM_VALUE(FILTER_LINEAR);
	BIND_ENUM_VALUE(FILTER_CUBIC);

	BIND_ENUM_VALUE(MIPMAP_MODE_DISABLED);
	BIND_ENUM_VALUE(MIPMAP_MODE_NEAREST);
	BIND_ENUM_VALUE(MIPMAP_MODE_LINEAR);

	BIND_ENUM_VALUE(WRAP_CLAMP_TO_BORDER);
	BIND_ENUM_VALUE(WRAP_CLAMP_TO_EDGE);
	BIND_ENUM_VALUE(WRAP_REPEAT);
	BIND_ENUM_VALUE(WRAP_MIRRORED_REPEAT);
	BIND_ENUM_VALUE(WRAP_MIRROR_CLAMP_TO_EDGE);

	BIND_ENUM_VALUE(SWIZZLE_RED);
	BIND_ENUM_VALUE(SWIZZLE_GREEN);
	BIND_ENUM_VALUE(SWIZZLE_BLUE);
	BIND_ENUM_VALUE(SWIZZLE_ALPHA);
	BIND_ENUM_VALUE(SWIZZLE_ZERO);
	BIND_ENUM_VALUE(SWIZZLE_ONE);

	BIND_ENUM_VALUE(EYE_VISIBILITY_BOTH);
	BIND_ENUM_VALUE(EYE_VISIBILITY_LEFT);
	BIND_ENUM_VALUE(EYE_VISIBILITY_RIGHT);
}

bool OpenXRCompositionLayer::_should_use_fallback_node() {
	if (Engine::get_singleton()->is_editor_hint() || openxr_api == nullptr) {
		return true;
	} else if (openxr_session_running) {
		return enable_hole_punch || !is_natively_supported();
	}
	return false;
}

void OpenXRCompositionLayer::_create_fallback_node() {
	RETURN_IF(fallback);
	fallback = heap_new(MeshInstance3D);
	fallback->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(fallback, false, INTERNAL_MODE_FRONT);
	should_update_fallback_mesh = true;
}

void OpenXRCompositionLayer::_remove_fallback_node() {
	RETURN_IF(fallback == nullptr);
	remove_child(fallback);
	fallback->queue_destroy();
	fallback = nullptr;
}

void OpenXRCompositionLayer::_setup_composition_layer() {
	if (use_android_surface || layer_viewport) {
		if (composition_layer_extension) {
			composition_layer_extension->composition_layer_register(composition_layer);
			registered = true;

			// NOTE: We don't setup/clear when using Android surfaces, so we don't destroy the surface unexpectedly.
			if (layer_viewport) {
				// Set our properties on the layer provider, which will create all the necessary resources (ex swap chains).
				composition_layer_extension->composition_layer_set_viewport(composition_layer, layer_viewport->get_viewport_rid(), layer_viewport->get_size());
			}
		}
	}
}

void OpenXRCompositionLayer::_clear_composition_layer() {
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_unregister(composition_layer);
		registered = false;

		// NOTE: We don't setup/clear when using Android surfaces, so we don't destroy the surface unexpectedly.
		if (!use_android_surface) {
			// This will reset the viewport and free all the resources (ex swap chains) used by the layer.
			composition_layer_extension->composition_layer_set_viewport(composition_layer, RID(), Size2i());
		}
	}
}

void OpenXRCompositionLayer::_viewport_size_changed() {
	if (layer_viewport && openxr_session_running && composition_layer_extension && is_natively_supported() && is_visible_in_stage() && is_inside_stage()) {
		composition_layer_extension->composition_layer_set_viewport(composition_layer, layer_viewport->get_viewport_rid(), layer_viewport->get_size());
	}
}

void OpenXRCompositionLayer::_on_openxr_session_begun() {
	openxr_session_running = true;
	if (_should_register()) {
		_setup_composition_layer();
	}
	if (_should_use_fallback_node()) {
		if (!fallback) {
			_create_fallback_node();
		} else {
			should_update_fallback_mesh = true;
		}
	}
}

void OpenXRCompositionLayer::_on_openxr_session_stopping() {
	openxr_session_running = false;
	if (fallback && !_should_use_fallback_node()) {
		_remove_fallback_node();
	}
	_clear_composition_layer();
}

void OpenXRCompositionLayer::update_transform() {
	if (composition_layer_extension) {
		XRCamera3D *ancestor_camera = _get_xrcamera3d_ancestor();
		bool parent_is_xr_camera = Object::cast_to<XRCamera3D>(get_parent()) != nullptr;
		bool parent_is_xr_origin = Object::cast_to<XROrigin3D>(get_parent()) != nullptr;
		OpenXRCompositionLayerExtension::PoseSpace new_pose_space;

		// Automatically set the PoseSpace to POSE_HEAD_LOCKED if layer has an XRCamera3D ancestor.
		if (ancestor_camera) {
			new_pose_space = OpenXRCompositionLayerExtension::PoseSpace::POSE_HEAD_LOCKED;
		} else {
			new_pose_space = OpenXRCompositionLayerExtension::PoseSpace::POSE_WORLD_LOCKED;
		}

		Transform3D xf;
		if (parent_is_xr_origin || parent_is_xr_camera || !is_inside_stage()) {
			xf = get_transform();
		} else {
			if (ancestor_camera) {
				xf = ancestor_camera->get_global_transform().affine_inverse() * get_global_transform();
			} else {
				xf = XRSystem::get_singleton()->get_world_origin().affine_inverse() * get_global_transform();
			}
		}

		// Pose space must be set first, as composition_layer_set_transform() depends on it.
		composition_layer_extension->composition_layer_set_pose_space(composition_layer, new_pose_space);
		composition_layer_extension->composition_layer_set_transform(composition_layer, xf);
	}
}

void OpenXRCompositionLayer::update_fallback_mesh() {
	should_update_fallback_mesh = true;
}

bool OpenXRCompositionLayer::_should_register() {
	return !registered && openxr_session_running && is_inside_stage() && is_visible_in_stage() && is_natively_supported();
}

bool OpenXRCompositionLayer::is_viewport_in_use(SubViewport *in_viewport) {
	RETURN_VALUE_IF_NULL(in_viewport, false);
	for (const OpenXRCompositionLayer *other_composition_layer : composition_layer_nodes) {
		if (other_composition_layer != this && other_composition_layer->is_inside_stage() && other_composition_layer->get_layer_viewport() == in_viewport) {
			return true;
		}
	}
	return false;
}

void OpenXRCompositionLayer::set_layer_viewport(SubViewport *in_viewport) {
	if (layer_viewport == in_viewport) {
		return;
	}

	if (in_viewport != nullptr) {
		RETURN_IF_EDITOR_MSG(is_viewport_in_use(in_viewport), RTR("Cannot use the same SubViewport with multiple OpenXR composition layers. Clear it from its current layer first."));
	}
	if (use_android_surface) {
		RETURN_IF_MSG(in_viewport != nullptr, RTR("Cannot set SubViewport on an OpenXR composition layer when using an Android surface."));
	}

	if (layer_viewport) {
		layer_viewport->disconnect("size_changed", member_callable(this, &OpenXRCompositionLayer::_viewport_size_changed));
	}

	layer_viewport = in_viewport;
	if (_should_register()) {
		_setup_composition_layer();
	}

	if (layer_viewport) {
		layer_viewport->connect("size_changed", member_callable(this, &OpenXRCompositionLayer::_viewport_size_changed));

		SubViewport::UpdateMode update_mode = layer_viewport->get_update_mode();
		if (update_mode == SubViewport::UPDATE_WHEN_VISIBLE || update_mode == SubViewport::UPDATE_WHEN_PARENT_VISIBLE) {
			PRINT_WARNING_ONCE("OpenXR composition layers cannot use SubViewports with UPDATE_WHEN_VISIBLE or UPDATE_WHEN_PARENT_VISIBLE. Switching to UPDATE_ALWAYS.");
			layer_viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
		}
	}

	if (fallback) {
		_reset_fallback_material();
	}
	if (openxr_session_running && composition_layer_extension && is_visible_in_stage() && is_inside_stage() && is_natively_supported()) {
		if (layer_viewport) {
			composition_layer_extension->composition_layer_set_viewport(composition_layer, layer_viewport->get_viewport_rid(), layer_viewport->get_size());
		} else {
			composition_layer_extension->composition_layer_set_viewport(composition_layer, RID(), Size2i());
		}
	}
}

void OpenXRCompositionLayer::set_use_android_surface(bool in_use_android_surface) {
	if (use_android_surface == in_use_android_surface) {
		return;
	}

	use_android_surface = in_use_android_surface;
	if (use_android_surface) {
		// It's possible that the layer provider is unregistered here (if previously invisible)
		set_layer_viewport(nullptr);
		if (composition_layer_extension) {
			composition_layer_extension->composition_layer_set_use_android_surface(composition_layer, true, android_surface_size);
		}
		// ...and it may not be set up above because of viewport = null, android surface is false, so set it up again:
		if (_should_register()) {
			_setup_composition_layer();
		}
	} else {
		if (composition_layer_extension) {
			composition_layer_extension->composition_layer_set_use_android_surface(composition_layer, false, Size2i());
		}
	}

	notify_property_list_changed();
}

bool OpenXRCompositionLayer::get_use_android_surface() const {
	return use_android_surface;
}

void OpenXRCompositionLayer::set_android_surface_size(Size2i in_size_arg) {
	if (android_surface_size == in_size_arg) {
		return;
	}

	android_surface_size = in_size_arg;
	if (use_android_surface && composition_layer_extension) {
		composition_layer_extension->composition_layer_set_use_android_surface(composition_layer, true, android_surface_size);
	}
}

Size2i OpenXRCompositionLayer::get_android_surface_size() const {
	return android_surface_size;
}

SubViewport *OpenXRCompositionLayer::get_layer_viewport() const {
	return layer_viewport;
}

void OpenXRCompositionLayer::set_enable_hole_punch(bool in_enable) {
	if (enable_hole_punch == in_enable) {
		return;
	}

	enable_hole_punch = in_enable;
	if (_should_use_fallback_node()) {
		if (fallback) {
			_reset_fallback_material();
		} else {
			_create_fallback_node();
		}
	} else if (fallback) {
		_remove_fallback_node();
	}

	update_configuration_warnings();
}

bool OpenXRCompositionLayer::get_enable_hole_punch() const {
	return enable_hole_punch;
}

void OpenXRCompositionLayer::set_sort_order(int in_order_arg) {
	sort_order = in_order_arg;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_sort_order(composition_layer, in_order_arg);
	}
	update_configuration_warnings();
}

int OpenXRCompositionLayer::get_sort_order() const {
	return sort_order;
}

void OpenXRCompositionLayer::set_alpha_blend(bool in_alpha_blend) {
	alpha_blend = in_alpha_blend;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_alpha_blend(composition_layer, in_alpha_blend);
	}
	if (fallback) {
		_reset_fallback_material();
	}
}

bool OpenXRCompositionLayer::get_alpha_blend() const {
	return alpha_blend;
}

bool OpenXRCompositionLayer::is_natively_supported() const {
	if (composition_layer_extension && openxr_api) {
		return composition_layer_extension->is_available(_get_openxr_type());
	}
	return false;
}

void OpenXRCompositionLayer::set_protected_content(bool in_protected_content) {
	if (protected_content == in_protected_content) {
		return;
	}
	protected_content = in_protected_content;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_protected_content(composition_layer, in_protected_content);
	}
}

bool OpenXRCompositionLayer::is_protected_content() const {
	return protected_content;
}

void OpenXRCompositionLayer::set_min_filter(Filter in_mode) {
	if (min_filter == in_mode) {
		return;
	}
	min_filter = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_min_filter(composition_layer, (OpenXRCompositionLayerExtension::Filter)in_mode);
	}
}

OpenXRCompositionLayer::Filter OpenXRCompositionLayer::get_min_filter() const {
	return min_filter;
}

void OpenXRCompositionLayer::set_mag_filter(Filter in_mode) {
	if (mag_filter == in_mode) {
		return;
	}
	mag_filter = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_mag_filter(composition_layer, (OpenXRCompositionLayerExtension::Filter)in_mode);
	}
}

OpenXRCompositionLayer::Filter OpenXRCompositionLayer::get_mag_filter() const {
	return mag_filter;
}

void OpenXRCompositionLayer::set_mipmap_mode(MipmapMode in_mode) {
	if (mipmap_mode == in_mode) {
		return;
	}
	mipmap_mode = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_mipmap_mode(composition_layer, (OpenXRCompositionLayerExtension::MipmapMode)in_mode);
	}
}

OpenXRCompositionLayer::MipmapMode OpenXRCompositionLayer::get_mipmap_mode() const {
	return mipmap_mode;
}

void OpenXRCompositionLayer::set_horizontal_wrap(Wrap in_mode) {
	if (horizontal_wrap == in_mode) {
		return;
	}
	horizontal_wrap = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_horizontal_wrap(composition_layer, (OpenXRCompositionLayerExtension::Wrap)in_mode);
	}
}

OpenXRCompositionLayer::Wrap OpenXRCompositionLayer::get_horizontal_wrap() const {
	return horizontal_wrap;
}

void OpenXRCompositionLayer::set_vertical_wrap(Wrap in_mode) {
	if (vertical_wrap == in_mode) {
		return;
	}
	vertical_wrap = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_vertical_wrap(composition_layer, (OpenXRCompositionLayerExtension::Wrap)in_mode);
	}
}

OpenXRCompositionLayer::Wrap OpenXRCompositionLayer::get_vertical_wrap() const {
	return vertical_wrap;
}

void OpenXRCompositionLayer::set_red_swizzle(Swizzle in_mode) {
	if (red_swizzle == in_mode) {
		return;
	}
	red_swizzle = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_red_swizzle(composition_layer, (OpenXRCompositionLayerExtension::Swizzle)in_mode);
	}
}

OpenXRCompositionLayer::Swizzle OpenXRCompositionLayer::get_red_swizzle() const {
	return red_swizzle;
}

void OpenXRCompositionLayer::set_green_swizzle(Swizzle in_mode) {
	if (green_swizzle == in_mode) {
		return;
	}
	green_swizzle = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_green_swizzle(composition_layer, (OpenXRCompositionLayerExtension::Swizzle)in_mode);
	}
}

OpenXRCompositionLayer::Swizzle OpenXRCompositionLayer::get_green_swizzle() const {
	return green_swizzle;
}

void OpenXRCompositionLayer::set_blue_swizzle(Swizzle in_mode) {
	if (blue_swizzle == in_mode) {
		return;
	}
	blue_swizzle = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_blue_swizzle(composition_layer, (OpenXRCompositionLayerExtension::Swizzle)in_mode);
	}
}

OpenXRCompositionLayer::Swizzle OpenXRCompositionLayer::get_blue_swizzle() const {
	return blue_swizzle;
}

void OpenXRCompositionLayer::set_alpha_swizzle(Swizzle in_mode) {
	if (alpha_swizzle == in_mode) {
		return;
	}
	alpha_swizzle = in_mode;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_alpha_swizzle(composition_layer, (OpenXRCompositionLayerExtension::Swizzle)in_mode);
	}
}

OpenXRCompositionLayer::Swizzle OpenXRCompositionLayer::get_alpha_swizzle() const {
	return alpha_swizzle;
}

void OpenXRCompositionLayer::set_max_anisotropy(float in_value) {
	if (max_anisotropy == in_value) {
		return;
	}
	max_anisotropy = in_value;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_max_anisotropy(composition_layer, in_value);
	}
}

float OpenXRCompositionLayer::get_max_anisotropy() const {
	return max_anisotropy;
}

void OpenXRCompositionLayer::set_border_color(const Color &in_color) {
	if (border_color == in_color) {
		return;
	}
	border_color = in_color;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_border_color(composition_layer, in_color);
	}
}

Color OpenXRCompositionLayer::get_border_color() const {
	return border_color;
}

void OpenXRCompositionLayer::set_eye_visibility(EyeVisibility in_eye_visibility) {
	if (eye_visibility == in_eye_visibility) {
		return;
	}
	eye_visibility = in_eye_visibility;
	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_eye_visibility(composition_layer, (OpenXRCompositionLayerExtension::EyeVisibility)in_eye_visibility);
	}
}

OpenXRCompositionLayer::EyeVisibility OpenXRCompositionLayer::get_eye_visibility() const {
	return eye_visibility;
}

Ref<JavaObject> OpenXRCompositionLayer::get_android_surface() {
	if (composition_layer_extension) {
		return composition_layer_extension->composition_layer_get_android_surface(composition_layer);
	}
	return Ref<JavaObject>();
}

Vector2 OpenXRCompositionLayer::intersects_ray(const Vector3 &in_origin, const Vector3 &in_direction) const {
	return Vector2(-1.0, -1.0);
}

void OpenXRCompositionLayer::_reset_fallback_material() {
	RETURN_IF_NULL(fallback);

	if (fallback->get_mesh().is_null()) {
		return;
	}

	if (enable_hole_punch && !Engine::get_singleton()->is_editor_hint() && is_natively_supported()) {
		Ref<ShaderMaterial> material = fallback->get_surface_override_material(0);
		if (material.is_null()) {
			Ref<Shader> shader;
			shader.instantiate();
			shader->set_code(HOLE_PUNCH_SHADER_CODE);

			material.instantiate();
			material->set_shader(shader);

			fallback->set_surface_override_material(0, material);
		}
	} else if (layer_viewport) {
		Ref<StandardMaterial3D> material = fallback->get_surface_override_material(0);
		if (material.is_null()) {
			material.instantiate();
			material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
			material->set_local_to_scene(true);
			fallback->set_surface_override_material(0, material);
		}

		material->set_flag(StandardMaterial3D::FLAG_DISABLE_DEPTH_TEST, !enable_hole_punch);
		material->set_transparency(get_alpha_blend() ? StandardMaterial3D::TRANSPARENCY_ALPHA : StandardMaterial3D::TRANSPARENCY_DISABLED);
		material->set_texture(StandardMaterial3D::TEXTURE_ALBEDO, layer_viewport->get_texture());
	} else {
		fallback->set_surface_override_material(0, Ref<Material>());
	}
}

void OpenXRCompositionLayer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			composition_layer_nodes.push_back(this);

			for (OpenXRExtensionWrapper *extension : OpenXRAPI::get_registered_extension_wrappers()) {
				extension_property_values.merge(extension->get_viewport_composition_layer_extension_property_defaults());
			}
			if (composition_layer_extension) {
				composition_layer_extension->composition_layer_set_extension_property_values(composition_layer, extension_property_values);
			}
		} break;
		case NOTIFICATION_START: {
			if (!fallback && _should_use_fallback_node()) {
				_create_fallback_node();
			}
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			if (fallback) {
				if (should_update_fallback_mesh) {
					fallback->set_mesh(_create_fallback_mesh());
					_reset_fallback_material();
					should_update_fallback_mesh = false;
				}
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_natively_supported() && openxr_session_running && is_inside_stage()) {
				if (is_visible_in_stage()) {
					_setup_composition_layer();
					update_transform();
				} else {
					_clear_composition_layer();
				}
			}
			update_configuration_warnings();
		} break;
		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED:
		case NOTIFICATION_TRANSFORM_CHANGED: {
			update_transform();
			update_configuration_warnings();
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			if (layer_viewport && is_viewport_in_use(layer_viewport)) {
				_clear_composition_layer();
			} else if (openxr_session_running && is_visible_in_stage()) {
				_setup_composition_layer();
			}
			update_transform();
		} break;
		case NOTIFICATION_PARENTED: {
			// Enables NOTIFICATION_LOCAL_TRANSFORM_CHANGED when XROrigin3D or XRCamera3D are the parents
			// since that notification happens less frequently than NOTIFICATION_TRANSFORM_CHANGED.
			bool parent_is_xr_camera = Object::cast_to<XRCamera3D>(get_parent()) != nullptr;
			bool parent_is_xr_origin = Object::cast_to<XROrigin3D>(get_parent()) != nullptr;
			bool enable_local_transform_notification = parent_is_xr_camera || parent_is_xr_origin;
			set_notify_local_transform(enable_local_transform_notification);
			set_notify_transform(!enable_local_transform_notification);

			update_transform();
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			// This will clean up existing resources.
			_clear_composition_layer();
		} break;
	}
}

void OpenXRCompositionLayer::_get_property_list(List<PropertyInfo> *in_property_list) const {
	List<PropertyInfo> extension_properties;
	for (OpenXRExtensionWrapper *extension : OpenXRAPI::get_registered_extension_wrappers()) {
		extension->get_viewport_composition_layer_extension_properties(&extension_properties);
	}

	for (const PropertyInfo &pinfo : extension_properties) {
		StringName prop_name = pinfo.name;
		if (!String(prop_name).contains_char('/')) {
			PRINT_WARNING_ONCE(vformat("Discarding OpenXRCompositionLayer property name '%s' from extension because it doesn't contain a '/'."));
			continue;
		}
		in_property_list->push_back(pinfo);
	}
}

bool OpenXRCompositionLayer::_get(const StringName &in_property, Variant &out_value_arg) const {
	if (extension_property_values.has(in_property)) {
		out_value_arg = extension_property_values[in_property];
		return true;
	}

	return false;
}

bool OpenXRCompositionLayer::_set(const StringName &in_property, const Variant &in_value) {
	extension_property_values[in_property] = in_value;

	if (composition_layer_extension) {
		composition_layer_extension->composition_layer_set_extension_property_values(composition_layer, extension_property_values);
	}

	return true;
}

void OpenXRCompositionLayer::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "layer_viewport") {
		if (use_android_surface) {
			in_property.usage &= ~PROPERTY_USAGE_EDITOR;
		} else {
			in_property.usage |= PROPERTY_USAGE_EDITOR;
		}
	} else if (in_property.name == "android_surface_size") {
		if (use_android_surface) {
			in_property.usage |= PROPERTY_USAGE_EDITOR;
		} else {
			in_property.usage &= ~PROPERTY_USAGE_EDITOR;
		}
	}
}

XRCamera3D *OpenXRCompositionLayer::_get_xrcamera3d_ancestor() const {
	Entity *parent = get_parent();
	while (parent != nullptr) {
		XRCamera3D *camera = Object::cast_to<XRCamera3D>(parent);
		if (camera != nullptr) {
			return camera;
		}

		parent = parent->get_parent();
	}
	return nullptr;
}

PackedStringArray OpenXRCompositionLayer::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (!get_transform().basis.is_orthonormal()) {
		warnings.push_back(RTR("OpenXR composition layers must have orthonormalized transforms (ie. no scale or shearing)."));
	}

	if (enable_hole_punch && get_sort_order() >= 0) {
		warnings.push_back(RTR("Hole punching won't work as expected unless the sort order is less than zero."));
	}

	return warnings;
}
