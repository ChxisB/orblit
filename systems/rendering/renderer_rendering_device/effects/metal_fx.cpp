/**************************************************************************/
/*  metal_fx.cpp                                                          */

#ifdef METAL_ENABLED

#include "metal_fx.h"

#include "backends/metal/pixel_formats.h"
#include "backends/metal/rendering_device_driver_metal3.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"

#include <MetalFX/MetalFX.hpp>

using namespace RendererRD;

#pragma mark - Spatial Scaler

MFXSpatialContext::~MFXSpatialContext() {
	if (scaler) {
		scaler->release();
	}
}

MFXSpatialEffect::MFXSpatialEffect() {
}

MFXSpatialEffect::~MFXSpatialEffect() {
}

void MFXSpatialEffect::callback(RenderingDeviceDriver *in_driver, RenderingDeviceDriver::CommandBufferID in_command_buffer, CallbackArgs *in_userdata) {
	MDCommandBufferBase *obj = (MDCommandBufferBase *)(in_command_buffer.id);
	obj->end();

	MTL::Texture *src_texture = reinterpret_cast<MTL::Texture *>(in_userdata->src.id);
	MTL::Texture *dst_texture = reinterpret_cast<MTL::Texture *>(in_userdata->dst.id);

	MTLFX::SpatialScalerBase *scaler = in_userdata->scaler;
	scaler->setFence(obj->external_pass_fence());
	scaler->setColorTexture(src_texture);
	scaler->setOutputTexture(dst_texture);
	MTLFX::SpatialScaler *s = static_cast<MTLFX::SpatialScaler *>(scaler);
	MTL3::MDCommandBuffer *cmd = (MTL3::MDCommandBuffer *)(in_command_buffer.id);
	s->encodeToCommandBuffer(cmd->get_command_buffer());
	obj->retain_resource(scaler);

	CallbackArgs::free(&in_userdata);
}

void MFXSpatialEffect::ensure_context(Ref<RenderSceneBuffersRD> in_render_buffers) {
	in_render_buffers->ensure_mfx(this);
}

void MFXSpatialEffect::process(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_src, RID in_dst) {
	MFXSpatialContext *ctx = in_render_buffers->get_mfx_spatial_context();
	ASSERT_IN_DEV_BUILD(ctx); // this should have been done by the caller via ensure_context

	CallbackArgs *userdata = args_allocator.alloc(
			this,
			RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_src)),
			RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_dst)),
			*ctx);
	RenderingDevice::CallbackResource res[2] = {
		{ .rid = in_src, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = in_dst, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE }
	};
	RenderingDevice::get_singleton()->driver_callback_add((RenderingDeviceDriver::DriverCallback)MFXSpatialEffect::callback, userdata, VectorView<RenderingDevice::CallbackResource>(res, 2));
}

MFXSpatialContext *MFXSpatialEffect::create_context(CreateParams in_params) const {
	ASSERT_IN_DEV_BUILD(RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_METALFX_SPATIAL));

	RenderingDeviceDriverMetal *rdd = (RenderingDeviceDriverMetal *)RenderingDevice::get_singleton()->get_device_driver();
	PixelFormats &pf = rdd->get_pixel_formats();
	MTL::Device *dev = rdd->get_device();

	NS::SharedPtr<MTLFX::SpatialScalerDescriptor> desc = NS::TransferPtr(MTLFX::SpatialScalerDescriptor::alloc()->init());
	desc->setInputWidth((NS::UInteger)in_params.input_size.width);
	desc->setInputHeight((NS::UInteger)in_params.input_size.height);

	desc->setOutputWidth((NS::UInteger)in_params.output_size.width);
	desc->setOutputHeight((NS::UInteger)in_params.output_size.height);

	desc->setColorTextureFormat((MTL::PixelFormat)pf.getMTLPixelFormat(in_params.input_format));
	desc->setOutputTextureFormat((MTL::PixelFormat)pf.getMTLPixelFormat(in_params.output_format));
	desc->setColorProcessingMode(MTLFX::SpatialScalerColorProcessingModeLinear);

	MFXSpatialContext *context = heap_new(MFXSpatialContext);
	context->scaler = desc->newSpatialScaler(dev);

	return context;
}

#ifdef METAL_MFXTEMPORAL_ENABLED

#pragma mark - Temporal Scaler

MFXTemporalContext::~MFXTemporalContext() {
	if (scaler) {
		scaler->release();
	}
}

MFXTemporalEffect::MFXTemporalEffect() {}
MFXTemporalEffect::~MFXTemporalEffect() {}

