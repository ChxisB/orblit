/**************************************************************************/
/*  luminance.h                                                           */

#pragma once

#include "systems/rendering/renderer_rendering_device/pipeline_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/luminance_reduce.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/luminance_reduce_raster.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"

#define RB_LUMINANCE_BUFFERS CACHED_NAME("luminance_buffers")

namespace RendererRD {

class Luminance {
private:
	bool prefer_raster_effects;

	enum LuminanceReduceMode {
		LUMINANCE_REDUCE_READ,
		LUMINANCE_REDUCE,
		LUMINANCE_REDUCE_WRITE,
		LUMINANCE_REDUCE_MAX
	};

	struct LuminanceReducePushConstant {
		int32_t source_size[2];
		float max_luminance;
		float min_luminance;
		float exposure_adjust;
		float pad[3];
	};

	struct LuminanceReduce {
		LuminanceReduceShaderRD shader;
		RID shader_version;
		RID pipelines[LUMINANCE_REDUCE_MAX];
	} luminance_reduce;

	enum LuminanceReduceRasterMode {
		LUMINANCE_REDUCE_FRAGMENT_FIRST,
		LUMINANCE_REDUCE_FRAGMENT,
		LUMINANCE_REDUCE_FRAGMENT_FINAL,
		LUMINANCE_REDUCE_FRAGMENT_MAX
	};

	struct LuminanceReduceRasterPushConstant {
		int32_t source_size[2];
		int32_t dest_size[2];
		float exposure_adjust;
		float min_luminance;
		float max_luminance;
		uint32_t pad1;
	};

	struct LuminanceReduceFragment {
		LuminanceReduceRasterShaderRD shader;
		RID shader_version;
		PipelineCacheRD pipelines[LUMINANCE_REDUCE_FRAGMENT_MAX];
	} luminance_reduce_raster;

public:
	class LuminanceBuffers : public RenderBufferCustomDataRD {
		ORBLIT_CLASS(LuminanceBuffers, RenderBufferCustomDataRD);

	private:
		bool prefer_raster_effects;

	public:
		Vector<RID> reduce;
		RID current;

		virtual void configure(RenderSceneBuffersRD *in_render_buffers) override;
		virtual void free_data() override;

		void set_prefer_raster_effects(bool in_prefer_raster_effects);
	};

	Ref<LuminanceBuffers> get_luminance_buffers(Ref<RenderSceneBuffersRD> in_render_buffers);
	RID get_current_luminance_buffer(Ref<RenderSceneBuffersRD> in_render_buffers);
	void luminance_reduction(RID in_source_texture, const Size2i in_source_size, Ref<LuminanceBuffers> in_luminance_buffers, float in_min_luminance, float in_max_luminance, float in_adjust, bool in_set_arg = false);

	Luminance(bool in_prefer_raster_effects);
	~Luminance();
};

} // namespace RendererRD
