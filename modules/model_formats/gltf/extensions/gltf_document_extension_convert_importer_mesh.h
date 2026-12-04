/**************************************************************************/
/*  gltf_document_extension_convert_importer_mesh.h                       */

#pragma once

#include "gltf_document_extension.h"

class MeshInstance3D;

class GLTFDocumentExtensionConvertImporterMesh : public GLTFDocumentExtension {
	ORBLIT_CLASS(GLTFDocumentExtensionConvertImporterMesh, GLTFDocumentExtension);

protected:
	static void _copy_meta(Object *in_src_object, Object *in_dst_object);

public:
	static MeshInstance3D *convert_importer_mesh_instance_3d(ImporterMeshInstance3D *in_importer_mesh_instance_3d);
	Error import_post(Ref<GLTFState> in_state_arg, Entity *in_root) override;
};
