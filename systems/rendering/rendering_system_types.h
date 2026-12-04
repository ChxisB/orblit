/**************************************************************************/
/*  rendering_system_types.h                                              */

#pragma once

#include "core/containers/rid.h"
#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/math/aabb.h"
#include "core/math/rect2.h"
#include "core/math/rect2i.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector4.h"
#include "core/string/ustring.h"
#include "systems/rendering/rendering_system_enums.h"

#include <cstdint>

template <typename T>
class Vector;

namespace RenderingSystemTypes {

/* TEXTURE API */

typedef void (*TextureDetectCallback)(void *);
typedef void (*TextureDetectRoughnessCallback)(void *, const String &, RenderingSystemEnums::TextureDetectRoughnessChannel);

struct TextureInfo {
	RID texture;
	uint32_t width;
	uint32_t height;
	uint32_t depth;
	Image::Format format;
	int64_t bytes;
	String path;
	RenderingSystemEnums::TextureType type;
};

/* SHADER API */

struct ShaderNativeSourceCode {
	struct Version {
		struct Stage {
			String name;
			String code;
		};
		Vector<Stage> stages;
	};
	Vector<Version> versions;
};

/* MESH API */

struct SurfaceData {
	RenderingSystemEnums::PrimitiveType primitive = RenderingSystemEnums::PRIMITIVE_MAX;

	uint64_t format = RenderingSystemEnums::ARRAY_FLAG_FORMAT_CURRENT_VERSION;
	Vector<uint8_t> vertex_data; // Vertex, Normal, Tangent (change with skinning, blendshape).
	Vector<uint8_t> attribute_data; // Color, UV, UV2, Custom0-3.
	Vector<uint8_t> skin_data; // Bone index, Bone weight.
	uint32_t vertex_count = 0;
	Vector<uint8_t> index_data;
	uint32_t index_count = 0;

	AABB aabb;
	struct LOD {
		float edge_length = 0.0f;
		Vector<uint8_t> index_data;
	};
	Vector<LOD> lods;
	Vector<AABB> bone_aabbs;

	// Transforms used in runtime bone AABBs compute.
	// Since bone AABBs is saved in Mesh space, but bones is in Skeleton space.
	Transform3D mesh_to_skeleton_xform;

	Vector<uint8_t> blend_shape_data;

	Vector4 uv_scale;

	RID material;
};

struct MeshInfo {
	RID mesh;
	String path;
	uint32_t vertex_buffer_size = 0;
	uint32_t attribute_buffer_size = 0;
	uint32_t skin_buffer_size = 0;
	uint32_t index_buffer_size = 0;
	uint32_t blend_shape_buffer_size = 0;
	uint32_t lod_index_buffers_size = 0;
	uint64_t vertex_count = 0;
};

/* STATUS INFORMATION */

struct FrameProfileArea {
	String name;
	double gpu_msec;
	double cpu_msec;
};

/* COMPOSITOR */

struct BlitToScreen {
	RID render_target;
	Rect2 src_rect = Rect2(0.0, 0.0, 1.0, 1.0);
	Rect2i dst_rect;

	struct {
		bool use_layer = false;
		uint32_t layer = 0;
	} multi_view;

	struct {
		//lens distorted parameters for VR
		bool apply = false;
		Vector2 eye_center;
		float k1 = 0.0;
		float k2 = 0.0;

		float upscale = 1.0;
		float aspect_ratio = 1.0;
	} lens_distortion;
};

/* BACKGROUND */

// Helper for RenderingSystemEnums::SplashStretchMode, put here for convenience.
inline Rect2 get_splash_stretched_screen_rect(const Size2 &in_image_size, const Size2 &in_window_size, RenderingSystemEnums::SplashStretchMode in_stretch_mode) {
	Size2 imgsize = in_image_size;
	Rect2 screenrect;
	switch (in_stretch_mode) {
		case RenderingSystemEnums::SPLASH_STRETCH_MODE_DISABLED: {
			screenrect.size = imgsize;
			screenrect.position = ((in_window_size - screenrect.size) / 2.0).floor();
		} break;
		case RenderingSystemEnums::SPLASH_STRETCH_MODE_KEEP: {
			if (in_window_size.width > in_window_size.height) {
				// Scale horizontally.
				screenrect.size.y = in_window_size.height;
				screenrect.size.x = imgsize.width * in_window_size.height / imgsize.height;
				screenrect.position.x = (in_window_size.width - screenrect.size.x) / 2;
			} else {
				// Scale vertically.
				screenrect.size.x = in_window_size.width;
				screenrect.size.y = imgsize.height * in_window_size.width / imgsize.width;
				screenrect.position.y = (in_window_size.height - screenrect.size.y) / 2;
			}
		} break;
		case RenderingSystemEnums::SPLASH_STRETCH_MODE_KEEP_WIDTH: {
			// Scale vertically.
			screenrect.size.x = in_window_size.width;
			screenrect.size.y = imgsize.height * in_window_size.width / imgsize.width;
			screenrect.position.y = (in_window_size.height - screenrect.size.y) / 2;
		} break;
		case RenderingSystemEnums::SPLASH_STRETCH_MODE_KEEP_HEIGHT: {
			// Scale horizontally.
			screenrect.size.y = in_window_size.height;
			screenrect.size.x = imgsize.width * in_window_size.height / imgsize.height;
			screenrect.position.x = (in_window_size.width - screenrect.size.x) / 2;
		} break;
		case RenderingSystemEnums::SPLASH_STRETCH_MODE_COVER: {
			double window_aspect = (double)in_window_size.width / in_window_size.height;
			double img_aspect = imgsize.width / imgsize.height;

			if (window_aspect > img_aspect) {
				// Scale vertically.
				screenrect.size.x = in_window_size.width;
				screenrect.size.y = imgsize.height * in_window_size.width / imgsize.width;
				screenrect.position.y = (in_window_size.height - screenrect.size.y) / 2;
			} else {
				// Scale horizontally.
				screenrect.size.y = in_window_size.height;
				screenrect.size.x = imgsize.width * in_window_size.height / imgsize.height;
				screenrect.position.x = (in_window_size.width - screenrect.size.x) / 2;
			}
		} break;
		case RenderingSystemEnums::SPLASH_STRETCH_MODE_IGNORE: {
			screenrect.size.x = in_window_size.width;
			screenrect.size.y = in_window_size.height;
		} break;
	}
	return screenrect;
}

/* RENDERING METHOD */

struct RenderInfo {
	int info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_MAX][RenderingSystemEnums::VIEWPORT_RENDER_INFO_MAX] = {};
};

} // namespace RenderingSystemTypes
