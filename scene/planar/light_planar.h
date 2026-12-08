/**************************************************************************/
/*  light_planar.h                                                            */

#pragma once

#include "scene/planar/entity_planar.h"

class Image;

class Light2D : public Entity2D {
	ORBLIT_CLASS(Light2D, Entity2D);

public:
	enum ShadowFilter {
		SHADOW_FILTER_NONE,
		SHADOW_FILTER_PCF5,
		SHADOW_FILTER_PCF13,
		SHADOW_FILTER_MAX
	};

	enum BlendMode {
		BLEND_MODE_ADD,
		BLEND_MODE_SUB,
		BLEND_MODE_MIX,
	};

private:
	RID canvas_light;
	bool enabled = true;
	bool editor_only = false;
	bool shadow = false;
	Color color = Color(1, 1, 1);
	Color shadow_color = Color(0, 0, 0, 0);
	real_t height = 0.0;
	real_t energy = 1.0;
	int z_min = -1024;
	int z_max = 1024;
	int layer_min = 0;
	int layer_max = 0;
	int item_mask = 1;
	int item_shadow_mask = 1;
	real_t shadow_smooth = 0.0;
	Ref<Texture2D> texture;
	Vector2 texture_offset;
	ShadowFilter shadow_filter = SHADOW_FILTER_NONE;
	BlendMode blend_mode = BLEND_MODE_ADD;

	void _update_light_visibility();

	virtual void owner_changed_notify() override;
	virtual void _physics_interpolated_changed() override;

protected:
	_FORCE_INLINE_ RID _get_light() const { return canvas_light; }
	void _notification(int in_what);
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_enabled(bool in_enabled);
	bool is_enabled() const;

	void set_editor_only(bool in_editor_only);
	bool is_editor_only() const;

	void set_color(const Color &in_color);
	Color get_color() const;

	void set_height(real_t in_height_arg);
	real_t get_height() const;

	void set_energy(real_t in_energy);
	real_t get_energy() const;

	void set_z_range_min(int in_min_z);
	int get_z_range_min() const;

	void set_z_range_max(int in_max_z);
	int get_z_range_max() const;

	void set_layer_range_min(int in_min_layer);
	int get_layer_range_min() const;

	void set_layer_range_max(int in_max_layer);
	int get_layer_range_max() const;

	void set_item_cull_mask(int in_mask_arg);
	int get_item_cull_mask() const;

	void set_item_shadow_cull_mask(int in_mask_arg);
	int get_item_shadow_cull_mask() const;

	void set_shadow_enabled(bool in_enabled);
	bool is_shadow_enabled() const;

	void set_shadow_filter(ShadowFilter in_filter);
	ShadowFilter get_shadow_filter() const;

	void set_shadow_color(const Color &in_shadow_color);
	Color get_shadow_color() const;

	void set_shadow_smooth(real_t in_amount);
	real_t get_shadow_smooth() const;

	void set_blend_mode(BlendMode in_mode);
	BlendMode get_blend_mode() const;

	Light2D();
	~Light2D();
};

DECLARE_VARIANT_ENUM(Light2D::ShadowFilter);
DECLARE_VARIANT_ENUM(Light2D::BlendMode);

class PointLight2D : public Light2D {
	ORBLIT_CLASS(PointLight2D, Light2D);

private:
	real_t _scale = 1.0;
	Ref<Texture2D> texture;
	Vector2 texture_offset;

protected:
	static void register_members();

public:
#ifdef DEBUG_ENABLED
	virtual Dictionary _edit_get_state() const override;
	virtual void _edit_set_state(const Dictionary &in_state_arg) override;

	virtual void _edit_set_pivot(const Point2 &in_pivot) override;
	virtual Point2 _edit_get_pivot() const override;
	virtual bool _edit_use_pivot() const override;

	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_use_rect() const override;
#endif // DEBUG_ENABLED

	virtual Rect2 get_anchorable_rect() const override;

	void set_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_texture() const;

	void set_texture_offset(const Vector2 &in_offset_arg);
	Vector2 get_texture_offset() const;

	void set_texture_scale(real_t in_scale);
	real_t get_texture_scale() const;

	PackedStringArray get_configuration_warnings() const override;

	PointLight2D();
};

class SpotLight2D : public PointLight2D {
	ORBLIT_CLASS(SpotLight2D, PointLight2D);

	// shortcut: 128 px, a hard cone edge blurs when texture_scale passes about 4, raise it if that shows.
	// The back half stays empty so the apex sits on the node origin for any cone angle.
	static constexpr int CONE_TEXTURE_SIZE = 128;

	real_t cone_angle = 60.0;
	real_t softness = 0.3;

	void _update_texture();
	void _rebuild_texture_if_built();

protected:
	void _notification(int in_what);
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	// The cone points along the node's +X axis. Rotate the node to aim it.
	static Ref<Image> make_cone_image(real_t in_cone_angle, real_t in_softness);

	void set_cone_angle(real_t in_degrees);
	real_t get_cone_angle() const;

	void set_softness(real_t in_softness);
	real_t get_softness() const;
};

class DirectionalLight2D : public Light2D {
	ORBLIT_CLASS(DirectionalLight2D, Light2D);

	real_t max_distance = 10000.0;

protected:
	static void register_members();

public:
	void set_max_distance(real_t in_distance);
	real_t get_max_distance() const;

	DirectionalLight2D();
};
