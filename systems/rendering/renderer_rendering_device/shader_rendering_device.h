/**************************************************************************/
/*  shader_rendering_device.h                                                           */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "core/os/mutex.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system_types.h"

class StringBuilder;

class ShaderRD {
public:
	struct VariantDefine {
		int group = 0;
		CharString text;
		bool default_enabled = true;
		VariantDefine() {}
		VariantDefine(int in_group_arg, const String &in_text, bool in_default_enabled) {
			group = in_group_arg;
			default_enabled = in_default_enabled;
			text = in_text.utf8();
		}
	};

	typedef Pair<ShaderRD *, RID> ShaderVersionPair;
	typedef HashSet<ShaderVersionPair> ShaderVersionPairSet;

private:
	//versions
	CharString general_defines;
	Vector<VariantDefine> variant_defines;
	Vector<bool> variants_enabled;
	Vector<uint32_t> variant_to_group;
	HashMap<int, LocalVector<int>> group_to_variant_map;
	Vector<bool> group_enabled;

	Vector<RenderingDevice::PipelineImmutableSampler> immutable_samplers;
	Vector<uint64_t> dynamic_buffers;

	struct Version {
		Mutex *mutex = nullptr;
		CharString uniforms;
		CharString vertex_globals;
		CharString compute_globals;
		CharString fragment_globals;
		CharString raygen_globals;
		CharString any_hit_globals;
		CharString closest_hit_globals;
		CharString miss_globals;
		CharString intersection_globals;
		HashMap<StringName, CharString> code_sections;
		Vector<CharString> custom_defines;
		Vector<WorkerThreadPool::GroupID> group_compilation_tasks;
		Vector<bool> group_loaded_from_cache;

		Vector<Vector<uint8_t>> variant_data;
		Vector<RID> variants;

		bool valid;
		bool compile_failed = false;
		bool dirty;
		bool initialize_needed;
		bool embedded;
	};

	struct CompileData {
		Version *version;
		int group = 0;
	};

	// Vector will have the size of SHADER_STAGE_MAX and unused stages will have empty strings.
	void _compile_variant(uint32_t in_variant, CompileData in_data_arg);

	void _initialize_version(Version *in_version_arg);
	void _clear_version(Version *in_version_arg);
	void _compile_version_start(Version *in_version_arg, int in_group_arg);
	void _compile_version_end(Version *in_version_arg, int in_group_arg);
	void _compile_ensure_finished(Version *in_version_arg);
	void _allocate_placeholders(Version *in_version_arg, int in_group_arg);

	RID_Owner<Version, true> version_owner;
	Mutex versions_mutex;
	HashMap<RID, Mutex *> version_mutexes;

	struct StageTemplate {
		struct Chunk {
			enum Type {
				TYPE_VERSION_DEFINES,
				TYPE_MATERIAL_UNIFORMS,
				TYPE_VERTEX_GLOBALS,
				TYPE_FRAGMENT_GLOBALS,
				TYPE_COMPUTE_GLOBALS,
				TYPE_RAYGEN_GLOBALS,
				TYPE_ANY_HIT_GLOBALS,
				TYPE_CLOSEST_HIT_GLOBALS,
				TYPE_MISS_GLOBALS,
				TYPE_INTERSECTION_GLOBALS,
				TYPE_CODE,
				TYPE_TEXT
			};

			Type type;
			StringName code;
			CharString text;
		};
		LocalVector<Chunk> chunks;
	};

	RenderingDevice::PipelineType pipeline_type = RenderingDevice::PIPELINE_TYPE_RASTERIZATION;

	String name;

	CharString base_compute_defines;

	String base_sha256;
	LocalVector<String> group_sha256;

	static inline ShaderVersionPairSet shader_versions_embedded_set;
	static inline Mutex shader_versions_embedded_set_mutex;

	static String shader_cache_user_dir;
	static String shader_cache_res_dir;
	static bool shader_cache_cleanup_on_start;
	static bool shader_cache_save_compressed;
	static bool shader_cache_save_compressed_zstd;
	static bool shader_cache_save_debug;
	bool shader_cache_user_dir_valid = false;
	bool shader_cache_res_dir_valid = false;

	enum StageType {
		STAGE_TYPE_VERTEX,
		STAGE_TYPE_FRAGMENT,
		STAGE_TYPE_COMPUTE,
		STAGE_TYPE_RAYGEN,
		STAGE_TYPE_ANY_HIT,
		STAGE_TYPE_CLOSEST_HIT,
		STAGE_TYPE_MISS,
		STAGE_TYPE_INTERSECTION,
		STAGE_TYPE_MAX,
	};

	StageTemplate stage_templates[STAGE_TYPE_MAX];

	void _build_variant_code(StringBuilder &in_builder, uint32_t in_variant, const Version *in_version_arg, const StageTemplate &in_template);
	Vector<String> _build_variant_stage_sources(uint32_t in_variant, CompileData in_data_arg);

	void _add_stage(const char *in_code_arg, StageType in_stage_type);

