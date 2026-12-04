/**************************************************************************/
/*  shader_rendering_device.cpp                                                         */

#include "shader_rendering_device.h"

#include "core/config/engine.h"
#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "core/string/string_builder.h"
#include "core/version.h"
#include "systems/rendering/shader_include_db.h"

#define ENABLE_SHADER_CACHE 1

void ShaderRD::_add_stage(const char *in_code_arg, StageType in_stage_type) {
	Vector<String> lines = String(in_code_arg).split("\n");

	String text;

	int line_count = lines.size();
	for (int i = 0; i < line_count; i++) {
		const String &l = lines[i];
		bool push_chunk = false;

		StageTemplate::Chunk chunk;

		if (l.begins_with("#VERSION_DEFINES")) {
			chunk.type = StageTemplate::Chunk::TYPE_VERSION_DEFINES;
			push_chunk = true;
		} else if (l.begins_with("#GLOBALS")) {
			switch (in_stage_type) {
				case STAGE_TYPE_VERTEX:
					chunk.type = StageTemplate::Chunk::TYPE_VERTEX_GLOBALS;
					break;
				case STAGE_TYPE_FRAGMENT:
					chunk.type = StageTemplate::Chunk::TYPE_FRAGMENT_GLOBALS;
					break;
				case STAGE_TYPE_COMPUTE:
					chunk.type = StageTemplate::Chunk::TYPE_COMPUTE_GLOBALS;
					break;
				case STAGE_TYPE_RAYGEN:
					chunk.type = StageTemplate::Chunk::TYPE_RAYGEN_GLOBALS;
					break;
				case STAGE_TYPE_ANY_HIT:
					chunk.type = StageTemplate::Chunk::TYPE_ANY_HIT_GLOBALS;
					break;
				case STAGE_TYPE_CLOSEST_HIT:
					chunk.type = StageTemplate::Chunk::TYPE_CLOSEST_HIT_GLOBALS;
					break;
				case STAGE_TYPE_MISS:
					chunk.type = StageTemplate::Chunk::TYPE_MISS_GLOBALS;
					break;
				case STAGE_TYPE_INTERSECTION:
					chunk.type = StageTemplate::Chunk::TYPE_INTERSECTION_GLOBALS;
					break;
				default: {
				}
			}

			push_chunk = true;
		} else if (l.begins_with("#MATERIAL_UNIFORMS")) {
			chunk.type = StageTemplate::Chunk::TYPE_MATERIAL_UNIFORMS;
			push_chunk = true;
		} else if (l.begins_with("#CODE")) {
			chunk.type = StageTemplate::Chunk::TYPE_CODE;
			push_chunk = true;
			chunk.code = l.replace_first("#CODE", String()).remove_char(':').strip_edges().to_upper();
		} else if (l.begins_with("#include ")) {
			String include_file = l.replace("#include ", "").strip_edges();
			if (include_file[0] == '"') {
				int end_pos = include_file.find_char('"', 1);
				if (end_pos >= 0) {
					include_file = include_file.substr(1, end_pos - 1);

					String include_code = ShaderIncludeDB::get_built_in_include_file(include_file);
					if (!include_code.is_empty()) {
						// Add these lines into our parse list so we parse them as well.
						Vector<String> include_lines = include_code.split("\n");

						for (int j = include_lines.size() - 1; j >= 0; j--) {
							lines.insert(i + 1, include_lines[j]);
						}

						line_count = lines.size();
					} else {
						// Add it in as is.
						text += l + "\n";
					}
				} else {
					// Add it in as is.
					text += l + "\n";
				}
			} else {
				// Add it in as is.
				text += l + "\n";
			}
		} else {
			text += l + "\n";
		}

		if (push_chunk) {
			if (!text.is_empty()) {
				StageTemplate::Chunk text_chunk;
				text_chunk.type = StageTemplate::Chunk::TYPE_TEXT;
				text_chunk.text = text.utf8();
				stage_templates[in_stage_type].chunks.push_back(text_chunk);
				text = String();
			}
			stage_templates[in_stage_type].chunks.push_back(chunk);
		}
	}

	if (!text.is_empty()) {
		StageTemplate::Chunk text_chunk;
		text_chunk.type = StageTemplate::Chunk::TYPE_TEXT;
		text_chunk.text = text.utf8();
		stage_templates[in_stage_type].chunks.push_back(text_chunk);
		text = String();
	}
}

CharString ShaderRD::_decompress_code(const uint8_t *in_compressed, int in_compressed_size, int in_size_arg) {
	CharString code;
	code.resize_uninitialized(in_size_arg);
	const int64_t ret = Compression::decompress((uint8_t *)code.ptrw(), in_size_arg, in_compressed, in_compressed_size, Compression::MODE_DEFLATE);
	RETURN_VALUE_IF_MSG(ret != in_size_arg, CharString(), "Embedded shader code is corrupt.");
	return code;
}

void ShaderRD::setup(const char *in_vertex_code, const char *in_fragment_code, const char *in_compute_code, const char *in_name_arg) {
	name = in_name_arg;

	if (in_compute_code) {
		_add_stage(in_compute_code, STAGE_TYPE_COMPUTE);
		pipeline_type = RenderingDevice::PIPELINE_TYPE_COMPUTE;
	} else {
		pipeline_type = RenderingDevice::PIPELINE_TYPE_RASTERIZATION;
		if (in_vertex_code) {
			_add_stage(in_vertex_code, STAGE_TYPE_VERTEX);
		}
		if (in_fragment_code) {
			_add_stage(in_fragment_code, STAGE_TYPE_FRAGMENT);
		}
	}

	StringBuilder tohash;
	tohash.append("[OrblitVersionNumber]");
	tohash.append(ORBLIT_VERSION_NUMBER);
	tohash.append("[OrblitVersionHash]");
	tohash.append(ORBLIT_VERSION_HASH);
	tohash.append("[Vertex]");
	tohash.append(in_vertex_code ? in_vertex_code : "");
	tohash.append("[Fragment]");
	tohash.append(in_fragment_code ? in_fragment_code : "");
	tohash.append("[Compute]");
	tohash.append(in_compute_code ? in_compute_code : "");
	tohash.append("[DebugInfo]");
	tohash.append(Engine::get_singleton()->is_generate_spirv_debug_info_enabled() ? "1" : "0");

	base_sha256 = tohash.as_string().sha256_text();
}

