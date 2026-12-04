/**************************************************************************/
/*  metal_objects_shared.cpp                                              */

#include "metal_objects_shared.h"

#include "backends/metal/rendering_device_driver_metal.h"

#include <os/signpost.h>
#include <simd/simd.h>

#include <shared_mutex>
#include <string>

#pragma mark - Resource Factory

NS::SharedPtr<MTL::Function> MDResourceFactory::new_func(NS::String *in_source, NS::String *in_name_arg, NS::Error **in_error_arg) {
	NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
	NS::SharedPtr<MTL::CompileOptions> options = NS::TransferPtr(MTL::CompileOptions::alloc()->init());
	NS::Error *err = nullptr;
	NS::SharedPtr<MTL::Library> mtlLib = NS::TransferPtr(device->newLibrary(in_source, options.get(), &err));
	if (err) {
		if (in_error_arg != nullptr) {
			*in_error_arg = err;
		}
	}
	return NS::TransferPtr(mtlLib->newFunction(in_name_arg));
}

NS::SharedPtr<MTL::Function> MDResourceFactory::new_clear_vert_func(ClearAttKey &in_key) {
	NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
	char msl[1024];
	snprintf(msl, sizeof(msl), R"(
#include <metal_stdlib>
using namespace metal;

typedef struct {
    float4 a_position [[attribute(0)]];
} AttributesPos;

typedef struct {
    float4 colors[9];
} ClearColorsIn;

typedef struct {
    float4 v_position [[position]];
    uint layer%s;
} VaryingsPos;

vertex VaryingsPos vertClear(AttributesPos attributes [[stage_in]], constant ClearColorsIn& ccIn [[buffer(0)]]) {
    VaryingsPos varyings;
    varyings.v_position = float4(attributes.a_position.x, -attributes.a_position.y, ccIn.colors[%d].r, 1.0);
    varyings.layer = uint(attributes.a_position.w);
    return varyings;
}
)",
			in_key.is_layered_rendering_enabled() ? " [[render_target_array_index]]" : "", ClearAttKey::DEPTH_INDEX);

	return new_func(NS::String::string(msl, NS::UTF8StringEncoding), MTLSTR("vertClear"), nullptr);
}

NS::SharedPtr<MTL::Function> MDResourceFactory::new_clear_frag_func(ClearAttKey &in_key) {
	NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
	std::string msl;
	msl.reserve(2048);

	msl += R"(
#include <metal_stdlib>
using namespace metal;

typedef struct {
    float4 v_position [[position]];
} VaryingsPos;

typedef struct {
    float4 colors[9];
} ClearColorsIn;

typedef struct {
)";

	char line[128];
	for (uint32_t caIdx = 0; caIdx < ClearAttKey::COLOR_COUNT; caIdx++) {
		if (in_key.is_enabled(caIdx)) {
			const char *typeStr = get_format_type_string((MTL::PixelFormat)in_key.pixel_formats[caIdx]);
			snprintf(line, sizeof(line), "    %s4 color%u [[color(%u)]];\n", typeStr, caIdx, caIdx);
			msl += line;
		}
	}
	msl += R"(} ClearColorsOut;

fragment ClearColorsOut fragClear(VaryingsPos varyings [[stage_in]], constant ClearColorsIn& ccIn [[buffer(0)]]) {

    ClearColorsOut ccOut;
)";
	for (uint32_t caIdx = 0; caIdx < ClearAttKey::COLOR_COUNT; caIdx++) {
		if (in_key.is_enabled(caIdx)) {
			const char *typeStr = get_format_type_string((MTL::PixelFormat)in_key.pixel_formats[caIdx]);
			snprintf(line, sizeof(line), "    ccOut.color%u = %s4(ccIn.colors[%u]);\n", caIdx, typeStr, caIdx);
			msl += line;
		}
	}
	msl += R"(    return ccOut;
})";

	return new_func(NS::String::string(msl.c_str(), NS::UTF8StringEncoding), MTLSTR("fragClear"), nullptr);
}

const char *MDResourceFactory::get_format_type_string(MTL::PixelFormat in_fmt) const {
	switch (pixel_formats.getFormatType(in_fmt)) {
		case MTLFormatType::ColorInt8:
		case MTLFormatType::ColorInt16:
			return "short";
		case MTLFormatType::ColorUInt8:
		case MTLFormatType::ColorUInt16:
			return "ushort";
		case MTLFormatType::ColorInt32:
			return "int";
		case MTLFormatType::ColorUInt32:
			return "uint";
		case MTLFormatType::ColorHalf:
			return "half";
		case MTLFormatType::ColorFloat:
		case MTLFormatType::DepthStencil:
		case MTLFormatType::Compressed:
			return "float";
		case MTLFormatType::None:
		default:
			return "unexpected_MTLPixelFormatInvalid";
	}
}

