/**************************************************************************/
/*  fsr.h                                                                 */

#pragma once

#include "systems/rendering/renderer_rendering_device/effects/spatial_upscaler.h"
#include "systems/rendering/renderer_rendering_device/pipeline_deferred_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/fsr_upscale.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"

namespace RendererRD {

class FSR : public SpatialUpscaler {
public:
	FSR();
	~FSR();

	virtual const Span<char> get_label() const final { return "FSR 1.0 Upscale"; }
	virtual void ensure_context(Ref<RenderSceneBuffersRD> in_render_buffers) final {}
	virtual void process(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_source_rd_texture, RID in_destination_texture) final;

private:
	enum FSRShaderVariant {
		FSR_SHADER_VARIANT_NORMAL,
		FSR_SHADER_VARIANT_FALLBACK,
	};

	enum FSRUpscalePass {
		FSR_UPSCALE_PASS_EASU = 0,
		FSR_UPSCALE_PASS_RCAS = 1
	};

	struct FSRUpscalePushConstant {
		float resolution_width;
		float resolution_height;
		float upscaled_width;
		float upscaled_height;
		float sharpness;
		int pass;
		int pad[2];
	};

	FsrUpscaleShaderRD fsr_shader;
	RID shader_version;
	PipelineDeferredRD pipeline;
};

} // namespace RendererRD