void ShaderRD::setup_raytracing(const char *in_raygen_code, const char *in_any_hit_code, const char *in_closest_hit_code, const char *in_miss_code, const char *in_intersection_code, const char *in_name_arg) {
	name = in_name_arg;

	pipeline_type = RenderingDevice::PIPELINE_TYPE_RAYTRACING;
	if (in_raygen_code) {
		_add_stage(in_raygen_code, STAGE_TYPE_RAYGEN);
	}
	if (in_any_hit_code) {
		_add_stage(in_any_hit_code, STAGE_TYPE_ANY_HIT);
	}
	if (in_closest_hit_code) {
		_add_stage(in_closest_hit_code, STAGE_TYPE_CLOSEST_HIT);
	}
	if (in_miss_code) {
		_add_stage(in_miss_code, STAGE_TYPE_MISS);
	}
	if (in_intersection_code) {
		_add_stage(in_intersection_code, STAGE_TYPE_INTERSECTION);
	}

	StringBuilder tohash;
	tohash.append("[OrblitVersionNumber]");
	tohash.append(ORBLIT_VERSION_NUMBER);
	tohash.append("[OrblitVersionHash]");
	tohash.append(ORBLIT_VERSION_HASH);
	tohash.append("[Raygen]");
	tohash.append(in_raygen_code ? in_raygen_code : "");
	tohash.append("[AnyHit]");
	tohash.append(in_any_hit_code ? in_any_hit_code : "");
	tohash.append("[ClosestHit]");
	tohash.append(in_closest_hit_code ? in_closest_hit_code : "");
	tohash.append("[Miss]");
	tohash.append(in_miss_code ? in_miss_code : "");
	tohash.append("[Intersection]");
	tohash.append(in_intersection_code ? in_intersection_code : "");
	tohash.append("[DebugInfo]");
	tohash.append(Engine::get_singleton()->is_generate_spirv_debug_info_enabled() ? "1" : "0");

	base_sha256 = tohash.as_string().sha256_text();
}

RID ShaderRD::version_create(bool in_embedded) {
	//initialize() was never called
	RETURN_VALUE_IF(group_to_variant_map.is_empty(), RID());

	Version version;
	version.dirty = true;
	version.valid = false;
	version.initialize_needed = true;
	version.embedded = in_embedded;
	version.variants.clear();
	version.variant_data.clear();

	version.mutex = heap_new(Mutex);
	RID rid = version_owner.make_rid(version);
	{
		MutexLock lock(versions_mutex);
		version_mutexes.insert(rid, version.mutex);
	}

	if (in_embedded) {
		MutexLock lock(shader_versions_embedded_set_mutex);
		shader_versions_embedded_set.insert({ this, rid });
	}

	return rid;
}

void ShaderRD::_initialize_version(Version *in_version_arg) {
	_clear_version(in_version_arg);

	in_version_arg->valid = false;
	in_version_arg->compile_failed = false;
	in_version_arg->dirty = false;

	in_version_arg->variants.resize_initialized(variant_defines.size());
	in_version_arg->variant_data.resize(variant_defines.size());
	in_version_arg->group_compilation_tasks.resize_initialized(group_enabled.size());
	in_version_arg->group_loaded_from_cache.resize_initialized(group_enabled.size());
}

void ShaderRD::_clear_version(Version *in_version_arg) {
	_compile_ensure_finished(in_version_arg);

	// Clear versions if they exist.
	if (!in_version_arg->variants.is_empty()) {
		for (int i = 0; i < variant_defines.size(); i++) {
			if (in_version_arg->variants[i].is_valid()) {
				RenderingDevice::get_singleton()->free_rid(in_version_arg->variants[i]);
			}
		}

		in_version_arg->variants.clear();
		in_version_arg->variant_data.clear();
	}
}