MFXTemporalContext *MFXTemporalEffect::create_context(CreateParams in_params) const {
	ASSERT_IN_DEV_BUILD(RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_METALFX_TEMPORAL));

	RenderingDeviceDriverMetal *rdd = (RenderingDeviceDriverMetal *)RenderingDevice::get_singleton()->get_device_driver();
	PixelFormats &pf = rdd->get_pixel_formats();
	MTL::Device *dev = rdd->get_device();

	NS::SharedPtr<MTLFX::TemporalScalerDescriptor> desc = NS::TransferPtr(MTLFX::TemporalScalerDescriptor::alloc()->init());
	desc->setInputWidth((NS::UInteger)in_params.input_size.width);
	desc->setInputHeight((NS::UInteger)in_params.input_size.height);

	desc->setOutputWidth((NS::UInteger)in_params.output_size.width);
	desc->setOutputHeight((NS::UInteger)in_params.output_size.height);

	desc->setColorTextureFormat((MTL::PixelFormat)pf.getMTLPixelFormat(in_params.input_format));
	desc->setDepthTextureFormat((MTL::PixelFormat)pf.getMTLPixelFormat(in_params.depth_format));
	desc->setMotionTextureFormat((MTL::PixelFormat)pf.getMTLPixelFormat(in_params.motion_format));
	desc->setAutoExposureEnabled(false);

	desc->setOutputTextureFormat((MTL::PixelFormat)pf.getMTLPixelFormat(in_params.output_format));

	MFXTemporalContext *context = heap_new(MFXTemporalContext);
	context->scaler = desc->newTemporalScaler(dev);
	context->scaler->setMotionVectorScaleX(in_params.motion_vector_scale.x);
	context->scaler->setMotionVectorScaleY(in_params.motion_vector_scale.y);
	context->scaler->setDepthReversed(true); // Orblit uses reverse Z.

	return context;
}

void MFXTemporalEffect::process(RendererRD::MFXTemporalContext *in_ctx_arg, RendererRD::MFXTemporalEffect::Params in_params) {
	CallbackArgs *userdata = args_allocator.alloc(
			this,
			RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_params.src)),
			RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_params.depth)),
			RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_params.motion)),
			in_params.exposure.is_valid() ? RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_params.exposure)) : RenderingDeviceDriver::TextureID(),
			in_params.jitter_offset,
			RenderingDeviceDriver::TextureID(RenderingDevice::get_singleton()->get_driver_resource(RenderingDeviceCommons::DRIVER_RESOURCE_TEXTURE, in_params.dst)),
			*in_ctx_arg,
			in_params.reset);
	RenderingDevice::CallbackResource res[5] = {
		{ .rid = in_params.src, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = in_params.depth, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = in_params.motion, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = in_params.dst, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE },
		{ .rid = in_params.exposure, .usage = RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
	};
	uint32_t res_count = in_params.exposure.is_valid() ? 5 : 4;
	RenderingDevice::get_singleton()->driver_callback_add((RenderingDeviceDriver::DriverCallback)MFXTemporalEffect::callback, userdata, VectorView<RenderingDevice::CallbackResource>(res, res_count));
}

void MFXTemporalEffect::callback(RenderingDeviceDriver *in_driver, RenderingDeviceDriver::CommandBufferID in_command_buffer, CallbackArgs *in_userdata) {
	MDCommandBufferBase *obj = (MDCommandBufferBase *)(in_command_buffer.id);
	obj->end();

	MTL::Texture *src_texture = reinterpret_cast<MTL::Texture *>(in_userdata->src.id);
	MTL::Texture *depth = reinterpret_cast<MTL::Texture *>(in_userdata->depth.id);
	MTL::Texture *motion = reinterpret_cast<MTL::Texture *>(in_userdata->motion.id);
	MTL::Texture *exposure = reinterpret_cast<MTL::Texture *>(in_userdata->exposure.id);

	MTL::Texture *dst_texture = reinterpret_cast<MTL::Texture *>(in_userdata->dst.id);

	MTLFX::TemporalScalerBase *scaler = in_userdata->scaler;
	scaler->setFence(obj->external_pass_fence());
	scaler->setReset(in_userdata->reset);
	scaler->setColorTexture(src_texture);
	scaler->setDepthTexture(depth);
	scaler->setMotionTexture(motion);
	scaler->setExposureTexture(exposure);
	scaler->setJitterOffsetX(in_userdata->jitter_offset.x);
	scaler->setJitterOffsetY(in_userdata->jitter_offset.y);
	scaler->setOutputTexture(dst_texture);
	MTLFX::TemporalScaler *s = static_cast<MTLFX::TemporalScaler *>(scaler);
	MTL3::MDCommandBuffer *cmd = (MTL3::MDCommandBuffer *)(in_command_buffer.id);
	s->encodeToCommandBuffer(cmd->get_command_buffer());
	obj->retain_resource(scaler);

	CallbackArgs::free(&in_userdata);
}

#endif

#endif