NS::SharedPtr<MTL::DepthStencilState> MDResourceFactory::new_depth_stencil_state(bool in_use_depth, bool in_use_stencil) {
	NS::SharedPtr<MTL::DepthStencilDescriptor> dsDesc = NS::TransferPtr(MTL::DepthStencilDescriptor::alloc()->init());
	dsDesc->setDepthCompareFunction(MTL::CompareFunctionAlways);
	dsDesc->setDepthWriteEnabled(in_use_depth);

	if (in_use_stencil) {
		NS::SharedPtr<MTL::StencilDescriptor> sDesc = NS::TransferPtr(MTL::StencilDescriptor::alloc()->init());
		sDesc->setStencilCompareFunction(MTL::CompareFunctionAlways);
		sDesc->setStencilFailureOperation(MTL::StencilOperationReplace);
		sDesc->setDepthFailureOperation(MTL::StencilOperationReplace);
		sDesc->setDepthStencilPassOperation(MTL::StencilOperationReplace);

		dsDesc->setFrontFaceStencil(sDesc.get());
		dsDesc->setBackFaceStencil(sDesc.get());
	} else {
		dsDesc->setFrontFaceStencil(nullptr);
		dsDesc->setBackFaceStencil(nullptr);
	}

	return NS::TransferPtr(device->newDepthStencilState(dsDesc.get()));
}

NS::SharedPtr<MTL::RenderPipelineState> MDResourceFactory::new_clear_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg) {
	NS::SharedPtr<MTL::Function> vtxFunc = new_clear_vert_func(in_key);
	NS::SharedPtr<MTL::Function> fragFunc = new_clear_frag_func(in_key);
	NS::SharedPtr<MTL::RenderPipelineDescriptor> plDesc = NS::TransferPtr(MTL::RenderPipelineDescriptor::alloc()->init());
	plDesc->setLabel(MTLSTR("ClearRenderAttachments"));
	plDesc->setVertexFunction(vtxFunc.get());
	plDesc->setFragmentFunction(fragFunc.get());
	plDesc->setRasterSampleCount(in_key.sample_count);
	plDesc->setInputPrimitiveTopology(MTL::PrimitiveTopologyClassTriangle);

	for (uint32_t caIdx = 0; caIdx < ClearAttKey::COLOR_COUNT; caIdx++) {
		MTL::RenderPipelineColorAttachmentDescriptor *colorDesc = plDesc->colorAttachments()->object(caIdx);
		colorDesc->setPixelFormat((MTL::PixelFormat)in_key.pixel_formats[caIdx]);
		colorDesc->setWriteMask(in_key.is_enabled(caIdx) ? MTL::ColorWriteMaskAll : MTL::ColorWriteMaskNone);
	}

	MTL::PixelFormat mtlDepthFormat = (MTL::PixelFormat)in_key.depth_format();
	if (pixel_formats.isDepthFormat(mtlDepthFormat)) {
		plDesc->setDepthAttachmentPixelFormat(mtlDepthFormat);
	}

	MTL::PixelFormat mtlStencilFormat = (MTL::PixelFormat)in_key.stencil_format();
	if (pixel_formats.isStencilFormat(mtlStencilFormat)) {
		plDesc->setStencilAttachmentPixelFormat(mtlStencilFormat);
	}

	MTL::VertexDescriptor *vtxDesc = plDesc->vertexDescriptor();

	// Vertex attribute descriptors.
	NS::UInteger vtxBuffIdx = get_vertex_buffer_index(VERT_CONTENT_BUFFER_INDEX);
	NS::UInteger vtxStride = 0;

	// Vertex location.
	MTL::VertexAttributeDescriptor *vaDesc = vtxDesc->attributes()->object(0);
	vaDesc->setFormat(MTL::VertexFormatFloat4);
	vaDesc->setBufferIndex(vtxBuffIdx);
	vaDesc->setOffset(vtxStride);
	vtxStride += sizeof(simd::float4);

	// Vertex attribute buffer.
	MTL::VertexBufferLayoutDescriptor *vbDesc = vtxDesc->layouts()->object(vtxBuffIdx);
	vbDesc->setStepFunction(MTL::VertexStepFunctionPerVertex);
	vbDesc->setStepRate(1);
	vbDesc->setStride(vtxStride);

	NS::Error *err = nullptr;
	NS::SharedPtr<MTL::RenderPipelineState> state = NS::TransferPtr(device->newRenderPipelineState(plDesc.get(), &err));
	if (in_error_arg != nullptr) {
		*in_error_arg = err;
	}
	return state;
}