void ShaderRD::_build_variant_code(StringBuilder &builder, uint32_t in_variant, const Version *in_version_arg, const StageTemplate &in_template) {
	for (const StageTemplate::Chunk &chunk : in_template.chunks) {
		switch (chunk.type) {
			case StageTemplate::Chunk::TYPE_VERSION_DEFINES: {
				builder.append("\n"); //make sure defines begin at newline
				builder.append(general_defines.get_data());
				builder.append(variant_defines[in_variant].text.get_data());
				for (int j = 0; j < in_version_arg->custom_defines.size(); j++) {
					builder.append(in_version_arg->custom_defines[j].get_data());
				}
				builder.append("\n"); //make sure defines begin at newline
				if (in_version_arg->uniforms.size()) {
					builder.append("#define MATERIAL_UNIFORMS_USED\n");
				}
				for (const KeyValue<StringName, CharString> &E : in_version_arg->code_sections) {
					builder.append(String("#define ") + String(E.key) + "_CODE_USED\n");
				}
				builder.append(String("#define RENDER_DRIVER_") + OS::get_singleton()->get_current_rendering_driver_name().to_upper() + "\n");
				builder.append("#define samplerExternalOES sampler2D\n");
				builder.append("#define textureExternalOES texture2D\n");
			} break;
			case StageTemplate::Chunk::TYPE_MATERIAL_UNIFORMS: {
				builder.append(in_version_arg->uniforms.get_data()); //uniforms (same for vertex and fragment)
			} break;
			case StageTemplate::Chunk::TYPE_VERTEX_GLOBALS: {
				builder.append(in_version_arg->vertex_globals.get_data()); // vertex globals
			} break;
			case StageTemplate::Chunk::TYPE_FRAGMENT_GLOBALS: {
				builder.append(in_version_arg->fragment_globals.get_data()); // fragment globals
			} break;
			case StageTemplate::Chunk::TYPE_COMPUTE_GLOBALS: {
				builder.append(in_version_arg->compute_globals.get_data()); // compute globals
			} break;
			case StageTemplate::Chunk::TYPE_RAYGEN_GLOBALS: {
				builder.append(in_version_arg->raygen_globals.get_data()); // raygen globals
			} break;
			case StageTemplate::Chunk::TYPE_ANY_HIT_GLOBALS: {
				builder.append(in_version_arg->any_hit_globals.get_data()); // any_hit globals
			} break;
			case StageTemplate::Chunk::TYPE_CLOSEST_HIT_GLOBALS: {
				builder.append(in_version_arg->closest_hit_globals.get_data()); // closest_hit globals
			} break;
			case StageTemplate::Chunk::TYPE_MISS_GLOBALS: {
				builder.append(in_version_arg->miss_globals.get_data()); // miss globals
			} break;
			case StageTemplate::Chunk::TYPE_INTERSECTION_GLOBALS: {
				builder.append(in_version_arg->intersection_globals.get_data()); // intersection globals
			} break;
			case StageTemplate::Chunk::TYPE_CODE: {
				if (in_version_arg->code_sections.has(chunk.code)) {
					builder.append(in_version_arg->code_sections[chunk.code].get_data());
				}
			} break;
			case StageTemplate::Chunk::TYPE_TEXT: {
				builder.append(chunk.text.get_data());
			} break;
		}
	}
}

Vector<String> ShaderRD::_build_variant_stage_sources(uint32_t in_variant, CompileData in_data_arg) {
	if (!variants_enabled[in_variant]) {
		return Vector<String>(); // Variant is disabled, return.
	}

	Vector<String> stage_sources;
	stage_sources.resize(RenderingDevice::SHADER_STAGE_MAX);

	if (pipeline_type == RenderingDevice::PIPELINE_TYPE_COMPUTE) {
		// Compute stage.
		StringBuilder builder;
		_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_COMPUTE]);
		stage_sources.write[RenderingDevice::SHADER_STAGE_COMPUTE] = builder.as_string();
	} else if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RAYTRACING) {
		{
			// Raygen stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_RAYGEN]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_RAYGEN] = builder.as_string();
		}

		{
			// Any hit stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_ANY_HIT]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_ANY_HIT] = builder.as_string();
		}

		{
			// Closest hit stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_CLOSEST_HIT]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_CLOSEST_HIT] = builder.as_string();
		}

		{
			// Miss stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_MISS]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_MISS] = builder.as_string();
		}

		{
			// Intersection stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_INTERSECTION]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_INTERSECTION] = builder.as_string();
		}
	} else {
		{
			// Vertex stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_VERTEX]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_VERTEX] = builder.as_string();
		}

		{
			// Fragment stage.
			StringBuilder builder;
			_build_variant_code(builder, in_variant, in_data_arg.version, stage_templates[STAGE_TYPE_FRAGMENT]);
			stage_sources.write[RenderingDevice::SHADER_STAGE_FRAGMENT] = builder.as_string();
		}
	}

	return stage_sources;
}

void ShaderRD::_compile_variant(uint32_t in_variant, CompileData in_data_arg) {
	uint32_t variant = group_to_variant_map[in_data_arg.group][in_variant];
	if (!variants_enabled[variant]) {
		return; // Variant is disabled, return.
	}

	Vector<String> variant_stage_sources = _build_variant_stage_sources(variant, in_data_arg);
	Vector<RenderingDevice::ShaderStageSPIRVData> variant_stages = compile_stages(variant_stage_sources, dynamic_buffers);
	RETURN_IF(variant_stages.is_empty());

	Vector<uint8_t> shader_data = RenderingDevice::get_singleton()->shader_compile_binary_from_spirv(variant_stages, name + ":" + itos(variant));
	RETURN_IF(shader_data.is_empty());

	{
		in_data_arg.version->variants.write[variant] = RenderingDevice::get_singleton()->shader_create_from_bytecode_with_samplers(shader_data, in_data_arg.version->variants[variant], immutable_samplers);
		in_data_arg.version->variant_data.write[variant] = shader_data;
	}
}

Vector<String> ShaderRD::version_build_variant_stage_sources(RID in_version_arg, int in_variant) {
	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_VALUE_IF_NULL(version, Vector<String>());

	if (version->dirty) {
		_initialize_version(version);
	}

	CompileData compile_data;
	compile_data.version = version;
	compile_data.group = variant_to_group[in_variant];
	return _build_variant_stage_sources(in_variant, compile_data);
}

