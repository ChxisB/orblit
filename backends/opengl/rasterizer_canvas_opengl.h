/**************************************************************************/
/*  rasterizer_canvas_opengl.h                                             */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/canvas.glsl.gen.h"
#include "backends/opengl/shaders/canvas_occlusion.glsl.gen.h"
#include "backends/opengl/storage/material_storage.h"
#include "systems/rendering/renderer_canvas_render.h"
#include "systems/rendering/rendering_system_enums.h"

class RasterizerCanvasGLES3 : public RendererCanvasRender {
	static RasterizerCanvasGLES3 *singleton;

	_FORCE_INLINE_ void _update_transform_2d_to_mat2x4(const Transform2D &in_transform, float *in_mat2x4);
	_FORCE_INLINE_ void _update_transform_2d_to_mat2x3(const Transform2D &in_transform, float *in_mat2x3);

	_FORCE_INLINE_ void _update_transform_2d_to_mat4(const Transform2D &in_transform, float *in_mat4);
	_FORCE_INLINE_ void _update_transform_to_mat4(const Transform3D &in_transform, float *in_mat4);

	enum {
		INSTANCE_FLAGS_LIGHT_COUNT_SHIFT = 0, // 4 bits for light count.

		INSTANCE_FLAGS_CLIP_RECT_UV = (1 << 4),
		INSTANCE_FLAGS_TRANSPOSE_RECT = (1 << 5),
		INSTANCE_FLAGS_USE_MSDF = (1 << 6),
		INSTANCE_FLAGS_USE_LCD = (1 << 7),

		INSTANCE_FLAGS_NINEPACH_DRAW_CENTER = (1 << 8),
		INSTANCE_FLAGS_NINEPATCH_H_MODE_SHIFT = 9,
		INSTANCE_FLAGS_NINEPATCH_V_MODE_SHIFT = 11,

		INSTANCE_FLAGS_SHADOW_MASKED_SHIFT = 13, // 16 bits.
	};

	enum {
		BATCH_FLAGS_INSTANCING_MASK = 0x7F,
		BATCH_FLAGS_INSTANCING_HAS_COLORS = (1 << 7),
		BATCH_FLAGS_INSTANCING_HAS_CUSTOM_DATA = (1 << 8),

		BATCH_FLAGS_DEFAULT_NORMAL_MAP_USED = (1 << 9),
		BATCH_FLAGS_DEFAULT_SPECULAR_MAP_USED = (1 << 10),
	};

	enum {
		LIGHT_FLAGS_TEXTURE_MASK = 0xFFFF,
		LIGHT_FLAGS_BLEND_SHIFT = 16,
		LIGHT_FLAGS_BLEND_MASK = (3 << 16),
		LIGHT_FLAGS_BLEND_MODE_ADD = (0 << 16),
		LIGHT_FLAGS_BLEND_MODE_SUB = (1 << 16),
		LIGHT_FLAGS_BLEND_MODE_MIX = (2 << 16),
		LIGHT_FLAGS_BLEND_MODE_MASK = (3 << 16),
		LIGHT_FLAGS_HAS_SHADOW = (1 << 20),
		LIGHT_FLAGS_FILTER_SHIFT = 22

	};

	enum {
		MAX_RENDER_ITEMS = 256 * 1024,
		MAX_LIGHT_TEXTURES = 1024,
		MAX_LIGHTS_PER_ITEM = 16,
		DEFAULT_MAX_LIGHTS_PER_RENDER = 256,
	};

	/******************/
	/**** LIGHTING ****/
	/******************/

	struct CanvasLight {
		RID texture;
		struct {
			bool enabled = false;
			float z_far;
			float y_offset;
			Transform2D directional_xform;
		} shadow;
	};

	RID_Owner<CanvasLight> canvas_light_owner;

	struct OccluderPolygon {
		RenderingSystemEnums::CanvasOccluderPolygonCullMode cull_mode = RenderingSystemEnums::CANVAS_OCCLUDER_POLYGON_CULL_DISABLED;
		int line_point_count = 0;
		GLuint vertex_buffer = 0;
		GLuint vertex_array = 0;
		GLuint index_buffer = 0;

		int sdf_point_count = 0;
		int sdf_index_count = 0;
		GLuint sdf_vertex_buffer = 0;
		GLuint sdf_vertex_array = 0;
		GLuint sdf_index_buffer = 0;
		bool sdf_is_lines = false;
	};

	RID_Owner<OccluderPolygon> occluder_polygon_owner;

	void _update_shadow_atlas();

	struct {
		CanvasOcclusionShaderGLES3 shader;
		RID shader_version;
	} shadow_render;

	struct LightUniform {
		float matrix[8]; //light to texture coordinate matrix
		float shadow_matrix[8]; //light to shadow coordinate matrix
		float color[4];

		uint8_t shadow_color[4];
		uint32_t flags; //index to light texture
		float shadow_pixel_size;
		float height;

		float position[2];
		float shadow_z_far_inv;
		float shadow_y_ofs;

		float atlas_rect[4];
	};

