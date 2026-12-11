/**************************************************************************/
/*  shader_opengl.h                                                        */

#pragma once

#ifdef GLES3_ENABLED

#include "core/containers/a_hash_map.h"
#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "systems/rendering/rendering_system_types.h"

#include <platform_gl.h>

class StringBuilder;

class ShaderGLES3 {
public:
	struct TextureUniformData {
		StringName name;
		int array_size;
	};

protected:
	struct TexUnitPair {
		const char *name;
		int index;
	};

	struct UBOPair {
		const char *name;
		int index;
	};

	struct Specialization {
		const char *name;
		bool default_value = false;
	};

	struct Feedback {
		const char *name;
		uint64_t specialization;
	};

private:
	//versions
	CharString general_defines;

	// A version is a high-level construct which is a combination of built-in and user-defined shader code, Each user-created Shader makes one version
	// Variants use #ifdefs to toggle behavior on and off to change behavior of the shader
	// All variants are compiled each time a new version is created
	// Specializations use #ifdefs to toggle behavior on and off for performance, on supporting hardware, they will compile a version with everything enabled, and then compile more copies to improve performance
	// Use specializations to enable and disabled advanced features, use variants to toggle behavior when different data may be used (e.g. using a samplerArray vs a sampler, or doing a depth prepass vs a color pass)
	struct Version {
		LocalVector<TextureUniformData> texture_uniforms;
		CharString uniforms;
		CharString vertex_globals;
		CharString fragment_globals;
		HashMap<StringName, CharString> code_sections;
		Vector<CharString> custom_defines;

		struct UniformValue {
			uint32_t words[4] = {};
			uint32_t size = 0; // In bytes. Zero until the first write.
		};

		struct Specialization {
			GLuint id;
			GLuint vert_id;
			GLuint frag_id;
			LocalVector<GLint> uniform_location;
			// A program keeps its uniforms between draws, so a write of the same value can be dropped.
			LocalVector<UniformValue> uniform_value;
			// Values over 16 bytes, such as matrices, are kept here. Their UniformValue holds the offset in words.
			LocalVector<uint32_t> wide_value;
			LocalVector<GLint> texture_uniform_locations;
			bool build_queued = false;
			bool ok = false;
			Specialization() {
				id = 0;
				vert_id = 0;
				frag_id = 0;
			}
		};

		LocalVector<AHashMap<uint64_t, Specialization>> variants;
		// Programs sent to the compiler before any draw asked for them. Empty once they move into variants.
		LocalVector<Specialization> warming;
	};

	void _get_uniform_locations(Version::Specialization &spec, Version *in_version_arg);
	void _compile_specialization(Version::Specialization &spec, uint32_t in_variant, Version *in_version_arg, uint64_t in_specialization);

	void _clear_version(Version *in_version_arg);
	void _initialize_version(Version *in_version_arg);
	void _issue_version(Version *in_version_arg);
	void _finish_version(Version *in_version_arg);
	[[nodiscard]] bool _is_version_compiled(const Version *in_version_arg) const;
	[[nodiscard]] bool _can_warm() const;

	RID_Owner<Version, true> version_owner;

	struct StageTemplate {
		struct Chunk {
			enum Type {
				TYPE_MATERIAL_UNIFORMS,
				TYPE_VERTEX_GLOBALS,
				TYPE_FRAGMENT_GLOBALS,
				TYPE_CODE,
				TYPE_TEXT
			};

			Type type;
			StringName code;
			CharString text;
		};
		LocalVector<Chunk> chunks;
	};

	String name;

	String base_sha256;

	static String shader_cache_dir;
	static bool shader_cache_cleanup_on_start;
	static bool shader_cache_save_compressed;
	static bool shader_cache_save_compressed_zstd;
	static bool shader_cache_save_debug;
	bool shader_cache_dir_valid = false;

	GLint max_image_units = 0;

	enum StageType {
		STAGE_TYPE_VERTEX,
		STAGE_TYPE_FRAGMENT,
		STAGE_TYPE_MAX,
	};

