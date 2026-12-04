/**************************************************************************/
/*  editor_import_collada.h                                               */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"

class EditorSceneFormatImporterCollada : public EditorSceneFormatImporter {
	ORBLIT_CLASS(EditorSceneFormatImporterCollada, EditorSceneFormatImporter);

public:
	virtual void get_extensions(List<String> *out_extensions) const override;
	virtual Entity *import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps = nullptr, Error *out_err = nullptr) override;
};