RenderingSystemTypes::ShaderNativeSourceCode ShaderRD::version_get_native_source_code(RID in_version_arg) {
	Version *version = version_owner.get_or_null(in_version_arg);
	RenderingSystemTypes::ShaderNativeSourceCode source_code;
	RETURN_VALUE_IF_NULL(version, source_code);

	MutexLock lock(*version->mutex);

	source_code.versions.resize(variant_defines.size());

	for (int i = 0; i < source_code.versions.size(); i++) {
		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RASTERIZATION) {
			// Vertex stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_VERTEX]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "vertex";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}

		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RASTERIZATION) {
			// Fragment stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_FRAGMENT]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "fragment";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}

		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_COMPUTE) {
			// Compute stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_COMPUTE]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "compute";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}

		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RAYTRACING) {
			// Raygen stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_RAYGEN]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "raygen";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}
		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RAYTRACING) {
			// Any hit stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_ANY_HIT]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "any_hit";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}
		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RAYTRACING) {
			// Closest hit stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_CLOSEST_HIT]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "closest_hit";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}
		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RAYTRACING) {
			// Miss stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_MISS]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "miss";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}
		if (pipeline_type == RenderingDevice::PIPELINE_TYPE_RAYTRACING) {
			// Intersection stage.

			StringBuilder builder;
			_build_variant_code(builder, i, version, stage_templates[STAGE_TYPE_INTERSECTION]);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "intersection";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}
	}

	return source_code;
}

String ShaderRD::version_get_cache_file_relative_path(RID in_version_arg, int in_group_arg, const String &in_api_name) {
	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_VALUE_IF_NULL(version, String());

	return _get_cache_file_relative_path(version, in_group_arg, in_api_name);
}

String ShaderRD::_version_get_sha1(Version *in_version_arg) const {
	StringBuilder hash_build;

	hash_build.append("[uniforms]");
	hash_build.append(in_version_arg->uniforms.get_data());
	hash_build.append("[vertex_globals]");
	hash_build.append(in_version_arg->vertex_globals.get_data());
	hash_build.append("[fragment_globals]");
	hash_build.append(in_version_arg->fragment_globals.get_data());
	hash_build.append("[compute_globals]");
	hash_build.append(in_version_arg->compute_globals.get_data());
	hash_build.append("[raygen_globals]");
	hash_build.append(in_version_arg->raygen_globals.get_data());
	hash_build.append("[any_hit_globals]");
	hash_build.append(in_version_arg->any_hit_globals.get_data());
	hash_build.append("[closest_hit_globals]");
	hash_build.append(in_version_arg->closest_hit_globals.get_data());
	hash_build.append("[miss_globals]");
	hash_build.append(in_version_arg->miss_globals.get_data());
	hash_build.append("[intersection_globals]");
	hash_build.append(in_version_arg->intersection_globals.get_data());

	Vector<StringName> code_sections;
	for (const KeyValue<StringName, CharString> &E : in_version_arg->code_sections) {
		code_sections.push_back(E.key);
	}
	code_sections.sort_custom<StringName::AlphCompare>();

	for (int i = 0; i < code_sections.size(); i++) {
		hash_build.append(String("[code:") + String(code_sections[i]) + "]");
		hash_build.append(in_version_arg->code_sections[code_sections[i]].get_data());
	}
	for (int i = 0; i < in_version_arg->custom_defines.size(); i++) {
		hash_build.append("[custom_defines:" + itos(i) + "]");
		hash_build.append(in_version_arg->custom_defines[i].get_data());
	}

	return hash_build.as_string().sha1_text();
}

static const char *shader_file_header = "GDSC";
static const uint32_t cache_file_version = 4;

String ShaderRD::_get_cache_file_relative_path(Version *in_version_arg, int in_group_arg, const String &in_api_name) {
	String sha1 = _version_get_sha1(in_version_arg);
	return name.path_join(group_sha256[in_group_arg]).path_join(sha1) + "." + in_api_name + ".cache";
}

String ShaderRD::_get_cache_file_path(Version *in_version_arg, int in_group_arg, const String &in_api_name, bool in_user_dir) {
	const String &shader_cache_dir = in_user_dir ? shader_cache_user_dir : shader_cache_res_dir;
	String relative_path = _get_cache_file_relative_path(in_version_arg, in_group_arg, in_api_name);
	return shader_cache_dir.path_join(relative_path);
}

void ShaderRD::_load_variant_from_cache(uint32_t in_variant, CompileData in_data_arg) {
	uint32_t variant = group_to_variant_map[in_data_arg.group][in_variant];
	if (!variants_enabled[variant]) {
		in_data_arg.version->variants.write[variant] = RID();
		return; // Variant is disabled, return.
	}

	in_data_arg.version->variants.write[variant] = RenderingDevice::get_singleton()->shader_create_from_bytecode_with_samplers(in_data_arg.version->variant_data[variant], in_data_arg.version->variants[variant], immutable_samplers);
}