	StageTemplate stage_templates[STAGE_TYPE_MAX];

	struct SpecializationKey {
		uint32_t variant;
		uint64_t specialization;
	};

	String _get_stage_source(const SpecializationKey &in_key, Version *in_version_arg, StageType in_stage);
	GLuint _issue_stage(const SpecializationKey &in_key, Version *in_version_arg, StageType in_stage);
	void _issue_specialization(Version::Specialization &spec, const SpecializationKey &in_key, Version *in_version_arg);
	void _finish_specialization(Version::Specialization &spec, const SpecializationKey &in_key, Version *in_version_arg);
	void _discard_specialization(Version::Specialization &spec, const String &in_error_arg, const String &in_code_arg);

	void _build_variant_code(StringBuilder &in_builder, uint32_t in_variant, const Version *in_version_arg, StageType in_stage_type, uint64_t in_specialization);

	void _add_stage(const char *in_code_arg, StageType in_stage_type);

	String _version_get_sha1(Version *in_version_arg) const;
	bool _load_from_cache(Version *in_version_arg);
	void _save_to_cache(Version *in_version_arg);

	const char **uniform_names = nullptr;
	int uniform_count = 0;
	const UBOPair *ubo_pairs = nullptr;
	int ubo_count = 0;
	const Feedback *feedbacks;
	int feedback_count = 0;
	const TexUnitPair *texunit_pairs = nullptr;
	int texunit_pair_count = 0;
	int specialization_count = 0;
	const Specialization *specializations = nullptr;
	uint64_t specialization_default_mask = 0;
	const char **variant_defines = nullptr;
	int variant_count = 0;

	int base_texture_index = 0;
	Version::Specialization *current_shader = nullptr;

protected:
	ShaderGLES3();
	// Decompresses the shader code embedded in the headers generated by `opengl_shader_builders.py`.
	static CharString _decompress_code(const uint8_t *in_compressed, int in_compressed_size, int in_size_arg);
	void _setup(const char *in_vertex_code, const char *in_fragment_code, const char *in_name_arg, int in_uniform_count, const char **in_uniform_names, int in_ubo_count, const UBOPair *in_ubos, int in_feedback_count, const Feedback *in_feedback, int in_texture_count, const TexUnitPair *in_tex_units, int in_specialization_count, const Specialization *in_specializations, int in_variant_count, const char **in_variants);

	_FORCE_INLINE_ bool _version_bind_shader(RID in_version_arg, int in_variant, uint64_t in_specialization) {
		RETURN_VALUE_IF_BAD_INDEX(in_variant, variant_count, false);

		Version *version = version_owner.get_or_null(in_version_arg);
		RETURN_VALUE_IF_NULL(version, false);

		if (version->variants.is_empty()) {
			_initialize_version(version); //may lack initialization
		}

		Version::Specialization *spec = version->variants[in_variant].getptr(in_specialization);
		if (!spec) {
			if (false) {
				// Queue load this specialization and use defaults in the meantime (TODO)

				spec = version->variants[in_variant].getptr(specialization_default_mask);
			} else {
				// Compile on the spot
				Version::Specialization s;
				_compile_specialization(s, in_variant, version, in_specialization);
				version->variants[in_variant].insert(in_specialization, s);
				spec = version->variants[in_variant].getptr(in_specialization);
				if (shader_cache_dir_valid) {
					_save_to_cache(version);
				}
			}
		} else if (spec->build_queued) {
			// Sent to the compiler by version_issue, so only the wait is left.
			spec->build_queued = false;
			_finish_specialization(*spec, { (uint32_t)in_variant, in_specialization }, version);
		}

		if (!spec || !spec->ok) {
			PRINT_WARNING_ONCE("shader failed to compile, unable to bind shader.");
			return false;
		}

		glUseProgram(spec->id);
		current_shader = spec;
		return true;
	}

