/**************************************************************************/
/*  test_import_mesh_jobs.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_import_mesh_jobs)

#ifdef TOOLS_ENABLED

#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/resources/spatial/primitive_meshes.h"

namespace TestImportMeshJobs {

static Ref<ImporterMesh> make_sphere(int in_rings) {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	SphereMesh::create_mesh_array(arrays, 1.0, 2.0, in_rings * 2, in_rings);
	Ref<ImporterMesh> mesh;
	mesh.instantiate();
	mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

static void process_serially(const ResourceImporterScene::MeshJob &in_job, const Ref<ImporterMesh> &in_mesh) {
	if (in_job.generate_lods) {
		in_mesh->generate_lods(in_job.normal_merge_angle, Array());
	}
	if (in_job.create_shadow_mesh) {
		in_mesh->create_shadow_mesh();
	}
	in_mesh->optimize_indices();
}

TEST_CASE("[Editor][ImportMeshJobs] Meshes run on the worker pool match a serial run") {
	LocalVector<ResourceImporterScene::MeshJob> jobs;
	LocalVector<Ref<ImporterMesh>> serial;
	for (int i = 0; i < 12; i++) {
		const int rings = 8 + i * 4;
		ResourceImporterScene::MeshJob job;
		job.mesh = make_sphere(rings);
		job.generate_lods = i % 3 != 0;
		job.create_shadow_mesh = i % 2 == 0;
		jobs.push_back(job);

		const Ref<ImporterMesh> reference = make_sphere(rings);
		process_serially(job, reference);
		serial.push_back(reference);
	}

	ResourceImporterScene::process_mesh_jobs(jobs);

	for (uint32_t i = 0; i < jobs.size(); i++) {
		const Ref<ImporterMesh> &mesh = jobs[i].mesh;
		const Ref<ImporterMesh> &reference = serial[i];
		REQUIRE(mesh->get_surface_count() == 1);
		REQUIRE(mesh->get_surface_lod_count(0) == reference->get_surface_lod_count(0));
		for (int lod = 0; lod < mesh->get_surface_lod_count(0); lod++) {
			CHECK(mesh->get_surface_lod_indices(0, lod) == reference->get_surface_lod_indices(0, lod));
		}
		CHECK(mesh->get_surface_arrays(0)[Mesh::ARRAY_INDEX] == reference->get_surface_arrays(0)[Mesh::ARRAY_INDEX]);
		CHECK(mesh->get_shadow_mesh().is_valid() == jobs[i].create_shadow_mesh);
	}
	CHECK(jobs[11].mesh->get_surface_lod_count(0) > 0);
	CHECK(jobs[0].mesh->get_surface_lod_count(0) == 0);
}

TEST_CASE("[Editor][ImportMeshJobs] An empty job list does nothing") {
	LocalVector<ResourceImporterScene::MeshJob> jobs;
	ResourceImporterScene::process_mesh_jobs(jobs);
	CHECK(jobs.is_empty());
}

TEST_CASE("[Editor][ImportMeshJobs] Meshes that share a surface array are found") {
	Ref<ImporterMesh> first = make_sphere(8);
	Ref<ImporterMesh> second;
	second.instantiate();
	second->add_surface(Mesh::PRIMITIVE_TRIANGLES, first->get_surface_arrays(0));

	LocalVector<ResourceImporterScene::MeshJob> jobs;
	jobs.resize(2);
	jobs[0].mesh = first;
	jobs[1].mesh = second;
	CHECK(ResourceImporterScene::jobs_share_arrays(jobs));

	jobs[1].mesh = make_sphere(8);
	CHECK_FALSE(ResourceImporterScene::jobs_share_arrays(jobs));
}

} // namespace TestImportMeshJobs

#endif // TOOLS_ENABLED