NS::SharedPtr<MTL::RenderPipelineState> MDResourceFactory::new_empty_draw_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg) {
	ASSERT_IN_DEV_BUILD(!in_key.is_layered_rendering_enabled());
	ASSERT_IN_DEV_BUILD(in_key.is_enabled(0));
	ASSERT_IN_DEV_BUILD(!in_key.is_depth_enabled());
	ASSERT_IN_DEV_BUILD(!in_key.is_stencil_enabled());

	NS::SharedPtr<NS::AutoreleasePool> pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
	static const char *msl = R"(#include <metal_stdlib>
using namespace metal;

struct FullscreenNoopOut {
    float4 position [[position]];
};

vertex FullscreenNoopOut fullscreenNoopVert(uint vid [[vertex_id]]) {
    float2 positions[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    float2 pos = positions[vid];

    FullscreenNoopOut out;
    out.position = float4(pos, 0.0, 1.0);
    return out;
}

fragment void fullscreenNoopFrag(float4 gl_FragCoord [[position]]) {
}
)";

	NS::Error *err = nullptr;
	NS::SharedPtr<MTL::CompileOptions> options = NS::TransferPtr(MTL::CompileOptions::alloc()->init());
	NS::SharedPtr<MTL::Library> mtlLib = NS::TransferPtr(device->newLibrary(NS::String::string(msl, NS::UTF8StringEncoding), options.get(), &err));
	if (err && in_error_arg != nullptr) {
		*in_error_arg = err;
	}

	if (!mtlLib) {
		return {};
	}

	NS::SharedPtr<MTL::Function> vtxFunc = NS::TransferPtr(mtlLib->newFunction(MTLSTR("fullscreenNoopVert")));
	NS::SharedPtr<MTL::Function> fragFunc = NS::TransferPtr(mtlLib->newFunction(MTLSTR("fullscreenNoopFrag")));

	NS::SharedPtr<MTL::RenderPipelineDescriptor> plDesc = NS::TransferPtr(MTL::RenderPipelineDescriptor::alloc()->init());
	plDesc->setLabel(MTLSTR("EmptyDrawFullscreenTriangle"));
	plDesc->setVertexFunction(vtxFunc.get());
	plDesc->setFragmentFunction(fragFunc.get());
	plDesc->setRasterSampleCount(in_key.sample_count ? in_key.sample_count : 1);
	plDesc->setInputPrimitiveTopology(MTL::PrimitiveTopologyClassTriangle);

	MTL::RenderPipelineColorAttachmentDescriptor *colorDesc = plDesc->colorAttachments()->object(0);
	colorDesc->setPixelFormat((MTL::PixelFormat)in_key.pixel_formats[0]);
	colorDesc->setWriteMask(MTL::ColorWriteMaskNone);

	err = nullptr;
	NS::SharedPtr<MTL::RenderPipelineState> state = NS::TransferPtr(device->newRenderPipelineState(plDesc.get(), &err));
	if (in_error_arg != nullptr && err != nullptr) {
		*in_error_arg = err;
	}
	return state;
}

#pragma mark - Resource Cache

MTL::RenderPipelineState *MDResourceCache::get_clear_render_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg) {
	HashMap::ConstIterator it = clear_states.find(in_key);
	if (it != clear_states.end()) {
		return it->value.get();
	}

	NS::SharedPtr<MTL::RenderPipelineState> state = resource_factory->new_clear_pipeline_state(in_key, in_error_arg);
	MTL::RenderPipelineState *result = state.get();
	clear_states[in_key] = std::move(state);
	return result;
}

MTL::RenderPipelineState *MDResourceCache::get_empty_draw_pipeline_state(ClearAttKey &in_key, NS::Error **in_error_arg) {
	HashMap::ConstIterator it = empty_draw_states.find(in_key);
	if (it != empty_draw_states.end()) {
		return it->value.get();
	}

	NS::SharedPtr<MTL::RenderPipelineState> state = resource_factory->new_empty_draw_pipeline_state(in_key, in_error_arg);
	MTL::RenderPipelineState *result = state.get();
	empty_draw_states[in_key] = std::move(state);
	return result;
}

MTL::DepthStencilState *MDResourceCache::get_depth_stencil_state(bool in_use_depth, bool in_use_stencil) {
	if (in_use_depth && in_use_stencil) {
		if (!clear_depth_stencil_state.all) {
			clear_depth_stencil_state.all = resource_factory->new_depth_stencil_state(true, true);
		}
		return clear_depth_stencil_state.all.get();
	} else if (in_use_depth) {
		if (!clear_depth_stencil_state.depth_only) {
			clear_depth_stencil_state.depth_only = resource_factory->new_depth_stencil_state(true, false);
		}
		return clear_depth_stencil_state.depth_only.get();
	} else if (in_use_stencil) {
		if (!clear_depth_stencil_state.stencil_only) {
			clear_depth_stencil_state.stencil_only = resource_factory->new_depth_stencil_state(false, true);
		}
		return clear_depth_stencil_state.stencil_only.get();
	} else {
		if (!clear_depth_stencil_state.none) {
			clear_depth_stencil_state.none = resource_factory->new_depth_stencil_state(false, false);
		}
		return clear_depth_stencil_state.none.get();
	}
}

#pragma mark - Render Pass Types