bool ShaderRD::_load_from_cache(Version *in_version_arg, int in_group_arg) {
	String api_safe_name = String(RenderingDevice::get_singleton()->get_device_api_name()).validate_filename().to_lower();
	Ref<FileAccess> f;
	if (shader_cache_user_dir_valid) {
		f = FileAccess::open(_get_cache_file_path(in_version_arg, in_group_arg, api_safe_name, true), FileAccess::READ);
	}

	if (f.is_null() && shader_cache_res_dir_valid) {
		f = FileAccess::open(_get_cache_file_path(in_version_arg, in_group_arg, api_safe_name, false), FileAccess::READ);
	}

	if (f.is_null()) {
		const String &sha1 = _version_get_sha1(in_version_arg);
		print_verbose(vformat("Shader cache miss for %s", name.path_join(group_sha256[in_group_arg]).path_join(sha1)));
		return false;
	}

	char header[5] = { 0, 0, 0, 0, 0 };
	f->get_buffer((uint8_t *)header, 4);
	RETURN_VALUE_IF(header != String(shader_file_header), false);

	uint32_t file_version = f->get_32();
	if (file_version != cache_file_version) {
		return false; // wrong version
	}

	uint32_t variant_count = f->get_32();

	RETURN_VALUE_IF(variant_count != (uint32_t)group_to_variant_map[in_group_arg].size(), false); //should not happen but check

	for (uint32_t i = 0; i < variant_count; i++) {
		int variant_id = group_to_variant_map[in_group_arg][i];
		uint32_t variant_size = f->get_32();
		if (!variants_enabled[variant_id]) {
			f->seek(f->get_position() + variant_size);
			continue;
		}
		if (variant_size == 0) {
			// A new variant has been requested, failing the entire load will generate it
			print_verbose(vformat("Shader cache miss for %s due to missing variant %d", name.path_join(group_sha256[in_group_arg]).path_join(_version_get_sha1(in_version_arg)), variant_id));
			return false;
		}
		Vector<uint8_t> variant_bytes;
		variant_bytes.resize(variant_size);

		uint32_t br = f->get_buffer(variant_bytes.ptrw(), variant_size);

		RETURN_VALUE_IF(br != variant_size, false);

		in_version_arg->variant_data.write[variant_id] = variant_bytes;
	}

	CompileData compile_data;
	compile_data.version = in_version_arg;
	compile_data.group = in_group_arg;

	WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &ShaderRD::_load_variant_from_cache, compile_data, variant_count, -1, true, "LoadVariantFromCache");
	in_version_arg->group_compilation_tasks.write[in_group_arg] = group_task;
	in_version_arg->group_loaded_from_cache.write[in_group_arg] = true;

	return true;
}

void ShaderRD::_save_to_cache(Version *in_version_arg, int in_group_arg) {
	RETURN_IF(!shader_cache_user_dir_valid);
	String api_safe_name = String(RenderingDevice::get_singleton()->get_device_api_name()).validate_filename().to_lower();
	const String &path = _get_cache_file_path(in_version_arg, in_group_arg, api_safe_name, true);
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
	RETURN_IF(f.is_null());

	PackedByteArray shader_cache_bytes = ShaderRD::save_shader_cache_bytes(group_to_variant_map[in_group_arg], in_version_arg->variant_data);
	f->store_buffer(shader_cache_bytes);
}

void ShaderRD::_allocate_placeholders(Version *in_version_arg, int in_group_arg) {
	RETURN_IF(in_version_arg->variants.is_empty());

	for (uint32_t i = 0; i < group_to_variant_map[in_group_arg].size(); i++) {
		int variant_id = group_to_variant_map[in_group_arg][i];
		RID shader = RenderingDevice::get_singleton()->shader_create_placeholder();
		{
			in_version_arg->variants.write[variant_id] = shader;
		}
	}
}

// Try to compile all variants for a given group.
// Will skip variants that are disabled.
void ShaderRD::_compile_version_start(Version *in_version_arg, int in_group_arg) {
	if (!group_enabled[in_group_arg]) {
		return;
	}

	in_version_arg->dirty = false;

#if ENABLE_SHADER_CACHE
	if (shader_cache_user_dir_valid || shader_cache_res_dir_valid) {
		if (_load_from_cache(in_version_arg, in_group_arg)) {
			return;
		}
	}
#endif

	CompileData compile_data;
	compile_data.version = in_version_arg;
	compile_data.group = in_group_arg;

	WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &ShaderRD::_compile_variant, compile_data, group_to_variant_map[in_group_arg].size(), -1, true, CACHED_NAME("ShaderCompilation"));
	in_version_arg->group_compilation_tasks.write[in_group_arg] = group_task;
	in_version_arg->group_loaded_from_cache.write[in_group_arg] = false;
}

void ShaderRD::_compile_version_end(Version *in_version_arg, int in_group_arg) {
	if (in_version_arg->group_compilation_tasks.size() <= in_group_arg || in_version_arg->group_compilation_tasks[in_group_arg] == 0) {
		return;
	}
	WorkerThreadPool::GroupID group_task = in_version_arg->group_compilation_tasks[in_group_arg];
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);
	in_version_arg->group_compilation_tasks.write[in_group_arg] = 0;

	if (in_version_arg->compile_failed) {
		return; // An earlier group failed, so the version stays invalid.
	}

	bool all_valid = true;

	for (uint32_t i = 0; i < group_to_variant_map[in_group_arg].size(); i++) {
		int variant_id = group_to_variant_map[in_group_arg][i];
		if (!variants_enabled[variant_id]) {
			continue; // Disabled.
		}
		if (in_version_arg->variants[variant_id].is_null()) {
			all_valid = false;
			break;
		}
	}

	if (!all_valid) {
		// Free only this group. Other groups may still be compiling into their own shaders, and the vectors keep
		// their size so those tasks and later lookups stay in range. _clear_version frees the rest.
		for (uint32_t i = 0; i < group_to_variant_map[in_group_arg].size(); i++) {
			int variant_id = group_to_variant_map[in_group_arg][i];
			if (in_version_arg->variants[variant_id].is_valid()) {
				RenderingDevice::get_singleton()->free_rid(in_version_arg->variants[variant_id]);
				in_version_arg->variants.write[variant_id] = RID();
			}
		}

		in_version_arg->valid = false;
		in_version_arg->compile_failed = true;
		return;
	}
#if ENABLE_SHADER_CACHE
	else if (shader_cache_user_dir_valid && !in_version_arg->group_loaded_from_cache[in_group_arg]) {
		_save_to_cache(in_version_arg, in_group_arg);
	}
#endif

	in_version_arg->valid = true;
}

void ShaderRD::_compile_ensure_finished(Version *in_version_arg) {
	// Wait for compilation of existing groups if necessary.
	for (int i = 0; i < group_enabled.size(); i++) {
		_compile_version_end(in_version_arg, i);
	}
}

