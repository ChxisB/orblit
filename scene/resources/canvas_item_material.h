/**************************************************************************/
/*  canvas_item_material.h                                                */

#pragma once

#include "scene/resources/material.h"

class CanvasItemMaterial : public Material {
	ORBLIT_CLASS(CanvasItemMaterial, Material);

public:
	enum BlendMode {
		BLEND_MODE_MIX,
		BLEND_MODE_ADD,
		BLEND_MODE_SUB,
		BLEND_MODE_MUL,
		BLEND_MODE_PREMULT_ALPHA,
		BLEND_MODE_DISABLED
	};

	enum LightMode {
		LIGHT_MODE_NORMAL,
		LIGHT_MODE_UNSHADED,
		LIGHT_MODE_LIGHT_ONLY
	};

private:
	union MaterialKey {
		struct {
			uint32_t blend_mode : 4;
			uint32_t light_mode : 4;
			uint32_t particles_animation : 1;
			uint32_t invalid_key : 1;
		};

		uint32_t key = 0;

		static uint32_t hash(const MaterialKey &in_key) {
			return hash_murmur3_one_32(in_key.key);
		}
		bool operator==(const MaterialKey &in_key) const {
			return key == in_key.key;
		}
	};

	struct ShaderNames {
		StringName particles_anim_h_frames;
		StringName particles_anim_v_frames;
		StringName particles_anim_loop;
	};

	static ShaderNames *shader_names;

	struct ShaderData {
		RID shader;
		int users = 0;
	};

	static HashMap<MaterialKey, ShaderData, MaterialKey> shader_map;

	MaterialKey current_key;

	_FORCE_INLINE_ MaterialKey _compute_key() const {
		MaterialKey mk;
		mk.key = 0;
		mk.blend_mode = blend_mode;
		mk.light_mode = light_mode;
		mk.particles_animation = particles_animation;
		return mk;
	}

	static Mutex material_mutex;
	static SelfList<CanvasItemMaterial>::List dirty_materials;
	SelfList<CanvasItemMaterial> element;

	void _update_shader();
	_FORCE_INLINE_ void _queue_shader_change();

	BlendMode blend_mode = BLEND_MODE_MIX;
	LightMode light_mode = LIGHT_MODE_NORMAL;
	bool particles_animation = false;

	// Proper values set in constructor.
	int particles_anim_h_frames = 0;
	int particles_anim_v_frames = 0;
	bool particles_anim_loop = false;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_blend_mode(BlendMode in_blend_mode);
	BlendMode get_blend_mode() const;

	void set_light_mode(LightMode in_light_mode);
	LightMode get_light_mode() const;

	void set_particles_animation(bool in_particles_anim);
	bool get_particles_animation() const;

	void set_particles_anim_h_frames(int in_frames);
	int get_particles_anim_h_frames() const;
	void set_particles_anim_v_frames(int in_frames);
	int get_particles_anim_v_frames() const;

	void set_particles_anim_loop(bool in_loop);
	bool get_particles_anim_loop() const;

	static void init_shaders();
	static void finish_shaders();
	static void flush_changes();

	virtual RID get_shader_rid() const override;

	virtual Shader::Mode get_shader_mode() const override;

	CanvasItemMaterial();
	virtual ~CanvasItemMaterial();
};

DECLARE_VARIANT_ENUM(CanvasItemMaterial::BlendMode)
DECLARE_VARIANT_ENUM(CanvasItemMaterial::LightMode)
