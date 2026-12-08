/**************************************************************************/
/*  light_planar.cpp                                                          */

#include "light_planar.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

void Light2D::owner_changed_notify() {
	// For cases where owner changes _after_ entering tree (as example, editor editing).
	_update_light_visibility();
}

void Light2D::_update_light_visibility() {
	if (!is_inside_stage()) {
		return;
	}

	bool editor_ok = true;

#ifdef TOOLS_ENABLED
	if (editor_only) {
		if (!Engine::get_singleton()->is_editor_hint()) {
			editor_ok = false;
		} else {
			editor_ok = (get_stage()->get_edited_scene_root() && (this == get_stage()->get_edited_scene_root() || get_owner() == get_stage()->get_edited_scene_root()));
		}
	}
#else
	if (editor_only) {
		editor_ok = false;
	}
#endif // TOOLS_ENABLED

	RS::get_singleton()->canvas_light_set_enabled(canvas_light, enabled && is_visible_in_stage() && editor_ok);
}

void Light2D::set_enabled(bool in_enabled) {
	enabled = in_enabled;
	_update_light_visibility();
}

bool Light2D::is_enabled() const {
	return enabled;
}

void Light2D::set_editor_only(bool in_editor_only) {
	editor_only = in_editor_only;
	_update_light_visibility();
}

bool Light2D::is_editor_only() const {
	return editor_only;
}

void Light2D::set_color(const Color &in_color) {
	color = in_color;
	RS::get_singleton()->canvas_light_set_color(canvas_light, color);
}

Color Light2D::get_color() const {
	return color;
}

void Light2D::set_height(real_t in_height_arg) {
	height = in_height_arg;
	RS::get_singleton()->canvas_light_set_height(canvas_light, height);
}

real_t Light2D::get_height() const {
	return height;
}

void Light2D::set_energy(real_t in_energy) {
	energy = in_energy;
	RS::get_singleton()->canvas_light_set_energy(canvas_light, energy);
}

real_t Light2D::get_energy() const {
	return energy;
}

void Light2D::set_z_range_min(int in_min_z) {
	z_min = in_min_z;
	RS::get_singleton()->canvas_light_set_z_range(canvas_light, z_min, z_max);
}

int Light2D::get_z_range_min() const {
	return z_min;
}

void Light2D::set_z_range_max(int in_max_z) {
	z_max = in_max_z;
	RS::get_singleton()->canvas_light_set_z_range(canvas_light, z_min, z_max);
}

int Light2D::get_z_range_max() const {
	return z_max;
}

void Light2D::set_layer_range_min(int in_min_layer) {
	layer_min = in_min_layer;
	RS::get_singleton()->canvas_light_set_layer_range(canvas_light, layer_min, layer_max);
}

int Light2D::get_layer_range_min() const {
	return layer_min;
}

void Light2D::set_layer_range_max(int in_max_layer) {
	layer_max = in_max_layer;
	RS::get_singleton()->canvas_light_set_layer_range(canvas_light, layer_min, layer_max);
}

int Light2D::get_layer_range_max() const {
	return layer_max;
}

void Light2D::set_item_cull_mask(int in_mask_arg) {
	item_mask = in_mask_arg;
	RS::get_singleton()->canvas_light_set_item_cull_mask(canvas_light, item_mask);
}

int Light2D::get_item_cull_mask() const {
	return item_mask;
}

void Light2D::set_item_shadow_cull_mask(int in_mask_arg) {
	item_shadow_mask = in_mask_arg;
	RS::get_singleton()->canvas_light_set_item_shadow_cull_mask(canvas_light, item_shadow_mask);
}

int Light2D::get_item_shadow_cull_mask() const {
	return item_shadow_mask;
}

void Light2D::set_shadow_enabled(bool in_enabled) {
	shadow = in_enabled;
	RS::get_singleton()->canvas_light_set_shadow_enabled(canvas_light, shadow);
}

bool Light2D::is_shadow_enabled() const {
	return shadow;
}

void Light2D::set_shadow_filter(ShadowFilter in_filter) {
	RETURN_IF_BAD_INDEX(in_filter, SHADOW_FILTER_MAX);
	shadow_filter = in_filter;
	RS::get_singleton()->canvas_light_set_shadow_filter(canvas_light, RenderingSystemEnums::CanvasLightShadowFilter(in_filter));
	notify_property_list_changed();
}