MTLFmtCaps MDSubpass::getRequiredFmtCapsForAttachmentAt(uint32_t in_index) const {
	MTLFmtCaps caps = kMTLFmtCapsNone;

	for (const RenderingDeviceDriver::AttachmentReference &ar : input_references) {
		if (ar.attachment == in_index) {
			flags::set(caps, kMTLFmtCapsRead);
			break;
		}
	}

	for (const RenderingDeviceDriver::AttachmentReference &ar : color_references) {
		if (ar.attachment == in_index) {
			flags::set(caps, kMTLFmtCapsColorAtt);
			break;
		}
	}

	for (const RenderingDeviceDriver::AttachmentReference &ar : resolve_references) {
		if (ar.attachment == in_index) {
			flags::set(caps, kMTLFmtCapsResolve);
			break;
		}
	}

	if (depth_stencil_reference.attachment == in_index) {
		flags::set(caps, kMTLFmtCapsDSAtt);
	}

	return caps;
}

void MDAttachment::linkToSubpass(const MDRenderPass &in_pass) {
	firstUseSubpassIndex = UINT32_MAX;
	lastUseSubpassIndex = 0;

	for (const MDSubpass &subpass : in_pass.subpasses) {
		MTLFmtCaps reqCaps = subpass.getRequiredFmtCapsForAttachmentAt(index);
		if (reqCaps) {
			firstUseSubpassIndex = MIN(subpass.subpass_index, firstUseSubpassIndex);
			lastUseSubpassIndex = MAX(subpass.subpass_index, lastUseSubpassIndex);
		}
	}
}

MTL::StoreAction MDAttachment::getMTLStoreAction(const MDSubpass &in_subpass,
		bool in_is_rendering_entire_area,
		bool in_has_resolve,
		bool in_can_resolve,
		bool in_is_stencil) const {
	if (!in_is_rendering_entire_area || !isLastUseOf(in_subpass)) {
		return in_has_resolve && in_can_resolve ? MTL::StoreActionStoreAndMultisampleResolve : MTL::StoreActionStore;
	}

	switch (in_is_stencil ? stencilStoreAction : storeAction) {
		case MTL::StoreActionStore:
			return in_has_resolve && in_can_resolve ? MTL::StoreActionStoreAndMultisampleResolve : MTL::StoreActionStore;
		case MTL::StoreActionDontCare:
			return in_has_resolve ? (in_can_resolve ? MTL::StoreActionMultisampleResolve : MTL::StoreActionStore) : MTL::StoreActionDontCare;

		default:
			return MTL::StoreActionStore;
	}
}

bool MDAttachment::shouldClear(const MDSubpass &in_subpass, bool in_is_stencil) const {
	// If the subpass is not the first subpass to use this attachment, don't clear this attachment.
	if (in_subpass.subpass_index != firstUseSubpassIndex) {
		return false;
	}
	return (in_is_stencil ? stencilLoadAction : loadAction) == MTL::LoadActionClear;
}

MDRenderPass::MDRenderPass(LocalVector<MDAttachment> &&in_attachments, LocalVector<MDSubpass> &&in_subpasses) :
		attachments(std::move(in_attachments)), subpasses(std::move(in_subpasses)) {
	for (MDAttachment &att : attachments) {
		att.linkToSubpass(*this);
	}
}

#pragma mark - Command Buffer Base

MDCommandBufferBase::~MDCommandBufferBase() {
	release_resources();
}

void MDCommandBufferBase::_create_level_fences(MTL::Device *in_device_arg) {
	for (uint32_t i = 0; i < 2; i++) {
		_fences[i] = NS::TransferPtr(in_device_arg->newFence());
#ifdef DEV_ENABLED
		_fences[i]->setLabel(i == 0 ? MTLSTR("Level Fence 0") : MTLSTR("Level Fence 1"));
#endif
	}
}

MTL::Fence *MDCommandBufferBase::_fence_to_wait() {
	if (!_fences[0]) {
		return nullptr;
	}
	uint32_t i = _fence_wait_current_level ? (_fence_level & 1) : ((_fence_level + 1) & 1);
	_fence_wait_current_level = false;
#ifdef DEV_ENABLED
	_fence_wait_issued = true;
#endif
	return _fence_updated[i] ? _fences[i].get() : nullptr;
}

MTL::Fence *MDCommandBufferBase::_fence_to_update() {
	if (!_fences[0]) {
		return nullptr;
	}
#ifdef DEV_ENABLED
	ASSERT_IN_DEV_BUILD(_fence_wait_issued);
	_fence_wait_issued = false;
#endif
	uint32_t i = _fence_level & 1;
	_fence_updated[i] = true;
	_fence_level_dirty = true;
	return _fences[i].get();
}

void MDCommandBufferBase::advance_sync_level() {
	// No encoder may straddle a level boundary: per-encoder fences are only
	// sufficient if every encoder in level k closed before level k + 1 opens.
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::None);
	// Must stay a no-op on a clean level: external_pass_fence() relies on the
	// next level still waiting F_prev when nothing here updated F_cur.
	if (!_fence_level_dirty) {
		return;
	}
	_fence_level_dirty = false;
	_fence_level++;
}

