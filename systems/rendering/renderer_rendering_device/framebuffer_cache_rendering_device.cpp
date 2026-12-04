/**************************************************************************/
/*  framebuffer_cache_rendering_device.cpp                                              */

#include "framebuffer_cache_rendering_device.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_device_binds.h"

FramebufferCacheRD *FramebufferCacheRD::singleton = nullptr;

void FramebufferCacheRD::register_members() {
	ClassRegistry::bind_static_method("FramebufferCacheRD", D_METHOD("get_cache_multipass", "textures", "passes", "views"), &FramebufferCacheRD::get_cache_multipass_array);
}

void FramebufferCacheRD::_invalidate(Cache *in_cache) {
	if (in_cache->prev) {
		in_cache->prev->next = in_cache->next;
	} else {
		// At beginning of table
		uint32_t table_idx = in_cache->hash % HASH_TABLE_SIZE;
		hash_table[table_idx] = in_cache->next;
	}

	if (in_cache->next) {
		in_cache->next->prev = in_cache->prev;
	}

	cache_allocator.free(in_cache);
	cache_instances_used--;
}
void FramebufferCacheRD::_framebuffer_invalidation_callback(void *in_userdata) {
	singleton->_invalidate(reinterpret_cast<Cache *>(in_userdata));
}

RID FramebufferCacheRD::get_cache_multipass_array(const TypedArray<RID> &in_textures, const TypedArray<RDFramebufferPass> &in_passes, uint32_t in_views) {
	Vector<RID> textures;
	Vector<RenderingDevice::FramebufferPass> passes;

	for (int i = 0; i < in_textures.size(); i++) {
		RID texture = in_textures[i];
		textures.push_back(texture); // store even if NULL
	}

	for (int i = 0; i < in_passes.size(); i++) {
		Ref<RDFramebufferPass> pass = in_passes[i];
		if (pass.is_valid()) {
			passes.push_back(pass->base);
		}
	}

	return FramebufferCacheRD::get_singleton()->get_cache_multipass(textures, passes, in_views);
}

FramebufferCacheRD::FramebufferCacheRD() {
	RETURN_IF(singleton != nullptr);
	singleton = this;
}

FramebufferCacheRD::~FramebufferCacheRD() {
	if (cache_instances_used > 0) {
		PRINT_ERROR("At exit: " + itos(cache_instances_used) + " framebuffer cache instance(s) still in use.");
	}
}