Light2D::ShadowFilter Light2D::get_shadow_filter() const {
	return shadow_filter;
}

void Light2D::set_shadow_color(const Color &in_shadow_color) {
	shadow_color = in_shadow_color;
	RS::get_singleton()->canvas_light_set_shadow_color(canvas_light, shadow_color);
}

Color Light2D::get_shadow_color() const {
	return shadow_color;
}

void Light2D::set_blend_mode(BlendMode in_mode) {
	blend_mode = in_mode;
	RS::get_singleton()->canvas_light_set_blend_mode(_get_light(), RenderingSystemEnums::CanvasLightBlendMode(in_mode));
}

Light2D::BlendMode Light2D::get_blend_mode() const {
	return blend_mode;
}

void Light2D::_physics_interpolated_changed() {
	RenderingSystem::get_singleton()->canvas_light_set_interpolated(canvas_light, is_physics_interpolated());
}

void Light2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_CANVAS: {
			RS::get_singleton()->canvas_light_attach_to_canvas(canvas_light, get_canvas());
			_update_light_visibility();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			RS::get_singleton()->canvas_light_set_transform(canvas_light, get_global_transform());
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_light_visibility();
		} break;

		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			if (is_visible_in_stage() && is_physics_interpolated_and_enabled()) {
				// Explicitly make sure the transform is up to date in RenderingSystem before
				// resetting. This is necessary because NOTIFICATION_TRANSFORM_CHANGED
				// is normally deferred, and a client change to transform will not always be sent
				// before the reset, so we need to guarantee this.
				RS::get_singleton()->canvas_light_set_transform(canvas_light, get_global_transform());
				RS::get_singleton()->canvas_light_reset_physics_interpolation(canvas_light);
			}
		} break;

		case NOTIFICATION_EXIT_CANVAS: {
			RS::get_singleton()->canvas_light_attach_to_canvas(canvas_light, RID());
			_update_light_visibility();
		} break;
	}
}

void Light2D::set_shadow_smooth(real_t in_amount) {
	shadow_smooth = in_amount;
	RS::get_singleton()->canvas_light_set_shadow_smooth(canvas_light, shadow_smooth);
}

real_t Light2D::get_shadow_smooth() const {
	return shadow_smooth;
}

void Light2D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (shadow && in_property.name == "shadow_filter_smooth" && shadow_filter == SHADOW_FILTER_NONE) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