MTL::Fence *MDCommandBufferBase::external_pass_fence() {
	// _fence_level_dirty only reflects closed encoders.
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::None);
	if (!_fences[0]) {
		return nullptr;
	}
	// MetalFX exposes a single fence that it both waits for and updates, which
	// the alternating pair cannot express directly.
	if (_fence_level_dirty) {
		// An encoder in this level already waited F_prev and updated F_cur, so
		// waiting F_cur transitively covers the prior level, and updating F_cur
		// is what the next level waits on.
#ifdef DEV_ENABLED
		_fence_wait_issued = true; // The pass waits F_cur itself.
#endif
		return _fence_to_update();
	}
	// Nothing in this level has updated F_cur yet, so the pass joins the prior
	// level from the fence's point of view: it waits F_prev and updates F_prev.
	// Any later encoder in this level waits F_prev and so orders after the
	// pass; if the level stays clean, the next level is still this one and
	// waits F_prev too.
	uint32_t i = (_fence_level + 1) & 1;
	_fence_updated[i] = true;
	return _fences[i].get();
}

void MDCommandBufferBase::begin() {
	_begin();
}

void MDCommandBufferBase::commit() {
	_commit();
	advance_sync_level();
}

void MDCommandBufferBase::end() {
	_end();
}

void MDCommandBufferBase::retain_resource(CFTypeRef in_resource) {
	CFRetain(in_resource);
	_retained_resources.push_back(in_resource);
}

void MDCommandBufferBase::release_resources() {
	for (CFTypeRef r : _retained_resources) {
		CFRelease(r);
	}
	_retained_resources.clear();
}

void MDCommandBufferBase::render_set_viewport(VectorView<Rect2i> in_viewports) {
	RenderStateBase &state = get_render_state_base();
	state.viewports.resize(in_viewports.size());
	for (uint32_t i = 0; i < in_viewports.size(); i += 1) {
		const Rect2i &vp = in_viewports[i];
		state.viewports[i] = {
			.originX = static_cast<double>(vp.position.x),
			.originY = static_cast<double>(vp.position.y),
			.width = static_cast<double>(vp.size.width),
			.height = static_cast<double>(vp.size.height),
			.znear = 0.0,
			.zfar = 1.0,
		};
	}
	state.dirty.set_flag(RenderStateBase::DIRTY_VIEWPORT);
}

void MDCommandBufferBase::render_set_scissor(VectorView<Rect2i> in_scissors) {
	RenderStateBase &state = get_render_state_base();
	state.scissors.resize(in_scissors.size());
	for (uint32_t i = 0; i < in_scissors.size(); i += 1) {
		const Rect2i &vp = in_scissors[i];
		state.scissors[i] = {
			.x = static_cast<NS::UInteger>(vp.position.x),
			.y = static_cast<NS::UInteger>(vp.position.y),
			.width = static_cast<NS::UInteger>(vp.size.width),
			.height = static_cast<NS::UInteger>(vp.size.height),
		};
	}
	state.dirty.set_flag(RenderStateBase::DIRTY_SCISSOR);
}

void MDCommandBufferBase::render_set_blend_constants(const Color &in_constants) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
	RenderStateBase &state = get_render_state_base();
	if (state.blend_constants != in_constants) {
		state.blend_constants = in_constants;
		state.dirty.set_flag(RenderStateBase::DIRTY_RASTER);
	}
}

void MDCommandBufferBase::_populate_vertices(simd::float4 *in_vertices, Size2i in_fb_size, VectorView<Rect2i> in_rects) {
	uint32_t idx = 0;
	for (uint32_t i = 0; i < in_rects.size(); i++) {
		const Rect2i &rect = in_rects[i];
		idx = _populate_vertices(in_vertices, idx, rect, in_fb_size);
	}
}

uint32_t MDCommandBufferBase::_populate_vertices(simd::float4 *in_vertices, uint32_t in_index, const Rect2i &in_rect_arg, Size2i in_fb_size) {
	// Determine the positions of the four edges of the
	// clear rectangle as a fraction of the attachment size.
	float leftPos = (float)(in_rect_arg.position.x) / (float)in_fb_size.width;
	float rightPos = (float)(in_rect_arg.size.width) / (float)in_fb_size.width + leftPos;
	float bottomPos = (float)(in_rect_arg.position.y) / (float)in_fb_size.height;
	float topPos = (float)(in_rect_arg.size.height) / (float)in_fb_size.height + bottomPos;

	// Transform to clip-space coordinates, which are bounded by (-1.0 < p < 1.0) in clip-space.
	leftPos = (leftPos * 2.0f) - 1.0f;
	rightPos = (rightPos * 2.0f) - 1.0f;
	bottomPos = (bottomPos * 2.0f) - 1.0f;
	topPos = (topPos * 2.0f) - 1.0f;

	simd::float4 vtx;

	uint32_t idx = in_index;
	uint32_t endLayer = get_current_view_count();

	for (uint32_t layer = 0; layer < endLayer; layer++) {
		vtx.z = 0.0;
		vtx.w = (float)layer;

		// Top left vertex - First triangle.
		vtx.y = topPos;
		vtx.x = leftPos;
		in_vertices[idx++] = vtx;

		// Bottom left vertex.
		vtx.y = bottomPos;
		vtx.x = leftPos;
		in_vertices[idx++] = vtx;

		// Bottom right vertex.
		vtx.y = bottomPos;
		vtx.x = rightPos;
		in_vertices[idx++] = vtx;

		// Bottom right vertex - Second triangle.
		in_vertices[idx++] = vtx;

		// Top right vertex.
		vtx.y = topPos;
		vtx.x = rightPos;
		in_vertices[idx++] = vtx;

		// Top left vertex.
		vtx.y = topPos;
		vtx.x = leftPos;
		in_vertices[idx++] = vtx;
	}

	return idx;
}