	String _version_get_sha1(Version *in_version_arg) const;
	String _get_cache_file_relative_path(Version *in_version_arg, int in_group_arg, const String &in_api_name);
	String _get_cache_file_path(Version *in_version_arg, int in_group_arg, const String &in_api_name, bool in_user_dir);
	void _load_variant_from_cache(uint32_t in_variant, CompileData in_data_arg);
	bool _load_from_cache(Version *in_version_arg, int in_group_arg);
	void _save_to_cache(Version *in_version_arg, int in_group_arg);
	void _initialize_cache();
	void _version_set(Version *in_version_arg, const HashMap<String, String> &in_code_arg, const Vector<String> &in_custom_defines);

protected:
	ShaderRD();
	// Decompresses the shader code embedded in the headers generated by `rendering_device_shader_builders.py`.
	static CharString _decompress_code(const uint8_t *in_compressed, int in_compressed_size, int in_size_arg);
	void setup(const char *in_vertex_code, const char *in_fragment_code, const char *in_compute_code, const char *in_name_arg);
	void setup_raytracing(const char *in_raygen_code, const char *in_any_hit_code, const char *in_closest_hit_code, const char *in_miss_code, const char *in_intersection_code, const char *in_name_arg);

public:
	RID version_create(bool in_embedded = true);

	void version_set_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_vertex_globals, const String &in_fragment_globals, const Vector<String> &in_custom_defines);
	void version_set_compute_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_compute_globals, const Vector<String> &in_custom_defines);
	void version_set_raytracing_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_raygen_globals, const String &in_any_hit_globals, const String &in_closest_hit_globals, const String &in_miss_globals, const String &in_intersection_globals, const Vector<String> &in_custom_defines);

	_FORCE_INLINE_ RID version_get_shader(RID in_version_arg, int in_variant) {
		RETURN_VALUE_IF_BAD_INDEX(in_variant, variant_defines.size(), RID());
		RETURN_VALUE_IF(!variants_enabled[in_variant], RID());

		Version *version = version_owner.get_or_null(in_version_arg);
		RETURN_VALUE_IF_NULL(version, RID());

		MutexLock lock(*version->mutex);

		if (version->dirty) {
			_initialize_version(version);
			for (int i = 0; i < group_enabled.size(); i++) {
				if (!group_enabled[i]) {
					_allocate_placeholders(version, i);
					continue;
				}
				_compile_version_start(version, i);
			}
		}

		uint32_t group = variant_to_group[in_variant];
		if (version->group_compilation_tasks[group] != 0) {
			_compile_version_end(version, group);
		}

		if (!version->valid) {
			return RID();
		}

		return version->variants[in_variant];
	}

	bool version_is_valid(RID in_version_arg);

	bool version_free(RID in_version_arg);

	// Enable/disable variants for things that you know won't be used at engine initialization time .
	void set_variant_enabled(int in_variant, bool in_enabled);
	bool is_variant_enabled(int in_variant) const;
	int64_t get_variant_count() const;
	int get_variant_to_group(int in_variant) const;

	// Enable/disable groups for things that might be enabled at run time.
	void enable_group(int in_group_arg);
	bool is_group_enabled(int in_group_arg) const;
	int64_t get_group_count() const;
	const LocalVector<int> &get_group_to_variants(int in_group_arg) const;

	const String &get_name() const;

	const Vector<uint64_t> &get_dynamic_buffers() const;

	static void shaders_embedded_set_lock();
	static const ShaderVersionPairSet &shaders_embedded_set_get();
	static void shaders_embedded_set_unlock();

	static void set_shader_cache_user_dir(const String &in_dir_arg);
	static const String &get_shader_cache_user_dir();
	static void set_shader_cache_res_dir(const String &in_dir_arg);
	static const String &get_shader_cache_res_dir();
	static void set_shader_cache_save_compressed(bool in_enable);
	static void set_shader_cache_save_compressed_zstd(bool in_enable);
	static void set_shader_cache_save_debug(bool in_enable);

	static Vector<RenderingDevice::ShaderStageSPIRVData> compile_stages(const Vector<String> &in_stage_sources, const Vector<uint64_t> &in_dynamic_buffers);
	static PackedByteArray save_shader_cache_bytes(const LocalVector<int> &in_variants, const Vector<Vector<uint8_t>> &in_variant_data);

	Vector<String> version_build_variant_stage_sources(RID in_version_arg, int in_variant);
	RenderingSystemTypes::ShaderNativeSourceCode version_get_native_source_code(RID in_version_arg);
	String version_get_cache_file_relative_path(RID in_version_arg, int in_group_arg, const String &in_api_name);

	struct DynamicBuffer {
		static uint64_t encode(uint32_t in_set_id, uint32_t in_binding) {
			return uint64_t(in_set_id) << 32ul | uint64_t(in_binding);
		}
	};

	// Dynamic Buffers specifies Which buffers will be persistent/dynamic when used.
	// See DynamicBuffer::encode. We need this argument because SPIR-V does not distinguish between a
	// uniform buffer and a dynamic uniform buffer. At shader level they're the same thing, but the PSO
	// is created slightly differently and they're bound differently.
	// On D3D12 the Root Layout is also different.
	void initialize(const Vector<String> &in_variant_defines, const String &in_general_defines = "", const Vector<RenderingDevice::PipelineImmutableSampler> &in_immutable_samplers = Vector<RenderingDevice::PipelineImmutableSampler>(), const Vector<uint64_t> &in_dynamic_buffers = Vector<uint64_t>());
	void initialize(const Vector<VariantDefine> &in_variant_defines, const String &in_general_defines = "", const Vector<RenderingDevice::PipelineImmutableSampler> &in_immutable_samplers = Vector<RenderingDevice::PipelineImmutableSampler>(), const Vector<uint64_t> &in_dynamic_buffers = Vector<uint64_t>());

	virtual ~ShaderRD();
};