void Light2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &Light2D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &Light2D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_editor_only", "editor_only"), &Light2D::set_editor_only);
	ClassRegistry::bind_method(D_METHOD("is_editor_only"), &Light2D::is_editor_only);

	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &Light2D::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &Light2D::get_color);

	ClassRegistry::bind_method(D_METHOD("set_energy", "energy"), &Light2D::set_energy);
	ClassRegistry::bind_method(D_METHOD("get_energy"), &Light2D::get_energy);

	ClassRegistry::bind_method(D_METHOD("set_z_range_min", "z"), &Light2D::set_z_range_min);
	ClassRegistry::bind_method(D_METHOD("get_z_range_min"), &Light2D::get_z_range_min);

	ClassRegistry::bind_method(D_METHOD("set_z_range_max", "z"), &Light2D::set_z_range_max);
	ClassRegistry::bind_method(D_METHOD("get_z_range_max"), &Light2D::get_z_range_max);

	ClassRegistry::bind_method(D_METHOD("set_layer_range_min", "layer"), &Light2D::set_layer_range_min);
	ClassRegistry::bind_method(D_METHOD("get_layer_range_min"), &Light2D::get_layer_range_min);

	ClassRegistry::bind_method(D_METHOD("set_layer_range_max", "layer"), &Light2D::set_layer_range_max);
	ClassRegistry::bind_method(D_METHOD("get_layer_range_max"), &Light2D::get_layer_range_max);

	ClassRegistry::bind_method(D_METHOD("set_item_cull_mask", "item_cull_mask"), &Light2D::set_item_cull_mask);
	ClassRegistry::bind_method(D_METHOD("get_item_cull_mask"), &Light2D::get_item_cull_mask);

	ClassRegistry::bind_method(D_METHOD("set_item_shadow_cull_mask", "item_shadow_cull_mask"), &Light2D::set_item_shadow_cull_mask);
	ClassRegistry::bind_method(D_METHOD("get_item_shadow_cull_mask"), &Light2D::get_item_shadow_cull_mask);

	ClassRegistry::bind_method(D_METHOD("set_shadow_enabled", "enabled"), &Light2D::set_shadow_enabled);
	ClassRegistry::bind_method(D_METHOD("is_shadow_enabled"), &Light2D::is_shadow_enabled);

	ClassRegistry::bind_method(D_METHOD("set_shadow_smooth", "smooth"), &Light2D::set_shadow_smooth);
	ClassRegistry::bind_method(D_METHOD("get_shadow_smooth"), &Light2D::get_shadow_smooth);

	ClassRegistry::bind_method(D_METHOD("set_shadow_filter", "filter"), &Light2D::set_shadow_filter);
	ClassRegistry::bind_method(D_METHOD("get_shadow_filter"), &Light2D::get_shadow_filter);

	ClassRegistry::bind_method(D_METHOD("set_shadow_color", "shadow_color"), &Light2D::set_shadow_color);
	ClassRegistry::bind_method(D_METHOD("get_shadow_color"), &Light2D::get_shadow_color);

	ClassRegistry::bind_method(D_METHOD("set_blend_mode", "mode"), &Light2D::set_blend_mode);
	ClassRegistry::bind_method(D_METHOD("get_blend_mode"), &Light2D::get_blend_mode);

	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &Light2D::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &Light2D::get_height);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_only"), "set_editor_only", "is_editor_only");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_energy", "get_energy");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_mode", PROPERTY_HINT_ENUM, "Add,Subtract,Mix"), "set_blend_mode", "get_blend_mode");
	ADD_GROUP("Range", "range_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "range_z_min", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::CANVAS_ITEM_Z_MIN) + "," + itos(RenderingSystemEnums::CANVAS_ITEM_Z_MAX) + ",1"), "set_z_range_min", "get_z_range_min");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "range_z_max", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::CANVAS_ITEM_Z_MIN) + "," + itos(RenderingSystemEnums::CANVAS_ITEM_Z_MAX) + ",1"), "set_z_range_max", "get_z_range_max");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "range_layer_min", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::CANVAS_LAYER_MIN) + "," + itos(RenderingSystemEnums::CANVAS_LAYER_MAX) + ",1"), "set_layer_range_min", "get_layer_range_min");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "range_layer_max", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::CANVAS_LAYER_MIN) + "," + itos(RenderingSystemEnums::CANVAS_LAYER_MAX) + ",1"), "set_layer_range_max", "get_layer_range_max");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "range_item_cull_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_item_cull_mask", "get_item_cull_mask");

	ADD_GROUP("Shadow", "shadow_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shadow_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_shadow_enabled", "is_shadow_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shadow_color"), "set_shadow_color", "get_shadow_color");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_filter", PROPERTY_HINT_ENUM, "None (Fast),PCF5 (Average),PCF13 (Slow)"), "set_shadow_filter", "get_shadow_filter");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shadow_filter_smooth", PROPERTY_HINT_RANGE, "0,64,0.1"), "set_shadow_smooth", "get_shadow_smooth");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_item_cull_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_item_shadow_cull_mask", "get_item_shadow_cull_mask");

	BIND_ENUM_VALUE(SHADOW_FILTER_NONE);
	BIND_ENUM_VALUE(SHADOW_FILTER_PCF5);
	BIND_ENUM_VALUE(SHADOW_FILTER_PCF13);

	BIND_ENUM_VALUE(BLEND_MODE_ADD);
	BIND_ENUM_VALUE(BLEND_MODE_SUB);
	BIND_ENUM_VALUE(BLEND_MODE_MIX);
}

Light2D::Light2D() {
	canvas_light = RenderingSystem::get_singleton()->canvas_light_create();
	set_notify_transform(true);
}

Light2D::~Light2D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(canvas_light);
}

//////////////////////////////

#ifdef DEBUG_ENABLED
Dictionary PointLight2D::_edit_get_state() const {
	Dictionary state = Entity2D::_edit_get_state();
	state["offset"] = get_texture_offset();
	return state;
}

void PointLight2D::_edit_set_state(const Dictionary &in_state_arg) {
	Entity2D::_edit_set_state(in_state_arg);
	set_texture_offset(in_state_arg["offset"]);
}

void PointLight2D::_edit_set_pivot(const Point2 &in_pivot) {
	set_position(get_transform().xform(in_pivot));
	set_texture_offset(get_texture_offset() - in_pivot);
}