void MDCommandBufferBase::_end_render_pass() {
	const MDFrameBuffer &fb_info = *get_frame_buffer();
	const MDSubpass &subpass = get_current_subpass();

	PixelFormats &pf = device_driver->get_pixel_formats();

	for (uint32_t i = 0; i < subpass.resolve_references.size(); i++) {
		uint32_t color_index = subpass.color_references[i].attachment;
		uint32_t resolve_index = subpass.resolve_references[i].attachment;
		ASSERT_IN_DEV_BUILD((color_index == RenderingDeviceDriver::AttachmentReference::UNUSED) == (resolve_index == RenderingDeviceDriver::AttachmentReference::UNUSED));
		if (color_index == RenderingDeviceDriver::AttachmentReference::UNUSED || !fb_info.has_texture(color_index)) {
			continue;
		}

		MTL::Texture *resolve_tex = fb_info.get_texture(resolve_index);

		CRASH_IF_MSG(!flags::all(pf.getCapabilities(resolve_tex->pixelFormat()), kMTLFmtCapsResolve), "not implemented: unresolvable texture types");
		// see: https://github.com/KhronosGroup/MoltenVK/blob/d20d13fe2735adb845636a81522df1b9d89c0fba/MoltenVK/MoltenVK/GPUObjects/MVKRenderPass.mm#L407
	}

	end_render_encoding();
}

void MDCommandBufferBase::_render_clear_render_area() {
	const MDRenderPass &pass = *get_render_pass();
	const MDSubpass &subpass = get_current_subpass();
	LocalVector<RenderingDeviceDriver::RenderPassClearValue> &clear_values = get_clear_values();

	uint32_t ds_index = subpass.depth_stencil_reference.attachment;
	bool clear_depth = (ds_index != RenderingDeviceDriver::AttachmentReference::UNUSED && pass.attachments[ds_index].shouldClear(subpass, false));
	bool clear_stencil = (ds_index != RenderingDeviceDriver::AttachmentReference::UNUSED && pass.attachments[ds_index].shouldClear(subpass, true));

	uint32_t color_count = subpass.color_references.size();
	uint32_t clears_size = color_count + (clear_depth || clear_stencil ? 1 : 0);
	if (clears_size == 0) {
		return;
	}

	RenderingDeviceDriver::AttachmentClear *clears = ALLOCA_ARRAY(RenderingDeviceDriver::AttachmentClear, clears_size);
	uint32_t clears_count = 0;

	for (uint32_t i = 0; i < color_count; i++) {
		uint32_t idx = subpass.color_references[i].attachment;
		if (idx != RenderingDeviceDriver::AttachmentReference::UNUSED && pass.attachments[idx].shouldClear(subpass, false)) {
			clears[clears_count++] = { .aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT, .color_attachment = idx, .value = clear_values[idx] };
		}
	}

	if (clear_depth || clear_stencil) {
		const MDAttachment &attachment = pass.attachments[ds_index];
		BitField<RenderingDeviceDriver::TextureAspectBits> bits = {};
		if (clear_depth && attachment.type & MDAttachmentType::Depth) {
			bits.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
		}
		if (clear_stencil && attachment.type & MDAttachmentType::Stencil) {
			bits.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);
		}

		clears[clears_count++] = { .aspect = bits, .color_attachment = ds_index, .value = clear_values[ds_index] };
	}

	if (clears_count == 0) {
		return;
	}

	render_clear_attachments(VectorView(clears, clears_count), { get_render_area() });
}