	_FORCE_INLINE_ Version::Specialization *_version_get_specialization(RID in_version_arg, int in_variant, uint64_t in_specialization) {
		Version *version = version_owner.get_or_null(in_version_arg);
		RETURN_VALUE_IF_NULL(version, nullptr);
		RETURN_VALUE_IF_BAD_INDEX(in_variant, int(version->variants.size()), nullptr);
		return version->variants[in_variant].getptr(in_specialization);
	}

	_FORCE_INLINE_ int _version_get_uniform(int in_which, RID in_version_arg, int in_variant, uint64_t in_specialization) {
		RETURN_VALUE_IF_BAD_INDEX(in_which, uniform_count, -1);
		Version::Specialization *spec = _version_get_specialization(in_version_arg, in_variant, in_specialization);
		RETURN_VALUE_IF_NULL(spec, -1);
		RETURN_VALUE_IF_BAD_INDEX(in_which, int(spec->uniform_location.size()), -1);
		return spec->uniform_location[in_which];
	}

	// Records the value and returns the location to write, or -1 when there is nothing to write.
	_FORCE_INLINE_ int _version_begin_uniform_write(int in_which, RID in_version_arg, int in_variant, uint64_t in_specialization, const void *in_data_arg, uint32_t in_size_arg) {
		RETURN_VALUE_IF_BAD_INDEX(in_which, uniform_count, -1);
		Version::Specialization *spec = _version_get_specialization(in_version_arg, in_variant, in_specialization);
		RETURN_VALUE_IF_NULL(spec, -1);
		RETURN_VALUE_IF_BAD_INDEX(in_which, int(spec->uniform_location.size()), -1);
		GLint location = spec->uniform_location[in_which];
		if (location < 0) {
			return -1;
		}
		Version::UniformValue &held = spec->uniform_value[in_which];
		uint32_t *words = held.words;
		if (in_size_arg > sizeof(held.words)) {
			if (held.size != in_size_arg) {
				held.words[0] = spec->wide_value.size();
				held.size = 0;
				spec->wide_value.resize(spec->wide_value.size() + in_size_arg / sizeof(uint32_t));
			}
			words = spec->wide_value.ptr() + held.words[0];
		}
		if (held.size == in_size_arg && memcmp(words, in_data_arg, in_size_arg) == 0) {
			return -1;
		}
		memcpy(words, in_data_arg, in_size_arg);
		held.size = in_size_arg;
		return location;
	}

	virtual void _init() = 0;

	// Versions that no draw has needed yet, oldest first.
	List<RID> warm_queue;
	RID warm_current;

public:
	// Sends one queued version to the compiler per call and builds it once the browser has finished, so no
	// draw has to wait. Does nothing where the platform cannot report that a compile has finished.
	void warm_step();

	// True when a draw that asks for this specialization would have to build it first.
	[[nodiscard]] bool version_needs_compile(RID in_version_arg, int in_variant, uint64_t in_specialization);

	// Sends a specialization to the compiler without waiting for it. The first draw that binds it waits.
	void version_issue(RID in_version_arg, int in_variant, uint64_t in_specialization);

	RID version_create();

	void version_set_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_vertex_globals, const String &in_fragment_globals, const Vector<String> &in_custom_defines, const LocalVector<ShaderGLES3::TextureUniformData> &in_texture_uniforms, bool in_initialize = false);

	bool version_is_valid(RID in_version_arg);

	bool version_free(RID in_version_arg);

	static void set_shader_cache_dir(const String &in_dir_arg);
	static void set_shader_cache_save_compressed(bool in_enable);
	static void set_shader_cache_save_compressed_zstd(bool in_enable);
	static void set_shader_cache_save_debug(bool in_enable);

	RenderingSystemTypes::ShaderNativeSourceCode version_get_native_source_code(RID in_version_arg);

	void initialize(const String &in_general_defines = "", int in_base_texture_index = 0);
	virtual ~ShaderGLES3();
};

#endif // GLES3_ENABLED