void ShaderRD::_version_set(Version *in_version_arg, const HashMap<String, String> &in_code_arg, const Vector<String> &in_custom_defines) {
	in_version_arg->code_sections.clear();
	for (const KeyValue<String, String> &E : in_code_arg) {
		in_version_arg->code_sections[StringName(E.key.to_upper())] = E.value.utf8();
	}

	in_version_arg->custom_defines.clear();
	for (const String &custom_define : in_custom_defines) {
		in_version_arg->custom_defines.push_back(custom_define.utf8());
	}

	in_version_arg->dirty = true;
	if (in_version_arg->initialize_needed) {
		_initialize_version(in_version_arg);
		for (int i = 0; i < group_enabled.size(); i++) {
			if (!group_enabled[i]) {
				_allocate_placeholders(in_version_arg, i);
				continue;
			}
			_compile_version_start(in_version_arg, i);
		}
		in_version_arg->initialize_needed = false;
	}
}

void ShaderRD::version_set_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_vertex_globals, const String &in_fragment_globals, const Vector<String> &in_custom_defines) {
	RETURN_IF(pipeline_type != RenderingDevice::PIPELINE_TYPE_RASTERIZATION);

	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_IF_NULL(version);

	MutexLock lock(*version->mutex);

	_compile_ensure_finished(version);

	version->vertex_globals = in_vertex_globals.utf8();
	version->fragment_globals = in_fragment_globals.utf8();
	version->uniforms = in_uniforms.utf8();

	_version_set(version, in_code_arg, in_custom_defines);
}

void ShaderRD::version_set_compute_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_compute_globals, const Vector<String> &in_custom_defines) {
	RETURN_IF(pipeline_type != RenderingDevice::PIPELINE_TYPE_COMPUTE);

	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_IF_NULL(version);

	MutexLock lock(*version->mutex);

	_compile_ensure_finished(version);

	version->compute_globals = in_compute_globals.utf8();
	version->uniforms = in_uniforms.utf8();

	_version_set(version, in_code_arg, in_custom_defines);
}

void ShaderRD::version_set_raytracing_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_raygen_globals, const String &in_any_hit_globals, const String &in_closest_hit_globals, const String &in_miss_globals, const String &in_intersection_globals, const Vector<String> &in_custom_defines) {
	RETURN_IF(pipeline_type != RenderingDevice::PIPELINE_TYPE_RAYTRACING);

	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_IF_NULL(version);

	version->raygen_globals = in_raygen_globals.utf8();
	version->any_hit_globals = in_any_hit_globals.utf8();
	version->closest_hit_globals = in_closest_hit_globals.utf8();
	version->miss_globals = in_miss_globals.utf8();
	version->intersection_globals = in_intersection_globals.utf8();
	version->uniforms = in_uniforms.utf8();

	_version_set(version, in_code_arg, in_custom_defines);
}

bool ShaderRD::version_is_valid(RID in_version_arg) {
	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_VALUE_IF_NULL(version, false);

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

	_compile_ensure_finished(version);

	return version->valid;
}

bool ShaderRD::version_free(RID in_version_arg) {
	if (version_owner.owns(in_version_arg)) {
		{
			MutexLock lock(versions_mutex);
			version_mutexes.erase(in_version_arg);
		}

		Version *version = version_owner.get_or_null(in_version_arg);
		if (version->embedded) {
			MutexLock lock(shader_versions_embedded_set_mutex);
			shader_versions_embedded_set.erase({ this, in_version_arg });
		}

		version->mutex->lock();
		_clear_version(version);
		version_owner.free(in_version_arg);
		version->mutex->unlock();
		heap_delete(version->mutex);
	} else {
		return false;
	}

	return true;
}

void ShaderRD::set_variant_enabled(int in_variant, bool in_enabled) {
	RETURN_IF(version_owner.get_rid_count() > 0); //versions exist
	RETURN_IF_BAD_INDEX(in_variant, variants_enabled.size());
	variants_enabled.write[in_variant] = in_enabled;
}

bool ShaderRD::is_variant_enabled(int in_variant) const {
	RETURN_VALUE_IF_BAD_INDEX(in_variant, variants_enabled.size(), false);
	return variants_enabled[in_variant];
}

int64_t ShaderRD::get_variant_count() const {
	return variants_enabled.size();
}

int ShaderRD::get_variant_to_group(int in_variant) const {
	return variant_to_group[in_variant];
}

void ShaderRD::enable_group(int in_group_arg) {
	RETURN_IF_BAD_INDEX(in_group_arg, group_enabled.size());

	if (group_enabled[in_group_arg]) {
		// Group already enabled, do nothing.
		return;
	}

	group_enabled.write[in_group_arg] = true;

	// Compile all versions again to include the new group.
	for (const RID &version_rid : version_owner.get_owned_list()) {
		Version *version = version_owner.get_or_null(version_rid);
		version->mutex->lock();
		_compile_version_start(version, in_group_arg);
		version->mutex->unlock();
	}
}

bool ShaderRD::is_group_enabled(int in_group_arg) const {
	return group_enabled[in_group_arg];
}

int64_t ShaderRD::get_group_count() const {
	return group_enabled.size();
}

const LocalVector<int> &ShaderRD::get_group_to_variants(int in_group_arg) const {
	return group_to_variant_map[in_group_arg];
}

const String &ShaderRD::get_name() const {
	return name;
}

const Vector<uint64_t> &ShaderRD::get_dynamic_buffers() const {
	return dynamic_buffers;
}

bool ShaderRD::shader_cache_cleanup_on_start = false;