void MDCommandBufferBase::encode_push_constant_data(RenderingDeviceDriver::ShaderID in_shader, VectorView<uint32_t> in_data_arg) {
	switch (type) {
		case MDCommandBufferStateType::Render:
		case MDCommandBufferStateType::Compute: {
			MDShader *shader = (MDShader *)(in_shader.id);
			push_constant_binding = shader->push_constants.stage_binding;
			if (!push_constant_binding.is_valid()) {
				return;
			}
			const void *ptr = in_data_arg.ptr();
			uint32_t data_len = in_data_arg.size() * sizeof(uint32_t);
			// Round buffer length up to 16 bytes. SPIRV-Cross's MSL backend pads the
			// generated push struct to its strictest member alignment (typically vec4 → 16),
			// so Metal validates the bound buffer length against sizeof(struct), not the
			// caller's unpadded data size. The trailing bytes are never read by the shader.
			push_constant_data_len = (data_len + 15u) & ~15u;
			ASSERT_IN_DEV_BUILD(push_constant_data_len <= sizeof(push_constant_data));
			memcpy(push_constant_data, ptr, data_len);
			if (push_constant_data_len > 0) {
				mark_push_constants_dirty();
			}
		} break;
		case MDCommandBufferStateType::InlineRender:
		case MDCommandBufferStateType::Blit:
		case MDCommandBufferStateType::None:
			return;
	}
}

#pragma mark - Metal Library

static const char *SHADER_STAGE_NAMES[] = {
	"vert", // RenderingDeviceCommons::SHADER_STAGE_VERTEX
	"frag", // RenderingDeviceCommons::SHADER_STAGE_FRAGMENT
	"tess_ctrl", // RenderingDeviceCommons::SHADER_STAGE_TESSELATION_CONTROL
	"tess_eval", // RenderingDeviceCommons::SHADER_STAGE_TESSELATION_EVALUATION
	"comp", // RenderingDeviceCommons::SHADER_STAGE_COMPUTE
};

void ShaderCacheEntry::notify_free() {
	owner.shader_cache_free_entry(this);
}

#pragma mark - MDLibrary

MDLibrary::MDLibrary(ShaderCacheEntry *in_entry
#ifdef DEV_ENABLED
		,
		NS::String *in_source
#endif
		) :
		_entry(in_entry) {
#ifdef DEV_ENABLED
	_original_source = NS::RetainPtr(in_source);
#endif
}

MDLibrary::~MDLibrary() {
	_entry->notify_free();
}

void MDLibrary::set_label(NS::String *in_label) {
}

#pragma mark - MDLazyLibrary

/// Loads the MTLLibrary when the library is first accessed.
class MDLazyLibrary final : public MDLibrary {
	NS::SharedPtr<MTL::Library> _library;
	NS::Error *_error = nullptr;
	std::shared_mutex _mu;
	bool _loaded = false;
	MTL::Device *_device = nullptr;
	NS::SharedPtr<NS::String> _source;
	NS::SharedPtr<MTL::CompileOptions> _options;

	void _load();

public:
	MDLazyLibrary(ShaderCacheEntry *in_entry,
			MTL::Device *in_device_arg,
			NS::String *in_source,
			MTL::CompileOptions *in_options);

	MTL::Library *get_library() override;
	NS::Error *get_error() override;
};

MDLazyLibrary::MDLazyLibrary(ShaderCacheEntry *in_entry,
		MTL::Device *in_device_arg,
		NS::String *in_source,
		MTL::CompileOptions *in_options) :
		MDLibrary(in_entry
#ifdef DEV_ENABLED
				,
				in_source
#endif
				),
		_device(in_device_arg),
		_source(NS::RetainPtr(in_source)),
		_options(NS::RetainPtr(in_options)) {
}

void MDLazyLibrary::_load() {
	{
		std::shared_lock<std::shared_mutex> lock(_mu);
		if (_loaded) {
			return;
		}
	}

	std::unique_lock<std::shared_mutex> lock(_mu);
	if (_loaded) {
		return;
	}

	os_signpost_id_t compile_id = (os_signpost_id_t)(uintptr_t)this;
	os_signpost_interval_begin(LOG_INTERVALS, compile_id, "shader_compile",
			"shader_name=%{public}s stage=%{public}s hash=%X",
			_entry->name.get_data(), SHADER_STAGE_NAMES[_entry->stage], _entry->key.short_sha());
	NS::Error *error = nullptr;
	_library = NS::TransferPtr(_device->newLibrary(_source.get(), _options.get(), &error));
	os_signpost_interval_end(LOG_INTERVALS, compile_id, "shader_compile");
	_error = error;
	_device = nullptr;
	_source.reset();
	_options.reset();
	_loaded = true;
}

MTL::Library *MDLazyLibrary::get_library() {
	_load();
	return _library.get();
}

NS::Error *MDLazyLibrary::get_error() {
	_load();
	return _error;
}

#pragma mark - MDImmediateLibrary

/// Loads the MTLLibrary immediately on initialization, using Metal's async compilation API.
class MDImmediateLibrary final : public MDLibrary {
	NS::SharedPtr<MTL::Library> _library;
	NS::Error *_error = nullptr;
	std::mutex _cv_mutex;
	std::condition_variable _cv;
	bool _complete = false;

