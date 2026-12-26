/**************************************************************************/
/*  interior_material_3d.h                                                */

#pragma once

#include "core/os/mutex.h"
#include "scene/resources/material.h"
#include "scene/resources/texture.h"

// Windows with rooms behind them, drawn on a flat face. See interior_shader.h.
class InteriorMaterial3D final : public Material {
	ORBLIT_CLASS(InteriorMaterial3D, Material);

private:
	Vector2i rooms;
	real_t room_depth = 0.0;
	Color wall_color;
	Color floor_color;
	Color ceiling_color;
	Color frame_color;
	real_t frame_width = 0.0;
	Color light_color;
	real_t light_energy = 0.0;
	real_t lit_share = 0.0;
	real_t unlit_energy = 0.0;
	Ref<Texture2D> back_texture;

	static Mutex shader_mutex;
	static RID shader;
	mutable bool shader_set = false;

	static void _update_shader();
	void _set_shader_value(const StringName &in_name, const Variant &in_value);

protected:
	static void register_members();
	virtual bool _can_do_next_pass() const override { return true; }
	virtual bool _can_use_render_priority() const override { return true; }

public:
	void set_rooms(const Vector2i &in_rooms);
	Vector2i get_rooms() const;
	void set_room_depth(real_t in_depth);
	real_t get_room_depth() const;
	void set_wall_color(const Color &in_color);
	Color get_wall_color() const;
	void set_floor_color(const Color &in_color);
	Color get_floor_color() const;
	void set_ceiling_color(const Color &in_color);
	Color get_ceiling_color() const;
	void set_frame_color(const Color &in_color);
	Color get_frame_color() const;
	void set_frame_width(real_t in_width);
	real_t get_frame_width() const;
	void set_light_color(const Color &in_color);
	Color get_light_color() const;
	void set_light_energy(real_t in_energy);
	real_t get_light_energy() const;
	void set_lit_share(real_t in_share);
	real_t get_lit_share() const;
	void set_unlit_energy(real_t in_energy);
	real_t get_unlit_energy() const;
	void set_back_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_back_texture() const;

	virtual Shader::Mode get_shader_mode() const override;
	virtual RID get_shader_rid() const override;
	virtual RID get_rid() const override;

	static void cleanup_shader();

	InteriorMaterial3D();
};
