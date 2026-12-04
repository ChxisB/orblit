/**************************************************************************/
/*  editor_shader_language_plugin.h                                       */

#pragma once

#include "scene/resources/shader.h"

class EditorShaderLanguagePlugin : public RefCounted {
	ORBLIT_CLASS(EditorShaderLanguagePlugin, RefCounted);

	static Vector<Ref<EditorShaderLanguagePlugin>> shader_languages;
	static Vector<Vector2i> language_variation_map;

public:
	static void register_shader_language(const Ref<EditorShaderLanguagePlugin> &in_shader_language);
	static void clear_registered_shader_languages();
	static const Vector<Ref<EditorShaderLanguagePlugin>> get_shader_languages_read_only();
	static int get_shader_language_variation_count();
	static Ref<EditorShaderLanguagePlugin> get_shader_language_for_index(int in_index);
	static String get_file_extension_for_index(int in_index);

	virtual Ref<Shader> create_new_shader(int in_variation_index, Shader::Mode in_shader_mode, int in_template_index) = 0;
	virtual Ref<ShaderInclude> create_new_shader_include() { return Ref<ShaderInclude>(); }
	virtual PackedStringArray get_language_variations() const = 0;
	virtual String get_file_extension(int in_variation_index) const { return "ores"; }
};