Point2 PointLight2D::_edit_get_pivot() const {
	return Vector2();
}

bool PointLight2D::_edit_use_pivot() const {
	return true;
}

Rect2 PointLight2D::_edit_get_rect() const {
	if (texture.is_null()) {
		return Rect2();
	}

	Size2 s = texture->get_size() * _scale;
	return Rect2(texture_offset - s / 2.0, s);
}

bool PointLight2D::_edit_use_rect() const {
	return texture.is_valid();
}
#endif // DEBUG_ENABLED

Rect2 PointLight2D::get_anchorable_rect() const {
	if (texture.is_null()) {
		return Rect2();
	}

	Size2 s = texture->get_size() * _scale;
	return Rect2(texture_offset - s / 2.0, s);
}

void PointLight2D::set_texture(const Ref<Texture2D> &in_texture) {
	// The renderer still holds the old texture until the new one is set, so keep it alive to the end of this call.
	const Ref<Texture2D> previous = texture;
	texture = in_texture;
	if (texture.is_valid()) {
#ifdef DEBUG_ENABLED
		if (
				in_texture->is_class("AtlasTexture") ||
				in_texture->is_class("CameraTexture") ||
				in_texture->is_class("CanvasTexture") ||
				in_texture->is_class("MeshTexture") ||
				in_texture->is_class("Texture2DRD") ||
				in_texture->is_class("ViewportTexture")) {
			PRINT_WARNING(vformat("%s cannot be used as a PointLight2D texture (%s). As a workaround, assign the value returned by %s's `get_image()` instead.", in_texture->get_class(), get_path(), in_texture->get_class()));
		}
#endif

		RS::get_singleton()->canvas_light_set_texture(_get_light(), texture->get_rid());
	} else {
		RS::get_singleton()->canvas_light_set_texture(_get_light(), RID());
	}

	update_configuration_warnings();
}

Ref<Texture2D> PointLight2D::get_texture() const {
	return texture;
}

void PointLight2D::set_texture_offset(const Vector2 &in_offset_arg) {
	texture_offset = in_offset_arg;
	RS::get_singleton()->canvas_light_set_texture_offset(_get_light(), texture_offset);
	item_rect_changed();
}

Vector2 PointLight2D::get_texture_offset() const {
	return texture_offset;
}

PackedStringArray PointLight2D::get_configuration_warnings() const {
	PackedStringArray warnings = Light2D::get_configuration_warnings();

	if (texture.is_null()) {
		warnings.push_back(RTR("A texture with the shape of the light must be supplied to the \"Texture\" property."));
	}

	return warnings;
}

void PointLight2D::set_texture_scale(real_t in_scale) {
	_scale = in_scale;
	// Avoid having 0 scale values, can lead to errors in physics and rendering.
	if (_scale == 0) {
		_scale = CMP_EPSILON;
	}
	RS::get_singleton()->canvas_light_set_texture_scale(_get_light(), _scale);
	item_rect_changed();
}

real_t PointLight2D::get_texture_scale() const {
	return _scale;
}

void PointLight2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &PointLight2D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &PointLight2D::get_texture);

	ClassRegistry::bind_method(D_METHOD("set_texture_offset", "texture_offset"), &PointLight2D::set_texture_offset);
	ClassRegistry::bind_method(D_METHOD("get_texture_offset"), &PointLight2D::get_texture_offset);

	ClassRegistry::bind_method(D_METHOD("set_texture_scale", "texture_scale"), &PointLight2D::set_texture_scale);
	ClassRegistry::bind_method(D_METHOD("get_texture_scale"), &PointLight2D::get_texture_scale);

	// Only allow texture types that display correctly.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D,-AtlasTexture,-CameraTexture,-CanvasTexture,-MeshTexture,-StreamedTexture2D,-Texture2DRD,-ViewportTexture"), "set_texture", "get_texture");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_texture_offset", "get_texture_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "texture_scale", PROPERTY_HINT_RANGE, "0.01,50,0.01"), "set_texture_scale", "get_texture_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0,1024,1,or_greater,suffix:px"), "set_height", "get_height");
}

PointLight2D::PointLight2D() {
	RS::get_singleton()->canvas_light_set_mode(_get_light(), RenderingSystemEnums::CANVAS_LIGHT_MODE_POINT);
	set_hide_clip_children(true);
}

//////////

