/**************************************************************************/
/*  rendering_device_driver_webgpu_swapchain.cpp                          */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"

namespace {

// The canvas offers one of two eight bit formats, and only the byte order differs.
[[nodiscard]] RenderingDeviceDriver::DataFormat swap_data_format(WebGPU::Format in_format_arg) {
	return in_format_arg == WebGPU::Format::BGRA8_UNORM ? RenderingDeviceDriver::DATA_FORMAT_B8G8R8A8_UNORM : RenderingDeviceDriver::DATA_FORMAT_R8G8B8A8_UNORM;
}

} //namespace

RenderingDeviceDriver::SwapChainID RenderingDeviceDriverWebGPU::swap_chain_create(RenderingContextDriver::SurfaceID in_surface) {
	SwapChainInfo *chain = swap_chains.alloc();
	chain->surface = reinterpret_cast<RenderingContextDriverWebGPU::Surface *>(in_surface);
	chain->gpu_format = WebGPU::canvas_preferred_format();

	// RenderingDevice draws the screen with a clear, then stores the frame for the browser to present.
	Attachment color;
	color.format = swap_data_format(chain->gpu_format);
	color.samples = TEXTURE_SAMPLES_1;
	color.load_op = ATTACHMENT_LOAD_OP_CLEAR;
	color.store_op = ATTACHMENT_STORE_OP_STORE;
	color.initial_layout = TEXTURE_LAYOUT_UNDEFINED;
	color.final_layout = TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	Subpass subpass;
	AttachmentReference reference;
	reference.attachment = 0;
	reference.layout = TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	subpass.color_references.push_back(reference);
	chain->render_pass = render_pass_create(VectorView(&color, 1), VectorView(&subpass, 1), VectorView<SubpassDependency>(), 1, AttachmentReference());
	RETURN_VALUE_IF_MSG(!chain->render_pass, SwapChainID(), "The swap chain has no render pass.");

	chain->backbuffer.format = chain->gpu_format;
	chain->backbuffer.rd_format = color.format;
	chain->framebuffer.render_pass = reinterpret_cast<const RenderPassInfo *>(chain->render_pass.id);
	chain->framebuffer.attachments.push_back(&chain->backbuffer);
	return SwapChainID(chain);
}

Error RenderingDeviceDriverWebGPU::swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) {
	SwapChainInfo *chain = reinterpret_cast<SwapChainInfo *>(in_swap_chain.id);
	RenderingContextDriverWebGPU::Surface *surface = chain->surface;
	// A minimized window has no size. RenderingDevice skips the frame.
	if (surface->width == 0 || surface->height == 0) {
		return ERR_SKIP;
	}
	chain->backbuffer.view.reset();
	chain->backbuffer.texture.reset();
	WebGPU::canvas_configure(surface->canvas, surface->width, surface->height, chain->gpu_format);
	chain->backbuffer.width = surface->width;
	chain->backbuffer.height = surface->height;
	chain->framebuffer.width = surface->width;
	chain->framebuffer.height = surface->height;
	surface->needs_resize = false;
	return OK;
}

RenderingDeviceDriver::FramebufferID RenderingDeviceDriverWebGPU::swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) {
	SwapChainInfo *chain = reinterpret_cast<SwapChainInfo *>(in_swap_chain.id);
	out_resize_required = chain->surface->needs_resize;
	if (out_resize_required) {
		return FramebufferID();
	}
	// The last frame's commands went to the queue when it was presented, so its view can go now.
	TextureInfo &back = chain->backbuffer;
	back.view.reset();
	back.texture = WebGPU::canvas_acquire(chain->surface->canvas);
	back.native_texture = back.texture.get();
	back.view = WebGPU::texture_view_create(back.texture, { chain->gpu_format, WebGPU::ViewDimension::D2, 0, 1, 0, 1 });
	return FramebufferID(&chain->framebuffer);
}

RenderingDeviceDriver::RenderPassID RenderingDeviceDriverWebGPU::swap_chain_get_render_pass(SwapChainID in_swap_chain) {
	return reinterpret_cast<const SwapChainInfo *>(in_swap_chain.id)->render_pass;
}

RenderingDeviceDriver::DataFormat RenderingDeviceDriverWebGPU::swap_chain_get_format(SwapChainID in_swap_chain) {
	return reinterpret_cast<const SwapChainInfo *>(in_swap_chain.id)->backbuffer.rd_format;
}

RenderingDeviceDriver::ColorSpace RenderingDeviceDriverWebGPU::swap_chain_get_color_space(SwapChainID in_swap_chain) {
	return COLOR_SPACE_REC709_NONLINEAR_SRGB;
}

bool RenderingDeviceDriverWebGPU::swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) {
	return false;
}

void RenderingDeviceDriverWebGPU::swap_chain_free(SwapChainID in_swap_chain) {
	SwapChainInfo *chain = reinterpret_cast<SwapChainInfo *>(in_swap_chain.id);
	render_pass_free(chain->render_pass);
	swap_chains.free(chain);
}