	static_assert(sizeof(LightUniform) % 16 == 0, "2D light UBO size must be a multiple of 16 bytes");

public:
	enum {
		BASE_UNIFORM_LOCATION = 0,
		LIGHT_UNIFORM_LOCATION = 1,
		INSTANCE_UNIFORM_LOCATION = 2,
		MATERIAL_UNIFORM_LOCATION = 3,
	};

	struct StateBuffer {
		float canvas_transform[16];
		float screen_transform[16];
		float canvas_normal_transform[16];
		float canvas_modulate[4];

		float screen_pixel_size[2];
		float time;
		uint32_t use_pixel_snap;

		float sdf_to_tex[4];
		float sdf_to_screen[2];
		float screen_to_sdf[2];

		uint32_t directional_light_count;
		float tex_to_sdf;
		uint32_t pad1;
		uint32_t pad2;
	};

	static_assert(sizeof(StateBuffer) % 16 == 0, "2D state UBO size must be a multiple of 16 bytes");

	struct PolygonBuffers {
		GLuint vertex_buffer = 0;
		GLuint vertex_array = 0;
		GLuint index_buffer = 0;
		int count = 0;
		bool color_disabled = false;
		Color color = Color(1.0, 1.0, 1.0, 1.0);
	};

	struct {
		HashMap<PolygonID, PolygonBuffers> polygons;
		PolygonID last_id = 0;
	} polygon_buffers;

