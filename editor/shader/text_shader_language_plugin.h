/**************************************************************************/
/*  text_shader_language_plugin.h                                         */

#pragma once

#include "editor/shader/editor_shader_language_plugin.h"

class TextShaderLanguagePlugin : public EditorShaderLanguagePlugin {
	ORBLIT_CLASS(TextShaderLanguagePlugin, EditorShaderLanguagePlugin);

public:
	virtual Ref<Shader> create_new_shader(int in_variation_index, Shader::Mode in_shader_mode, int in_template_index) override;
	virtual Ref<ShaderInclude> create_new_shader_include() override;
	virtual PackedStringArray get_language_variations() const override { return { "Shader", "ShaderInclude" }; }
	virtual String get_file_extension(int in_variation_index) const override;
};
