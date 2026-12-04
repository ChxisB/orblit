/**************************************************************************/
/*  metal_fx.h                                                            */

#pragma once

#if defined(METAL_ENABLED) && !defined(VISIONOS_ENABLED)
#define METAL_MFXTEMPORAL_ENABLED
#endif

#ifdef METAL_ENABLED

#include "core/containers/paged_allocator.h"
#include "systems/rendering/renderer_rendering_device/effects/spatial_upscaler.h"
#include "systems/rendering/renderer_scene_render.h"
#include "systems/rendering/rendering_device_driver.h"

namespace MTLFX {
class SpatialScalerBase;
class TemporalScalerBase;
} //namespace MTLFX

namespace RendererRD {

struct MFXSpatialContext {
	MTLFX::SpatialScalerBase *scaler = nullptr;
	MFXSpatialContext() = default;
	~MFXSpatialContext();
};

class MFXSpatialEffect : public SpatialUpscaler {
	struct CallbackArgs {
		MFXSpatialEffect *owner = nullptr;
		MTLFX::SpatialScalerBase *scaler = nullptr;
		RenderingDeviceDriver::TextureID src;
		RenderingDeviceDriver::TextureID dst;

		CallbackArgs(MFXSpatialEffect *in_owner, RenderingDeviceDriver::TextureID in_src, RenderingDeviceDriver::TextureID in_dst, const MFXSpatialContext &in_ctx_arg) :
				owner(in_owner), scaler(in_ctx_arg.scaler), src(in_src), dst(in_dst) {}

		static void free(CallbackArgs **in_args) {
			(*in_args)->owner->args_allocator.free(*in_args);
			*in_args = nullptr;
		}
	};

	PagedAllocator<CallbackArgs, true, 16> args_allocator;
	static void callback(RenderingDeviceDriver *in_driver, RenderingDeviceDriver::CommandBufferID in_command_buffer, CallbackArgs *in_userdata);

public:
	virtual const Span<char> get_label() const final { return "MetalFX Spatial Upscale"; }
	virtual void ensure_context(Ref<RenderSceneBuffersRD> in_render_buffers) final;
	virtual void process(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_src, RID in_dst) final;

	struct CreateParams {
		Vector2i input_size;
		Vector2i output_size;
		RenderingDeviceDriver::DataFormat input_format;
		RenderingDeviceDriver::DataFormat output_format;
	};

	MFXSpatialContext *create_context(CreateParams in_params) const;

	MFXSpatialEffect();
	~MFXSpatialEffect();
};

#ifdef METAL_MFXTEMPORAL_ENABLED

struct MFXTemporalContext {
	MTLFX::TemporalScalerBase *scaler = nullptr;
	MFXTemporalContext() = default;
	~MFXTemporalContext();
};

class MFXTemporalEffect {
	struct CallbackArgs {
		MFXTemporalEffect *owner = nullptr;
		MTLFX::TemporalScalerBase *scaler = nullptr;
		RenderingDeviceDriver::TextureID src;
		RenderingDeviceDriver::TextureID depth;
		RenderingDeviceDriver::TextureID motion;
		RenderingDeviceDriver::TextureID exposure;
		Vector2 jitter_offset;
		RenderingDeviceDriver::TextureID dst;
		bool reset = false;

		CallbackArgs(
				MFXTemporalEffect *in_owner,
				RenderingDeviceDriver::TextureID in_src,
				RenderingDeviceDriver::TextureID in_depth,
				RenderingDeviceDriver::TextureID in_motion,
				RenderingDeviceDriver::TextureID in_exposure,
				Vector2 in_jitter_offset,
				RenderingDeviceDriver::TextureID in_dst,
				const MFXTemporalContext &in_ctx_arg,
				bool in_reset) :
				owner(in_owner),
				scaler(in_ctx_arg.scaler),
				src(in_src),
				depth(in_depth),
				motion(in_motion),
				exposure(in_exposure),
				jitter_offset(in_jitter_offset),
				dst(in_dst),
				reset(in_reset) {}

		static void free(CallbackArgs **in_args) {
			(*in_args)->owner->args_allocator.free(*in_args);
			*in_args = nullptr;
		}
	};

	PagedAllocator<CallbackArgs, true, 16> args_allocator;

	static void callback(RenderingDeviceDriver *in_driver, RenderingDeviceDriver::CommandBufferID in_command_buffer, CallbackArgs *in_userdata);

public:
	MFXTemporalEffect();
	~MFXTemporalEffect();

	struct CreateParams {
		Vector2i input_size;
		Vector2i output_size;
		RenderingDeviceDriver::DataFormat input_format;
		RenderingDeviceDriver::DataFormat depth_format;
		RenderingDeviceDriver::DataFormat motion_format;
		RenderingDeviceDriver::DataFormat reactive_format;
		RenderingDeviceDriver::DataFormat output_format;
		Vector2 motion_vector_scale;
	};

	MFXTemporalContext *create_context(CreateParams in_params) const;

	struct Params {
		RID src;
		RID depth;
		RID motion;
		RID exposure;
		RID dst;
		Vector2 jitter_offset;
		bool reset = false;
	};

	void process(MFXTemporalContext *in_ctx_arg, Params in_params);
};

#endif

} //namespace RendererRD

#endif // METAL_ENABLED