	RendererCanvasRender::PolygonID request_polygon(const Vector<int> &in_indices_arg, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), const Vector<int> &in_bones = Vector<int>(), const Vector<float> &in_weights = Vector<float>(), int in_count = -1) override;
	void free_polygon(PolygonID in_polygon) override;

	struct InstanceData {
		float world[6];
		float color_texture_pixel_size[2];
		union {
			//rect
			struct {
				float modulation[4];
				union {
					float msdf[4];
					float ninepatch_margins[4];
				};
				float dst_rect[4];
				float src_rect[4];
				float pad[2];
			};
			//primitive
			struct {
				float points[6]; // vec2 points[3]
				float uvs[6]; // vec2 points[3]
				uint32_t colors[6]; // colors encoded as half
			};
		};
		uint32_t flags;
		uint32_t instance_uniforms_ofs;
		uint32_t lights[4];
	};

	static_assert(sizeof(InstanceData) == 128, "2D instance data struct size must be 128 bytes");

	struct Data {
		GLuint canvas_quad_vertices;
		GLuint canvas_quad_array;

		GLuint indexed_quad_buffer;
		GLuint indexed_quad_array;

		GLuint particle_quad_vertices;
		GLuint particle_quad_array;

		GLuint ninepatch_vertices;
		GLuint ninepatch_elements;

		RID canvas_shader_default_version;

		uint32_t max_lights_per_render = 256;
		uint32_t max_lights_per_item = 16;
		uint32_t max_instances_per_buffer = 16384;
		uint32_t max_instance_buffer_size = 16384 * 128;
	} data;

	struct Batch {
		// Position in the UBO measured in bytes
		uint32_t start = 0;
		uint32_t instance_count = 0;
		uint32_t instance_buffer_index = 0;

		RID tex;
		RenderingSystemEnums::CanvasItemTextureFilter filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX;
		RenderingSystemEnums::CanvasItemTextureRepeat repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX;

		GLES3::CanvasShaderData::BlendMode blend_mode = GLES3::CanvasShaderData::BLEND_MODE_MIX;
		Color blend_color = Color(1.0, 1.0, 1.0, 1.0);

		Item *clip = nullptr;

		RID material;
		GLES3::CanvasMaterialData *material_data = nullptr;
		uint64_t vertex_input_mask = RenderingSystemEnums::ARRAY_FORMAT_VERTEX | RenderingSystemEnums::ARRAY_FORMAT_COLOR | RenderingSystemEnums::ARRAY_FORMAT_TEX_UV;
		uint64_t specialization = 0;

		const Item::Command *command = nullptr;
		Item::Command::Type command_type = Item::Command::TYPE_ANIMATION_SLICE; // Can default to any type that doesn't form a batch.
		uint32_t primitive_points = 0;

		uint32_t flags = 0;
		uint32_t specular_shininess = 0.0;

		bool lights_disabled = false;
	};

	// DataBuffer contains our per-frame data. I.e. the resources that are updated each frame.
	// We track them and ensure that they don't get reused until at least 2 frames have passed
	// to avoid the GPU stalling to wait for a resource to become available.
	struct DataBuffer {
		Vector<GLuint> instance_buffers;
		GLuint light_ubo = 0;
		GLuint state_ubo = 0;
		uint64_t last_frame_used = -3;
		GLsync fence = GLsync();
	};

	struct State {
		LocalVector<DataBuffer> canvas_instance_data_buffers;
		LocalVector<Batch> canvas_instance_batches;
		uint32_t current_data_buffer_index = 0;
		uint32_t current_instance_buffer_index = 0;
		uint32_t current_batch_index = 0;
		uint32_t last_item_index = 0;

		InstanceData *instance_data_array = nullptr;

		LightUniform *light_uniforms = nullptr;

		GLuint shadow_texture = 0;
		GLuint shadow_depth_buffer = 0;
		GLuint shadow_fb = 0;
		int shadow_texture_size = 2048;

		bool using_directional_lights = false;

		RID current_tex;
		RenderingSystemEnums::CanvasItemTextureFilter current_filter_mode = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX;
		RenderingSystemEnums::CanvasItemTextureRepeat current_repeat_mode = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX;

		bool transparent_render_target = false;

		double time = 0.0;

		RenderingSystemEnums::CanvasItemTextureFilter default_filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
		RenderingSystemEnums::CanvasItemTextureRepeat default_repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;
	} state;

	Item *items[MAX_RENDER_ITEMS];

	RID default_canvas_texture;
	RID default_canvas_group_material;
	RID default_canvas_group_shader;
	RID default_clip_children_material;
	RID default_clip_children_shader;

	typedef void Texture;

	void canvas_begin(RID in_to_render_target, bool in_to_backbuffer, bool in_backbuffer_has_mipmaps);

	//virtual void draw_window_margins(int *black_margin, RID *black_image) override;
	void draw_lens_distortion_rect(const Rect2 &in_rect_arg, float in_k1, float in_k2, const Vector2 &in_eye_center, float in_oversample);

	void reset_canvas();

	RID light_create() override;
	void light_set_texture(RID in_rid, RID in_texture) override;
	void light_set_use_shadow(RID in_rid, bool in_enable) override;
	void light_update_shadow(RID in_rid, int in_shadow_index, const Transform2D &in_light_xform, int in_light_mask, float in_near, float in_far, LightOccluderInstance *in_occluders, const Rect2 &in_light_rect) override;
	void light_update_directional_shadow(RID in_rid, int in_shadow_index, const Transform2D &in_light_xform, int in_light_mask, float in_cull_distance, const Rect2 &in_clip_rect, LightOccluderInstance *in_occluders) override;

	void render_sdf(RID in_render_target, LightOccluderInstance *in_occluders) override;
	RID occluder_polygon_create() override;
	void occluder_polygon_set_shape(RID in_occluder, const Vector<Vector2> &in_points_arg, bool in_closed) override;
	void occluder_polygon_set_cull_mode(RID in_occluder, RenderingSystemEnums::CanvasOccluderPolygonCullMode in_mode) override;
	void set_shadow_texture_size(int in_size_arg) override;

	bool free(RID in_rid) override;
	void update() override;

	void _bind_canvas_texture(RID in_texture, RenderingSystemEnums::CanvasItemTextureFilter in_base_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_base_repeat);
	void _prepare_canvas_texture(RID in_texture, RenderingSystemEnums::CanvasItemTextureFilter in_base_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_base_repeat, uint32_t &out_index_arg, Size2 &out_texpixel_size);

	void canvas_render_items(RID in_to_render_target, Item *in_item_list, const Color &in_modulate, Light *in_light_list, Light *in_directional_list, const Transform2D &in_canvas_transform, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_vertices_to_pixel, bool &out_sdf_used, RenderingSystemTypes::RenderInfo *out_render_info = nullptr) override;
	void _render_items(RID in_to_render_target, int in_item_count, const Transform2D &in_canvas_transform_inverse, Light *in_lights, bool &out_sdf_used, bool in_to_backbuffer = false, RenderingSystemTypes::RenderInfo *out_render_info = nullptr, bool in_backbuffer_has_mipmaps = false);
	void _record_item_commands(const Item *in_item, RID in_render_target, const Transform2D &in_canvas_transform_inverse, Item *&current_clip, GLES3::CanvasShaderData::BlendMode in_blend_mode, Light *in_lights, uint32_t &out_index_arg, bool &out_break_batch, bool &out_sdf_used, const Point2 &in_repeat_offset);
	void _render_batch(Light *in_lights, uint32_t in_index, RenderingSystemTypes::RenderInfo *out_render_info = nullptr);
	bool _bind_material(GLES3::CanvasMaterialData *in_material_data, CanvasShaderGLES3::ShaderVariant in_variant, uint64_t in_specialization);
	void _new_batch(bool &out_batch_broken);
	void _add_to_batch(uint32_t &out_index_arg, bool &out_batch_broken);
	void _allocate_instance_data_buffer();
	void _allocate_instance_buffer();
	void _enable_attributes(uint32_t in_start, bool in_primitive, uint32_t in_rate = 1);

	void set_time(double in_time);

	virtual void set_debug_redraw(bool in_enabled, double in_time, const Color &in_color) override {
		if (in_enabled) {
			PRINT_WARNING_ONCE("Debug CanvasItem Redraw is not available yet when using the Compatibility renderer.");
		}
	}

	virtual uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) override { return 0; }

	static RasterizerCanvasGLES3 *get_singleton();
	RasterizerCanvasGLES3();
	~RasterizerCanvasGLES3();
};

#endif // GLES3_ENABLED