ShaderRD::ShaderRD() {
	// Do not feel forced to use this, in most cases it makes little to no difference.
	bool use_32_threads = false;
	if (RenderingDevice::get_singleton()->get_device_vendor_name() == "NVIDIA") {
		use_32_threads = true;
	}
	String base_compute_define_text;
	if (use_32_threads) {
		base_compute_define_text = "\n#define NATIVE_LOCAL_GROUP_SIZE 32\n#define NATIVE_LOCAL_SIZE_2D_X 8\n#define NATIVE_LOCAL_SIZE_2D_Y 4\n";
	} else {
		base_compute_define_text = "\n#define NATIVE_LOCAL_GROUP_SIZE 64\n#define NATIVE_LOCAL_SIZE_2D_X 8\n#define NATIVE_LOCAL_SIZE_2D_Y 8\n";
	}

	base_compute_defines = base_compute_define_text.ascii();
}

void ShaderRD::initialize(const Vector<String> &in_variant_defines, const String &in_general_defines, const Vector<RenderingDevice::PipelineImmutableSampler> &in_immutable_samplers, const Vector<uint64_t> &in_dynamic_buffers) {
	RETURN_IF(variant_defines.size());
	RETURN_IF(in_variant_defines.is_empty());

	general_defines = in_general_defines.utf8();
	immutable_samplers = in_immutable_samplers;
	dynamic_buffers = in_dynamic_buffers;

	// When initialized this way, there is just one group and its always enabled.
	group_to_variant_map.insert(0, LocalVector<int>{});
	group_enabled.push_back(true);

	for (int i = 0; i < in_variant_defines.size(); i++) {
		variant_defines.push_back(VariantDefine(0, in_variant_defines[i], true));
		variants_enabled.push_back(true);
		variant_to_group.push_back(0);
		group_to_variant_map[0].push_back(i);
	}

	if (!shader_cache_user_dir.is_empty() || !shader_cache_res_dir.is_empty()) {
		group_sha256.resize(1);
		_initialize_cache();
	}
}

void ShaderRD::_initialize_cache() {
	shader_cache_user_dir_valid = !shader_cache_user_dir.is_empty();
	shader_cache_res_dir_valid = !shader_cache_res_dir.is_empty();
	if (!shader_cache_user_dir_valid) {
		return;
	}

	for (const KeyValue<int, LocalVector<int>> &E : group_to_variant_map) {
		StringBuilder hash_build;

		hash_build.append("[base_hash]");
		hash_build.append(base_sha256);
		hash_build.append("[general_defines]");
		hash_build.append(general_defines.get_data());
		hash_build.append("[group_id]");
		hash_build.append(itos(E.key));
		for (uint32_t i = 0; i < E.value.size(); i++) {
			hash_build.append("[variant_defines:" + itos(E.value[i]) + "]");
			hash_build.append(variant_defines[E.value[i]].text.get_data());
		}

		for (const uint64_t dyn_buffer : dynamic_buffers) {
			hash_build.append("[dynamic_buffer]");
			hash_build.append(uitos(dyn_buffer));
		}

		group_sha256[E.key] = hash_build.as_string().sha256_text();

		if (!shader_cache_user_dir.is_empty()) {
			// Validate if it's possible to write to all the directories required by in the user directory.
			Ref<DirAccess> d = DirAccess::open(shader_cache_user_dir);
			if (d.is_null()) {
				shader_cache_user_dir_valid = false;
				RETURN_AFTER_ERROR_MSG(vformat("Unable to open shader cache directory at %s.", shader_cache_user_dir));
			}

			if (d->change_dir(name) != OK) {
				Error err = d->make_dir(name);
				if (err != OK) {
					shader_cache_user_dir_valid = false;
					RETURN_AFTER_ERROR_MSG(vformat("Unable to create shader cache directory %s at %s.", name, shader_cache_user_dir));
				}

				d->change_dir(name);
			}

			if (d->change_dir(group_sha256[E.key]) != OK) {
				Error err = d->make_dir(group_sha256[E.key]);
				if (err != OK) {
					shader_cache_user_dir_valid = false;
					RETURN_AFTER_ERROR_MSG(vformat("Unable to create shader cache directory %s/%s at %s.", name, group_sha256[E.key], shader_cache_user_dir));
				}
			}
		}

		print_verbose("Shader '" + name + "' (group " + itos(E.key) + ") SHA256: " + group_sha256[E.key]);
	}
}

// Same as above, but allows specifying shader compilation groups.
void ShaderRD::initialize(const Vector<VariantDefine> &in_variant_defines, const String &in_general_defines, const Vector<RenderingDevice::PipelineImmutableSampler> &in_immutable_samplers, const Vector<uint64_t> &in_dynamic_buffers) {
	RETURN_IF(variant_defines.size());
	RETURN_IF(in_variant_defines.is_empty());

	general_defines = in_general_defines.utf8();
	immutable_samplers = in_immutable_samplers;
	dynamic_buffers = in_dynamic_buffers;

	int max_group_id = 0;

	for (int i = 0; i < in_variant_defines.size(); i++) {
		// Fill variant array.
		variant_defines.push_back(in_variant_defines[i]);
		variants_enabled.push_back(true);
		variant_to_group.push_back(in_variant_defines[i].group);

		// Map variant array index to group id, so we can iterate over groups later.
		if (!group_to_variant_map.has(in_variant_defines[i].group)) {
			group_to_variant_map.insert(in_variant_defines[i].group, LocalVector<int>{});
		}
		group_to_variant_map[in_variant_defines[i].group].push_back(i);

		// Track max size.
		if (in_variant_defines[i].group > max_group_id) {
			max_group_id = in_variant_defines[i].group;
		}
	}

	// Set all to groups to false, then enable those that should be default.
	group_enabled.resize_initialized(max_group_id + 1);
	bool *enabled_ptr = group_enabled.ptrw();
	for (int i = 0; i < in_variant_defines.size(); i++) {
		if (in_variant_defines[i].default_enabled) {
			enabled_ptr[in_variant_defines[i].group] = true;
		}
	}

	if (!shader_cache_user_dir.is_empty()) {
		group_sha256.resize(max_group_id + 1);
		_initialize_cache();
	}
}