	void _check_and_wait() {
		std::unique_lock<std::mutex> lock(_cv_mutex);
		_cv.wait(lock, [this] { return _complete; });
	}

public:
	MDImmediateLibrary(ShaderCacheEntry *in_entry,
			MTL::Device *in_device_arg,
			NS::String *in_source,
			MTL::CompileOptions *in_options);
	~MDImmediateLibrary() override;

	MTL::Library *get_library() override;
	NS::Error *get_error() override;
};

MDImmediateLibrary::MDImmediateLibrary(ShaderCacheEntry *in_entry,
		MTL::Device *in_device_arg,
		NS::String *in_source,
		MTL::CompileOptions *in_options) :
		MDLibrary(in_entry
#ifdef DEV_ENABLED
				,
				in_source
#endif
		) {
	os_signpost_id_t compile_id = (os_signpost_id_t)(uintptr_t)this;
	os_signpost_interval_begin(LOG_INTERVALS, compile_id, "shader_compile",
			"shader_name=%{public}s stage=%{public}s hash=%X",
			in_entry->name.get_data(), SHADER_STAGE_NAMES[in_entry->stage], in_entry->key.short_sha());

	// Use Metal's async compilation API with std::function callback.
	in_device_arg->newLibrary(in_source, in_options, [this, compile_id, in_entry](MTL::Library *library, NS::Error *error) {
		os_signpost_interval_end(LOG_INTERVALS, compile_id, "shader_compile");
		if (library) {
			_library = NS::RetainPtr(library);
		}
		_error = error;
		if (error) {
			PRINT_ERROR(vformat(U"Error compiling shader %s: %s", in_entry->name.get_data(), error->localizedDescription()->utf8String()));
		}

		std::lock_guard<std::mutex> lock(_cv_mutex);
		_complete = true;
		_cv.notify_all();
	});
}

MDImmediateLibrary::~MDImmediateLibrary() {
	// Wait for the async compilation callback to complete before destroying to avoid segfault.
	_check_and_wait();
}

MTL::Library *MDImmediateLibrary::get_library() {
	_check_and_wait();
	return _library.get();
}

NS::Error *MDImmediateLibrary::get_error() {
	_check_and_wait();
	return _error;
}

#pragma mark - MDBinaryLibrary

/// Loads the MTLLibrary from pre-compiled binary data.
class MDBinaryLibrary final : public MDLibrary {
	NS::SharedPtr<MTL::Library> _library;
	NS::Error *_error = nullptr;

public:
	MDBinaryLibrary(ShaderCacheEntry *in_entry,
			MTL::Device *in_device_arg,
#ifdef DEV_ENABLED
			NS::String *in_source,
#endif
			dispatch_data_t in_data_arg);

	MTL::Library *get_library() override;
	NS::Error *get_error() override;
};

MDBinaryLibrary::MDBinaryLibrary(ShaderCacheEntry *in_entry,
		MTL::Device *in_device_arg,
#ifdef DEV_ENABLED
		NS::String *in_source,
#endif
		dispatch_data_t in_data_arg) :
		MDLibrary(in_entry
#ifdef DEV_ENABLED
				,
				in_source
#endif
		) {
	NS::Error *error = nullptr;
	_library = NS::TransferPtr(in_device_arg->newLibrary(in_data_arg, &error));
	if (error != nullptr) {
		_error = error;
		PRINT_ERROR(vformat("Unable to load shader library: %s", error->localizedDescription()->utf8String()));
	}
}

MTL::Library *MDBinaryLibrary::get_library() {
	return _library.get();
}

NS::Error *MDBinaryLibrary::get_error() {
	return _error;
}

#pragma mark - MDLibrary Factory Methods

std::shared_ptr<MDLibrary> MDLibrary::create(ShaderCacheEntry *in_entry,
		MTL::Device *in_device_arg,
		NS::String *in_source,
		MTL::CompileOptions *in_options,
		ShaderLoadStrategy in_strategy) {
	std::shared_ptr<MDLibrary> lib;
	switch (in_strategy) {
		case ShaderLoadStrategy::IMMEDIATE:
			[[fallthrough]];
		default:
			lib = std::make_shared<MDImmediateLibrary>(in_entry, in_device_arg, in_source, in_options);
			break;
		case ShaderLoadStrategy::LAZY:
			lib = std::make_shared<MDLazyLibrary>(in_entry, in_device_arg, in_source, in_options);
			break;
	}
	in_entry->library = lib;
	return lib;
}

std::shared_ptr<MDLibrary> MDLibrary::create(ShaderCacheEntry *in_entry,
		MTL::Device *in_device_arg,
#ifdef DEV_ENABLED
		NS::String *in_source,
#endif
		dispatch_data_t in_data_arg) {
	std::shared_ptr<MDLibrary> lib = std::make_shared<MDBinaryLibrary>(in_entry, in_device_arg,
#ifdef DEV_ENABLED
			in_source,
#endif
			in_data_arg);
	in_entry->library = lib;
	return lib;
}