Ref<Image> SpotLight2D::make_cone_image(real_t in_cone_angle, real_t in_softness) {
	// A cosine compare avoids an atan2 for each pixel.
	const real_t half_angle = Math::deg_to_rad(in_cone_angle) / 2.0;
	const real_t cos_outer = Math::cos(half_angle);
	const real_t sin_outer = Math::sin(half_angle);
	const real_t cos_inner = Math::cos(half_angle * (1.0 - in_softness));
	const real_t center = CONE_TEXTURE_SIZE / 2.0;

	Ref<Image> image = Image::create_empty(CONE_TEXTURE_SIZE, CONE_TEXTURE_SIZE, false, Image::FORMAT_RGBA8);
	for (int y = 0; y < CONE_TEXTURE_SIZE; y++) {
		for (int x = 0; x < CONE_TEXTURE_SIZE; x++) {
			const Vector2 from_centre = Vector2(x + 0.5 - center, y + 0.5 - center) / center;
			const real_t reach = CLAMP(1.0 - from_centre.length(), 0.0, 1.0);
			// A hard edge still fades over about one texel, or it steps when scaled up.
			const real_t fade = MAX(cos_inner - cos_outer, sin_outer / MAX(from_centre.length() * center, 1.0));
			real_t cone = CLAMP((from_centre.normalized().x - cos_outer) / fade, 0.0, 1.0);
			cone = cone * cone * (3.0 - 2.0 * cone);
			image->set_pixel(x, y, Color(1, 1, 1, reach * cone));
		}
	}
	return image;
}

void SpotLight2D::_update_texture() {
	set_texture(ImageTexture::create_from_image(make_cone_image(cone_angle, softness)));
}

void SpotLight2D::_rebuild_texture_if_built() {
	// A scene sets both settings before the light enters the stage. Building only then makes one texture, not three.
	if (get_texture().is_valid()) {
		_update_texture();
	}
}

void SpotLight2D::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_CANVAS && get_texture().is_null()) {
		_update_texture();
	}
}

void SpotLight2D::set_cone_angle(real_t in_degrees) {
	const real_t clamped = CLAMP(in_degrees, 1.0, 180.0);
	if (clamped == cone_angle) {
		return;
	}
	cone_angle = clamped;
	_rebuild_texture_if_built();
}

real_t SpotLight2D::get_cone_angle() const {
	return cone_angle;
}

void SpotLight2D::set_softness(real_t in_softness) {
	const real_t clamped = CLAMP(in_softness, 0.0, 1.0);
	if (clamped == softness) {
		return;
	}
	softness = clamped;
	_rebuild_texture_if_built();
}

real_t SpotLight2D::get_softness() const {
	return softness;
}

void SpotLight2D::_validate_property(PropertyInfo &in_property) const {
	// The texture is built from the two properties, so it is not stored.
	if (in_property.name == "texture") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void SpotLight2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_cone_angle", "degrees"), &SpotLight2D::set_cone_angle);
	ClassRegistry::bind_method(D_METHOD("get_cone_angle"), &SpotLight2D::get_cone_angle);

	ClassRegistry::bind_method(D_METHOD("set_softness", "softness"), &SpotLight2D::set_softness);
	ClassRegistry::bind_method(D_METHOD("get_softness"), &SpotLight2D::get_softness);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cone_angle", PROPERTY_HINT_RANGE, "1,180,1,degrees"), "set_cone_angle", "get_cone_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "softness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_softness", "get_softness");
}

//////////

void DirectionalLight2D::set_max_distance(real_t in_distance) {
	max_distance = in_distance;
	RS::get_singleton()->canvas_light_set_directional_distance(_get_light(), max_distance);
}

real_t DirectionalLight2D::get_max_distance() const {
	return max_distance;
}

void DirectionalLight2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_max_distance", "pixels"), &DirectionalLight2D::set_max_distance);
	ClassRegistry::bind_method(D_METHOD("get_max_distance"), &DirectionalLight2D::get_max_distance);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_distance", PROPERTY_HINT_RANGE, "0,16384.0,1.0,or_greater,suffix:px"), "set_max_distance", "get_max_distance");
}

DirectionalLight2D::DirectionalLight2D() {
	RS::get_singleton()->canvas_light_set_mode(_get_light(), RenderingSystemEnums::CANVAS_LIGHT_MODE_DIRECTIONAL);
	set_max_distance(max_distance); // Update RenderingSystem.
	set_hide_clip_children(true);
}
