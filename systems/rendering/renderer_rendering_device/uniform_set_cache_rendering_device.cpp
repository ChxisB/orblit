/**************************************************************************/
/*  uniform_set_cache_rendering_device.cpp                                              */

#include "uniform_set_cache_rendering_device.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_device_binds.h"

UniformSetCacheRD *UniformSetCacheRD::singleton = nullptr;

void UniformSetCacheRD::register_members() {
	ClassRegistry::bind_static_method("UniformSetCacheRD", D_METHOD("get_cache", "shader", "set", "uniforms"), &UniformSetCacheRD::get_cache_array);
}

RID UniformSetCacheRD::get_cache_array(RID in_shader, uint32_t in_set_arg, const TypedArray<RDUniform> &in_uniforms) {
	thread_local LocalVector<RenderingDevice::Uniform> uniforms;
	uniforms.clear();

	for (int i = 0; i < in_uniforms.size(); i++) {
		Ref<RDUniform> uniform = in_uniforms[i];
		if (uniform.is_valid()) {
			uniforms.push_back(uniform->base);
		}
	}

	return UniformSetCacheRD::get_singleton()->get_cache_vec(in_shader, in_set_arg, uniforms);
}

void UniformSetCacheRD::_invalidate(Cache *in_cache) {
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
void UniformSetCacheRD::_uniform_set_invalidation_callback(void *in_userdata) {
	singleton->_invalidate(reinterpret_cast<Cache *>(in_userdata));
}

void UniformSetCacheRD::texture_replaced_in_uniform_set(void *in_cache_userdata, RID in_old_texture, RID in_new_texture) {
	if (!in_cache_userdata) {
		// Not a cache-managed uniform set, nothing to do.
		return;
	}

	Cache *found = reinterpret_cast<Cache *>(in_cache_userdata);

	// Remove from old hash bucket.
	if (found->prev) {
		found->prev->next = found->next;
	} else {
		uint32_t old_table_idx = found->hash % HASH_TABLE_SIZE;
		hash_table[old_table_idx] = found->next;
	}
	if (found->next) {
		found->next->prev = found->prev;
	}

	// Patch the uniforms: replace old texture RID with new.
	for (uint32_t i = 0; i < found->uniforms.size(); i++) {
		RenderingDevice::Uniform &u = found->uniforms[i];
		uint32_t id_count = u.get_id_count();
		for (uint32_t j = 0; j < id_count; j++) {
			if (u.get_id(j) == in_old_texture) {
				u.set_id(j, in_new_texture);
			}
		}
	}

	// Recompute hash.
	uint32_t h = hash_murmur3_one_64(found->shader.get_id());
	h = hash_murmur3_one_32(found->set, h);
	for (uint32_t i = 0; i < found->uniforms.size(); i++) {
		h = _hash_uniform(found->uniforms[i], h);
	}
	h = hash_fmix32(h);
	found->hash = h;

	// Insert into new hash bucket.
	uint32_t new_table_idx = h % HASH_TABLE_SIZE;
	found->prev = nullptr;
	found->next = hash_table[new_table_idx];
	if (hash_table[new_table_idx]) {
		hash_table[new_table_idx]->prev = found;
	}
	hash_table[new_table_idx] = found;
}

UniformSetCacheRD::UniformSetCacheRD() {
	RETURN_IF(singleton != nullptr);
	singleton = this;
}

UniformSetCacheRD::~UniformSetCacheRD() {
	if (cache_instances_used > 0) {
		PRINT_ERROR("At exit: " + itos(cache_instances_used) + " uniform set cache instance(s) still in use.");
	}
}
