/**************************************************************************/
/*  shader_opengl.cpp                                                      */

#include "shader_opengl.h"

#ifdef GLES3_ENABLED

#include "backends/opengl/rasterizer_util_opengl.h"
#include "backends/opengl/storage/config.h"
#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/string/string_builder.h"

#ifndef WEB_ENABLED
#include "core/io/file_access.h"
#endif

static String _mkid(const String &in_id_arg) {
	String id = "m_" + in_id_arg.replace("__", "_dus_");
	return id.replace("__", "_dus_"); //doubleunderscore is reserved in glsl
}

void ShaderGLES3::_add_stage(const char *in_code_arg, StageType in_stage_type) {
	Vector<String> lines = String::utf8(in_code_arg).split("\n");

	String text;

	for (int i = 0; i < lines.size(); i++) {
		const String &l = lines[i];
		bool push_chunk = false;

		StageTemplate::Chunk chunk;

		if (l.begins_with("#GLOBALS")) {
			switch (in_stage_type) {
				case STAGE_TYPE_VERTEX:
					chunk.type = StageTemplate::Chunk::TYPE_VERTEX_GLOBALS;
					break;
				case STAGE_TYPE_FRAGMENT:
					chunk.type = StageTemplate::Chunk::TYPE_FRAGMENT_GLOBALS;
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
		} else {
			text += l + "\n";
		}

		if (push_chunk) {
			if (text != String()) {
				StageTemplate::Chunk text_chunk;
				text_chunk.type = StageTemplate::Chunk::TYPE_TEXT;
				text_chunk.text = text.utf8();
				stage_templates[in_stage_type].chunks.push_back(text_chunk);
				text = String();
			}
			stage_templates[in_stage_type].chunks.push_back(chunk);
		}

		if (text != String()) {
			StageTemplate::Chunk text_chunk;
			text_chunk.type = StageTemplate::Chunk::TYPE_TEXT;
			text_chunk.text = text.utf8();
			stage_templates[in_stage_type].chunks.push_back(text_chunk);
			text = String();
		}
	}
}

CharString ShaderGLES3::_decompress_code(const uint8_t *in_compressed, int in_compressed_size, int in_size_arg) {
	CharString code;
	code.resize_uninitialized(in_size_arg);
	const int64_t ret = Compression::decompress((uint8_t *)code.ptrw(), in_size_arg, in_compressed, in_compressed_size, Compression::MODE_DEFLATE);
	RETURN_VALUE_IF_MSG(ret != in_size_arg, CharString(), "Embedded shader code is corrupt.");
	return code;
}

void ShaderGLES3::_setup(const char *in_vertex_code, const char *in_fragment_code, const char *in_name_arg, int in_uniform_count, const char **in_uniform_names, int in_ubo_count, const UBOPair *in_ubos, int in_feedback_count, const Feedback *in_feedback, int in_texture_count, const TexUnitPair *in_tex_units, int in_specialization_count, const Specialization *in_specializations, int in_variant_count, const char **in_variants) {
	name = in_name_arg;

	if (in_vertex_code) {
		_add_stage(in_vertex_code, STAGE_TYPE_VERTEX);
	}
	if (in_fragment_code) {
		_add_stage(in_fragment_code, STAGE_TYPE_FRAGMENT);
	}

	uniform_names = in_uniform_names;
	uniform_count = in_uniform_count;
	ubo_pairs = in_ubos;
	ubo_count = in_ubo_count;
	texunit_pairs = in_tex_units;
	texunit_pair_count = in_texture_count;
	specializations = in_specializations;
	specialization_count = in_specialization_count;
	specialization_default_mask = 0;
	for (int i = 0; i < specialization_count; i++) {
		if (specializations[i].default_value) {
			specialization_default_mask |= (uint64_t(1) << uint64_t(i));
		}
	}
	variant_defines = in_variants;
	variant_count = in_variant_count;
	feedbacks = in_feedback;
	feedback_count = in_feedback_count;

	StringBuilder tohash;
	tohash.append("[Vertex]");
	tohash.append(in_vertex_code ? String::utf8(in_vertex_code) : "");
	tohash.append("[Fragment]");
	tohash.append(in_fragment_code ? String::utf8(in_fragment_code) : "");

	tohash.append("[gl_implementation]");
	const String &vendor = String::utf8((const char *)glGetString(GL_VENDOR));
	tohash.append(vendor.is_empty() ? "unknown" : vendor);
	const String &renderer = String::utf8((const char *)glGetString(GL_RENDERER));
	tohash.append(renderer.is_empty() ? "unknown" : renderer);
	const String &version = String::utf8((const char *)glGetString(GL_VERSION));
	tohash.append(version.is_empty() ? "unknown" : version);

	base_sha256 = tohash.as_string().sha256_text();
}

RID ShaderGLES3::version_create() {
	//initialize() was never called
	RETURN_VALUE_IF(variant_count == 0, RID());

	Version version;
	return version_owner.make_rid(version);
}

void ShaderGLES3::_build_variant_code(StringBuilder &builder, uint32_t in_variant, const Version *in_version_arg, StageType in_stage_type, uint64_t in_specialization) {
	if (RasterizerUtilGLES3::is_gles_over_gl()) {
		builder.append("#version 330\n");
		builder.append("#define USE_GLES_OVER_GL\n");
	} else {
		builder.append("#version 300 es\n");
	}

	if (GLES3::Config::get_singleton()->polyfill_half2float) {
		builder.append("#define USE_HALF2FLOAT\n");
	}

	for (int i = 0; i < specialization_count; i++) {
		if (in_specialization & (uint64_t(1) << uint64_t(i))) {
			builder.append("#define " + String(specializations[i].name) + "\n");
		}
	}
	if (in_version_arg->uniforms.size()) {
		builder.append("#define MATERIAL_UNIFORMS_USED\n");
	}
	for (const KeyValue<StringName, CharString> &E : in_version_arg->code_sections) {
		builder.append(String("#define ") + String(E.key) + "_CODE_USED\n");
	}

	builder.append("\n"); //make sure defines begin at newline
	builder.append(general_defines.get_data());
	builder.append(variant_defines[in_variant]);
	builder.append("\n");
	for (int j = 0; j < in_version_arg->custom_defines.size(); j++) {
		builder.append(in_version_arg->custom_defines[j].get_data());
	}
	builder.append("\n"); //make sure defines begin at newline

	// Optional support for external textures.
	if (GLES3::Config::get_singleton()->external_texture_supported) {
		builder.append("#extension GL_OES_EGL_image_external : enable\n");
		builder.append("#extension GL_OES_EGL_image_external_essl3 : enable\n");
	} else {
		builder.append("#define samplerExternalOES sampler2D\n");
	}

	// Insert multiview extension loading, because it needs to appear before
	// any non-preprocessor code (like the "precision highp..." lines below).
	builder.append("#ifdef USE_MULTIVIEW\n");
	if (GLES3::Config::get_singleton()->multiview_supported) {
		builder.append("#if defined(GL_OVR_multiview2)\n");
		builder.append("#extension GL_OVR_multiview2 : require\n");
		builder.append("#elif defined(GL_OVR_multiview)\n");
		builder.append("#extension GL_OVR_multiview : require\n");
		builder.append("#endif\n");
		if (in_stage_type == StageType::STAGE_TYPE_VERTEX) {
			builder.append("layout(num_views=2) in;\n");
		}
		builder.append("#define ViewIndex gl_ViewID_OVR\n");
	} else {
		builder.append("#define EMULATE_MULTIVIEW\n");
	}
	builder.append("#define MAX_VIEWS 2\n");
	builder.append("#else\n");
	builder.append("#define ViewIndex uint(0)\n");
	builder.append("#define MAX_VIEWS 1\n");
	builder.append("#endif\n");

	// Default to highp precision unless specified otherwise.
	builder.append("precision highp float;\n");
	builder.append("precision highp int;\n");
	if (!RasterizerUtilGLES3::is_gles_over_gl()) {
		builder.append("precision highp sampler2D;\n");
		builder.append("precision highp samplerCube;\n");
		builder.append("precision highp sampler2DArray;\n");
		builder.append("precision highp sampler3D;\n");
	}

	const StageTemplate &stage_template = stage_templates[in_stage_type];
	for (uint32_t i = 0; i < stage_template.chunks.size(); i++) {
		const StageTemplate::Chunk &chunk = stage_template.chunks[i];
		switch (chunk.type) {
			case StageTemplate::Chunk::TYPE_MATERIAL_UNIFORMS: {
				builder.append(String::utf8(in_version_arg->uniforms.get_data())); //uniforms (same for vertex and fragment)
			} break;
			case StageTemplate::Chunk::TYPE_VERTEX_GLOBALS: {
				builder.append(String::utf8(in_version_arg->vertex_globals.get_data())); // vertex globals
			} break;
			case StageTemplate::Chunk::TYPE_FRAGMENT_GLOBALS: {
				builder.append(String::utf8(in_version_arg->fragment_globals.get_data())); // fragment globals
			} break;
			case StageTemplate::Chunk::TYPE_CODE: {
				if (in_version_arg->code_sections.has(chunk.code)) {
					builder.append(String::utf8(in_version_arg->code_sections[chunk.code].get_data()));
				}
			} break;
			case StageTemplate::Chunk::TYPE_TEXT: {
				builder.append(String::utf8(chunk.text.get_data()));
			} break;
		}
	}
}

static void _display_error_with_code(const String &in_error_arg, const String &in_code_arg) {
	int line = 1;
	Vector<String> lines = in_code_arg.split("\n");

	for (int j = 0; j < lines.size(); j++) {
		print_line(itos(line) + ": " + lines[j]);
		line++;
	}

	PRINT_ERROR(in_error_arg);
}

void ShaderGLES3::_get_uniform_locations(Version::Specialization &spec, Version *in_version_arg) {
	glUseProgram(spec.id);

	spec.uniform_location.resize(uniform_count);
	spec.uniform_value.resize(uniform_count);
	for (int i = 0; i < uniform_count; i++) {
		spec.uniform_location[i] = glGetUniformLocation(spec.id, uniform_names[i]);
	}

	for (int i = 0; i < texunit_pair_count; i++) {
		GLint loc = glGetUniformLocation(spec.id, texunit_pairs[i].name);
		if (loc >= 0) {
			if (texunit_pairs[i].index < 0) {
				glUniform1i(loc, max_image_units + texunit_pairs[i].index);
			} else {
				glUniform1i(loc, texunit_pairs[i].index);
			}
		}
	}

	for (int i = 0; i < ubo_count; i++) {
		GLint loc = glGetUniformBlockIndex(spec.id, ubo_pairs[i].name);
		if (loc >= 0) {
			glUniformBlockBinding(spec.id, loc, ubo_pairs[i].index);
		}
	}
	// textures
	int texture_index = 0;
	for (uint32_t i = 0; i < in_version_arg->texture_uniforms.size(); i++) {
		String native_uniform_name = _mkid(in_version_arg->texture_uniforms[i].name);
		GLint location = glGetUniformLocation(spec.id, (native_uniform_name).ascii().get_data());
		Vector<int32_t> texture_uniform_bindings;
		int texture_count = in_version_arg->texture_uniforms[i].array_size;
		for (int j = 0; j < texture_count; j++) {
			texture_uniform_bindings.append(texture_index + base_texture_index);
			texture_index++;
		}
		glUniform1iv(location, texture_uniform_bindings.size(), texture_uniform_bindings.ptr());
	}

	glUseProgram(0);
}

String ShaderGLES3::_get_stage_source(const SpecializationKey &in_key, Version *in_version_arg, StageType in_stage) {
	StringBuilder builder;
	_build_variant_code(builder, in_key.variant, in_version_arg, in_stage, in_key.specialization);
	return builder.as_string();
}

GLuint ShaderGLES3::_issue_stage(const SpecializationKey &in_key, Version *in_version_arg, StageType in_stage) {
	const GLuint id = glCreateShader(in_stage == STAGE_TYPE_VERTEX ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
	CharString cs = _get_stage_source(in_key, in_version_arg, in_stage).utf8();
	const char *cstr = cs.ptr();
	GLint cstr_len = cs.length();
	glShaderSource(id, 1, &cstr, &cstr_len);
	glCompileShader(id);
	return id;
}

// Nothing here reads a result back, so the browser can compile and link in the background. A caller that
// issues every program of a version before it finishes any pays for one wait instead of one per program.
void ShaderGLES3::_issue_specialization(Version::Specialization &spec, const SpecializationKey &in_key, Version *in_version_arg) {
	spec.id = glCreateProgram();
	spec.ok = false;
	spec.vert_id = _issue_stage(in_key, in_version_arg, STAGE_TYPE_VERTEX);
	spec.frag_id = _issue_stage(in_key, in_version_arg, STAGE_TYPE_FRAGMENT);
	glAttachShader(spec.id, spec.frag_id);
	glAttachShader(spec.id, spec.vert_id);

	// If feedback exists, set it up.

	if (feedback_count) {
		Vector<const char *> feedback;
		for (int i = 0; i < feedback_count; i++) {
			if (feedbacks[i].specialization == 0 || (feedbacks[i].specialization & in_key.specialization)) {
				// Specialization for this feedback is enabled
				feedback.push_back(feedbacks[i].name);
			}
		}

		if (feedback.size()) {
			glTransformFeedbackVaryings(spec.id, feedback.size(), feedback.ptr(), GL_INTERLEAVED_ATTRIBS);
		}
	}

	glLinkProgram(spec.id);
}

static String _get_shader_log(GLuint in_id_arg) {
	GLsizei length = 0;
	glGetShaderiv(in_id_arg, GL_INFO_LOG_LENGTH, &length);
	if (length < 0) {
		return "No OpenGL log.";
	}
	if (length == 0) {
		length = 4096; // buggy driver (Adreno 220+)
	}
	char *log = (char *)Memory::alloc_static_zeroed(length + 1);
	glGetShaderInfoLog(in_id_arg, length, &length, log);
	String text = log;
	Memory::free_static(log);
	return text;
}

static String _get_program_log(GLuint in_id_arg) {
	GLsizei length = 0;
	glGetProgramiv(in_id_arg, GL_INFO_LOG_LENGTH, &length);
	if (length < 0) {
		return "No OpenGL log.";
	}
	if (length == 0) {
		length = 4096; // buggy driver (Adreno 220+)
	}
	char *log = (char *)Memory::alloc_static_zeroed(length + 1);
	glGetProgramInfoLog(in_id_arg, length, &length, log);
	String text = log;
	Memory::free_static(log);
	return text;
}

void ShaderGLES3::_discard_specialization(Version::Specialization &spec, const String &in_error_arg, const String &in_code_arg) {
	_display_error_with_code(in_error_arg, in_code_arg);
	glDeleteShader(spec.frag_id);
	glDeleteShader(spec.vert_id);
	glDeleteProgram(spec.id);
	spec.id = 0;
	spec.vert_id = 0;
	spec.frag_id = 0;
}

void ShaderGLES3::_finish_specialization(Version::Specialization &spec, const SpecializationKey &in_key, Version *in_version_arg) {
	GLint status = GL_FALSE;
	glGetShaderiv(spec.vert_id, GL_COMPILE_STATUS, &status);
	if (status == GL_FALSE) {
		_discard_specialization(spec, name + ": Vertex shader compilation failed:\n" + _get_shader_log(spec.vert_id), _get_stage_source(in_key, in_version_arg, STAGE_TYPE_VERTEX));
		return;
	}

	glGetShaderiv(spec.frag_id, GL_COMPILE_STATUS, &status);
	if (status == GL_FALSE) {
		_discard_specialization(spec, name + ": Fragment shader compilation failed:\n" + _get_shader_log(spec.frag_id), _get_stage_source(in_key, in_version_arg, STAGE_TYPE_FRAGMENT));
		return;
	}

	glGetProgramiv(spec.id, GL_LINK_STATUS, &status);
	if (status == GL_FALSE) {
		_discard_specialization(spec, name + ": Program linking failed:\n" + _get_program_log(spec.id), String());
		return;
	}

	_get_uniform_locations(spec, in_version_arg);

	spec.ok = true;
}

void ShaderGLES3::_compile_specialization(Version::Specialization &spec, uint32_t in_variant, Version *in_version_arg, uint64_t in_specialization) {
	const SpecializationKey key = { in_variant, in_specialization };
	_issue_specialization(spec, key, in_version_arg);
	_finish_specialization(spec, key, in_version_arg);
}

RenderingSystemTypes::ShaderNativeSourceCode ShaderGLES3::version_get_native_source_code(RID in_version_arg) {
	Version *version = version_owner.get_or_null(in_version_arg);
	RenderingSystemTypes::ShaderNativeSourceCode source_code;
	RETURN_VALUE_IF_NULL(version, source_code);

	source_code.versions.resize(variant_count);

	for (int i = 0; i < source_code.versions.size(); i++) {
		//vertex stage

		{
			StringBuilder builder;
			_build_variant_code(builder, i, version, STAGE_TYPE_VERTEX, specialization_default_mask);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "vertex";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}

		//fragment stage
		{
			StringBuilder builder;
			_build_variant_code(builder, i, version, STAGE_TYPE_FRAGMENT, specialization_default_mask);

			RenderingSystemTypes::ShaderNativeSourceCode::Version::Stage stage;
			stage.name = "fragment";
			stage.code = builder.as_string();

			source_code.versions.write[i].stages.push_back(stage);
		}
	}

	return source_code;
}

String ShaderGLES3::_version_get_sha1(Version *in_version_arg) const {
	StringBuilder hash_build;

	hash_build.append("[uniforms]");
	hash_build.append(in_version_arg->uniforms.get_data());
	hash_build.append("[vertex_globals]");
	hash_build.append(in_version_arg->vertex_globals.get_data());
	hash_build.append("[fragment_globals]");
	hash_build.append(in_version_arg->fragment_globals.get_data());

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
	if (RasterizerUtilGLES3::is_gles_over_gl()) {
		hash_build.append("[gl]");
	} else {
		hash_build.append("[gles]");
	}

	return hash_build.as_string().sha1_text();
}

#ifndef WEB_ENABLED // not supported in webgl
static const char *shader_file_header = "GLSC";
static const uint32_t cache_file_version = 3;
#endif

bool ShaderGLES3::_load_from_cache(Version *in_version_arg) {
#ifdef WEB_ENABLED // not supported in webgl
	return false;
#else
#if !defined(ANDROID_ENABLED) && !defined(IOS_ENABLED)
	if (RasterizerUtilGLES3::is_gles_over_gl() && (glProgramBinary == nullptr)) { // ARB_get_program_binary extension not available.
		return false;
	}
#endif
	String sha1 = _version_get_sha1(in_version_arg);
	String path = shader_cache_dir.path_join(name).path_join(base_sha256).path_join(sha1) + ".cache";

	Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
	if (f.is_null()) {
		return false;
	}

	char header[5] = {};
	f->get_buffer((uint8_t *)header, 4);
	RETURN_VALUE_IF(header != String(shader_file_header), false);

	uint32_t file_version = f->get_32();
	if (file_version != cache_file_version) {
		return false; // wrong version
	}

	int cache_variant_count = static_cast<int>(f->get_32());
	RETURN_VALUE_IF_MSG(cache_variant_count != variant_count, false, "shader cache variant count mismatch, expected " + itos(variant_count) + " got " + itos(cache_variant_count)); //should not happen but check

	LocalVector<AHashMap<uint64_t, Version::Specialization>> variants;
	for (int i = 0; i < cache_variant_count; i++) {
		uint32_t cache_specialization_count = f->get_32();
		AHashMap<uint64_t, Version::Specialization> variant;
		for (uint32_t j = 0; j < cache_specialization_count; j++) {
			uint64_t specialization_key = f->get_64();
			uint32_t variant_size = f->get_32();
			if (variant_size == 0) {
				continue;
			}
			uint32_t variant_format = f->get_32();
			Vector<uint8_t> variant_bytes;
			variant_bytes.resize(variant_size);

			uint32_t br = f->get_buffer(variant_bytes.ptrw(), variant_size);

			RETURN_VALUE_IF(br != variant_size, false);

			Version::Specialization specialization;

			specialization.id = glCreateProgram();
			if (feedback_count) {
				Vector<const char *> feedback;
				for (int feedback_index = 0; feedback_index < feedback_count; feedback_index++) {
					if (feedbacks[feedback_index].specialization == 0 || (feedbacks[feedback_index].specialization & specialization_key)) {
						// Specialization for this feedback is enabled.
						feedback.push_back(feedbacks[feedback_index].name);
					}
				}

				if (!feedback.is_empty()) {
					glTransformFeedbackVaryings(specialization.id, feedback.size(), feedback.ptr(), GL_INTERLEAVED_ATTRIBS);
				}
			}
			glProgramBinary(specialization.id, variant_format, variant_bytes.ptr(), variant_bytes.size());

			GLint link_status = 0;
			glGetProgramiv(specialization.id, GL_LINK_STATUS, &link_status);
			if (link_status != GL_TRUE) {
				PRINT_WARNING_ONCE("Failed to load cached shader, recompiling.");
				return false;
			}

			_get_uniform_locations(specialization, in_version_arg);

			specialization.ok = true;

			variant.insert(specialization_key, specialization);
		}
		variants.push_back(std::move(variant));
	}
	in_version_arg->variants = variants;

	return true;
#endif // WEB_ENABLED
}

void ShaderGLES3::_save_to_cache(Version *in_version_arg) {
#ifdef WEB_ENABLED // not supported in webgl
	return;
#else
	RETURN_IF(!shader_cache_dir_valid);
#if !defined(ANDROID_ENABLED) && !defined(IOS_ENABLED)
	if (RasterizerUtilGLES3::is_gles_over_gl() && (glGetProgramBinary == nullptr)) { // ARB_get_program_binary extension not available.
		return;
	}
#endif
	String sha1 = _version_get_sha1(in_version_arg);
	String path = shader_cache_dir.path_join(name).path_join(base_sha256).path_join(sha1) + ".cache";

	Error error;
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE, &error);
	RETURN_IF(f.is_null());
	f->store_buffer((const uint8_t *)shader_file_header, 4);
	f->store_32(cache_file_version);
	f->store_32(variant_count);

	for (int i = 0; i < variant_count; i++) {
		int cache_specialization_count = in_version_arg->variants[i].size();
		f->store_32(cache_specialization_count);

		for (KeyValue<uint64_t, ShaderGLES3::Version::Specialization> &kv : in_version_arg->variants[i]) {
			const uint64_t specialization_key = kv.key;
			f->store_64(specialization_key);

			const Version::Specialization *specialization = &kv.value;
			GLint program_size = 0;
			glGetProgramiv(specialization->id, GL_PROGRAM_BINARY_LENGTH, &program_size);
			if (program_size == 0) {
				f->store_32(0);
				continue;
			}
			PackedByteArray compiled_program;
			compiled_program.resize(program_size);
			GLenum binary_format = 0;
			glGetProgramBinary(specialization->id, program_size, nullptr, &binary_format, compiled_program.ptrw());
			if (program_size != compiled_program.size()) {
				f->store_32(0);
				continue;
			}
			f->store_32(program_size);
			f->store_32(binary_format);
			f->store_buffer(compiled_program.ptr(), compiled_program.size());
		}
	}
#endif // WEB_ENABLED
}

void ShaderGLES3::_clear_version(Version *in_version_arg) {
	for (Version::Specialization &spec : in_version_arg->warming) {
		if (spec.id != 0) {
			glDeleteShader(spec.vert_id);
			glDeleteShader(spec.frag_id);
			glDeleteProgram(spec.id);
		}
	}
	in_version_arg->warming.clear();

	// Variants not compiled yet, just return
	if (in_version_arg->variants.is_empty()) {
		return;
	}

	for (int i = 0; i < variant_count; i++) {
		for (KeyValue<uint64_t, Version::Specialization> &kv : in_version_arg->variants[i]) {
			if (kv.value.id != 0) {
				glDeleteShader(kv.value.vert_id);
				glDeleteShader(kv.value.frag_id);
				glDeleteProgram(kv.value.id);
			}
		}
	}

	in_version_arg->variants.clear();
}

void ShaderGLES3::_issue_version(Version *in_version_arg) {
	in_version_arg->warming.resize(variant_count);
	for (int i = 0; i < variant_count; i++) {
		_issue_specialization(in_version_arg->warming[i], { (uint32_t)i, specialization_default_mask }, in_version_arg);
	}
}

void ShaderGLES3::_finish_version(Version *in_version_arg) {
	in_version_arg->variants.reserve(variant_count);
	for (int i = 0; i < variant_count; i++) {
		_finish_specialization(in_version_arg->warming[i], { (uint32_t)i, specialization_default_mask }, in_version_arg);
		in_version_arg->variants.push_back(AHashMap<uint64_t, Version::Specialization>());
		in_version_arg->variants[i].insert(specialization_default_mask, in_version_arg->warming[i]);
	}
	in_version_arg->warming.clear();
}

void ShaderGLES3::_initialize_version(Version *in_version_arg) {
	RETURN_IF(in_version_arg->variants.size() > 0);
	bool use_cache = shader_cache_dir_valid && !(feedback_count > 0 && GLES3::Config::get_singleton()->disable_transform_feedback_shader_cache);
	if (use_cache && _load_from_cache(in_version_arg)) {
		return;
	}
	if (in_version_arg->warming.is_empty()) {
		_issue_version(in_version_arg);
	}
	_finish_version(in_version_arg);
	if (use_cache) {
		_save_to_cache(in_version_arg);
	}
}

#ifndef GL_COMPLETION_STATUS_KHR
#define GL_COMPLETION_STATUS_KHR 0x91B1
#endif

bool ShaderGLES3::_is_version_compiled(const Version *in_version_arg) const {
	for (const Version::Specialization &spec : in_version_arg->warming) {
		GLint done = GL_FALSE;
		glGetProgramiv(spec.id, GL_COMPLETION_STATUS_KHR, &done);
		if (done == GL_FALSE) {
			return false;
		}
	}
	return true;
}

bool ShaderGLES3::_can_warm() const {
#ifdef WEB_ENABLED // Only the browser build is measured, and WebGL cannot load program binaries.
	return GLES3::Config::get_singleton()->extensions.has("GL_KHR_parallel_shader_compile");
#else
	return false;
#endif
}

void ShaderGLES3::warm_step() {
	if (!_can_warm()) {
		return;
	}
	Version *current = version_owner.get_or_null(warm_current);
	if (current && !current->warming.is_empty()) {
		if (!_is_version_compiled(current)) {
			return;
		}
		_finish_version(current);
	}
	warm_current = RID();
	while (!warm_queue.is_empty()) {
		const RID next = warm_queue.front()->get();
		warm_queue.pop_front();
		Version *version = version_owner.get_or_null(next);
		if (version && version->variants.is_empty() && version->warming.is_empty()) {
			_issue_version(version);
			warm_current = next;
			return;
		}
	}
}

bool ShaderGLES3::version_needs_compile(RID in_version_arg, int in_variant, uint64_t in_specialization) {
	const Version *version = version_owner.get_or_null(in_version_arg);
	if (!version || in_variant < 0 || in_variant >= int(version->variants.size())) {
		return false;
	}
	return !version->variants[in_variant].has(in_specialization) && _can_warm();
}

void ShaderGLES3::version_issue(RID in_version_arg, int in_variant, uint64_t in_specialization) {
	Version *version = version_owner.get_or_null(in_version_arg);
	if (!version || in_variant < 0 || in_variant >= int(version->variants.size()) || version->variants[in_variant].has(in_specialization)) {
		return;
	}
	Version::Specialization spec;
	_issue_specialization(spec, { (uint32_t)in_variant, in_specialization }, version);
	spec.build_queued = true;
	version->variants[in_variant].insert(in_specialization, spec);
}

void ShaderGLES3::version_set_code(RID in_version_arg, const HashMap<String, String> &in_code_arg, const String &in_uniforms, const String &in_vertex_globals, const String &in_fragment_globals, const Vector<String> &in_custom_defines, const LocalVector<ShaderGLES3::TextureUniformData> &in_texture_uniforms, bool in_initialize) {
	Version *version = version_owner.get_or_null(in_version_arg);
	RETURN_IF_NULL(version);

	_clear_version(version); //clear if existing

	version->vertex_globals = in_vertex_globals.utf8();
	version->fragment_globals = in_fragment_globals.utf8();
	version->uniforms = in_uniforms.utf8();
	version->code_sections.clear();
	version->texture_uniforms = in_texture_uniforms;
	for (const KeyValue<String, String> &E : in_code_arg) {
		version->code_sections[StringName(E.key.to_upper())] = E.value.utf8();
	}

	version->custom_defines.clear();
	for (int i = 0; i < in_custom_defines.size(); i++) {
		version->custom_defines.push_back(in_custom_defines[i].utf8());
	}

	if (in_initialize) {
		_initialize_version(version);
	} else if (_can_warm()) {
		warm_queue.push_back(in_version_arg);
	}
}

bool ShaderGLES3::version_is_valid(RID in_version_arg) {
	Version *version = version_owner.get_or_null(in_version_arg);
	return version != nullptr;
}

bool ShaderGLES3::version_free(RID in_version_arg) {
	if (version_owner.owns(in_version_arg)) {
		Version *version = version_owner.get_or_null(in_version_arg);
		_clear_version(version);
		version_owner.free(in_version_arg);
	} else {
		return false;
	}

	return true;
}

bool ShaderGLES3::shader_cache_cleanup_on_start = false;

ShaderGLES3::ShaderGLES3() {
}

void ShaderGLES3::initialize(const String &in_general_defines, int in_base_texture_index) {
	general_defines = in_general_defines.utf8();
	base_texture_index = in_base_texture_index;

	_init();

	if (shader_cache_dir != String()) {
		StringBuilder hash_build;

		hash_build.append("[base_hash]");
		hash_build.append(base_sha256);
		hash_build.append("[general_defines]");
		hash_build.append(general_defines.get_data());
		for (int i = 0; i < variant_count; i++) {
			hash_build.append("[variant_defines:" + itos(i) + "]");
			hash_build.append(variant_defines[i]);
		}

		base_sha256 = hash_build.as_string().sha256_text();

		Ref<DirAccess> d = DirAccess::open(shader_cache_dir);
		RETURN_IF(d.is_null());
		if (d->change_dir(name) != OK) {
			Error err = d->make_dir(name);
			RETURN_IF(err != OK);
			d->change_dir(name);
		}

		//erase other versions?
		if (shader_cache_cleanup_on_start) {
		}
		//
		if (d->change_dir(base_sha256) != OK) {
			Error err = d->make_dir(base_sha256);
			RETURN_IF(err != OK);
		}
		shader_cache_dir_valid = true;

		print_verbose("Shader '" + name + "' SHA256: " + base_sha256);
	}

	GLES3::Config *config = GLES3::Config::get_singleton();
	RETURN_IF_NULL(config);
	max_image_units = config->max_texture_image_units;
}

void ShaderGLES3::set_shader_cache_dir(const String &in_dir_arg) {
	shader_cache_dir = in_dir_arg;
}

void ShaderGLES3::set_shader_cache_save_compressed(bool in_enable) {
	shader_cache_save_compressed = in_enable;
}

void ShaderGLES3::set_shader_cache_save_compressed_zstd(bool in_enable) {
	shader_cache_save_compressed_zstd = in_enable;
}

void ShaderGLES3::set_shader_cache_save_debug(bool in_enable) {
	shader_cache_save_debug = in_enable;
}

String ShaderGLES3::shader_cache_dir;
bool ShaderGLES3::shader_cache_save_compressed = true;
bool ShaderGLES3::shader_cache_save_compressed_zstd = true;
bool ShaderGLES3::shader_cache_save_debug = true;

ShaderGLES3::~ShaderGLES3() {
	LocalVector<RID> remaining = version_owner.get_owned_list();
	if (remaining.size()) {
		PRINT_ERROR(itos(remaining.size()) + " shaders of type " + name + " were never freed");
		for (RID &rid : remaining) {
			version_free(rid);
		}
	}
}
#endif
