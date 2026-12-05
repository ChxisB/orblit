def can_build(env, platform):
    return not env["disable_spatial"]


def configure(env):
    env.module_add_dependencies("voxel", ["noise"])


def get_doc_classes():
    return ["VoxelTerrain3D"]


def get_doc_path():
    return "doc_classes"