void ShaderRD::shaders_embedded_set_lock() {
	shader_versions_embedded_set_mutex.lock();
}

const ShaderRD::ShaderVersionPairSet &ShaderRD::shaders_embedded_set_get() {
	return shader_versions_embedded_set;
}

void ShaderRD::shaders_embedded_set_unlock() {
	shader_versions_embedded_set_mutex.unlock();
}

void ShaderRD::set_shader_cache_user_dir(const String &in_dir_arg) {
	shader_cache_user_dir = in_dir_arg;
}

const String &ShaderRD::get_shader_cache_user_dir() {
	return shader_cache_user_dir;
}

void ShaderRD::set_shader_cache_res_dir(const String &in_dir_arg) {
	shader_cache_res_dir = in_dir_arg;
}

const String &ShaderRD::get_shader_cache_res_dir() {
	return shader_cache_res_dir;
}

void ShaderRD::set_shader_cache_save_compressed(bool in_enable) {
	shader_cache_save_compressed = in_enable;
}

void ShaderRD::set_shader_cache_save_compressed_zstd(bool in_enable) {
	shader_cache_save_compressed_zstd = in_enable;
}

void ShaderRD::set_shader_cache_save_debug(bool in_enable) {
	shader_cache_save_debug = in_enable;
}

Vector<RenderingDevice::ShaderStageSPIRVData> ShaderRD::compile_stages(const Vector<String> &in_stage_sources, const Vector<uint64_t> &in_dynamic_buffers) {
	RenderingDevice::ShaderStageSPIRVData stage;
	Vector<RenderingDevice::ShaderStageSPIRVData> stages;
	String error;
	RenderingDevice::ShaderStage compilation_failed_stage = RenderingDevice::SHADER_STAGE_MAX;
	bool compilation_failed = false;
	for (int64_t i = 0; i < in_stage_sources.size() && !compilation_failed; i++) {
		if (in_stage_sources[i].is_empty()) {
			continue;
		}

		stage.spirv = RenderingDevice::get_singleton()->shader_compile_spirv_from_source(RenderingDevice::ShaderStage(i), in_stage_sources[i], RenderingDevice::SHADER_LANGUAGE_GLSL, &error);
		stage.dynamic_buffers = in_dynamic_buffers;
		stage.shader_stage = RenderingDevice::ShaderStage(i);
		if (!stage.spirv.is_empty()) {
			stages.push_back(stage);

		} else {
			compilation_failed_stage = RenderingDevice::ShaderStage(i);
			compilation_failed = true;
		}
	}

	if (compilation_failed) {
		PRINT_ERROR("Error compiling " + String(compilation_failed_stage == RenderingDevice::SHADER_STAGE_COMPUTE ? "Compute " : (compilation_failed_stage == RenderingDevice::SHADER_STAGE_VERTEX ? "Vertex" : "Fragment")) + " shader.");
		PRINT_ERROR(error);

#ifdef DEBUG_ENABLED
		PRINT_ERROR("code:\n" + in_stage_sources[compilation_failed_stage].get_with_code_lines());
#endif

		return Vector<RenderingDevice::ShaderStageSPIRVData>();
	} else {
		return stages;
	}
}

PackedByteArray ShaderRD::save_shader_cache_bytes(const LocalVector<int> &in_variants, const Vector<Vector<uint8_t>> &in_variant_data) {
	uint32_t variant_count = in_variants.size();
	PackedByteArray bytes;
	int64_t total_size = 0;
	total_size += 4 + sizeof(uint32_t) * 2;
	for (uint32_t i = 0; i < variant_count; i++) {
		total_size += sizeof(uint32_t) + in_variant_data[in_variants[i]].size();
	}

	bytes.resize(total_size);

	uint8_t *bytes_ptr = bytes.ptrw();
	memcpy(bytes_ptr, shader_file_header, 4);
	bytes_ptr += 4;

	*(uint32_t *)(bytes_ptr) = cache_file_version;
	bytes_ptr += sizeof(uint32_t);

	*(uint32_t *)(bytes_ptr) = variant_count;
	bytes_ptr += sizeof(uint32_t);

	for (uint32_t i = 0; i < variant_count; i++) {
		int variant_id = in_variants[i];
		*(uint32_t *)(bytes_ptr) = uint32_t(in_variant_data[variant_id].size());
		bytes_ptr += sizeof(uint32_t);

		memcpy(bytes_ptr, in_variant_data[variant_id].ptr(), in_variant_data[variant_id].size());
		bytes_ptr += in_variant_data[variant_id].size();
	}

	ASSERT_IN_DEV_BUILD((bytes.ptrw() + bytes.size()) == bytes_ptr);
	return bytes;
}

String ShaderRD::shader_cache_user_dir;
String ShaderRD::shader_cache_res_dir;
bool ShaderRD::shader_cache_save_compressed = true;
bool ShaderRD::shader_cache_save_compressed_zstd = true;
bool ShaderRD::shader_cache_save_debug = true;

ShaderRD::~ShaderRD() {
	LocalVector<RID> remaining = version_owner.get_owned_list();
	if (remaining.size()) {
		PRINT_ERROR(itos(remaining.size()) + " shaders of type " + name + " were never freed");
		for (const RID &version_rid : remaining) {
			version_free(version_rid);
		}
	}
}
