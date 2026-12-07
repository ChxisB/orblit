def can_build(env, platform):
    return not env["disable_spatial"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "RtsAiController",
        "RtsCamera3D",
        "RtsController3D",
        "RtsMatch",
        "RtsResourceNode3D",
        "RtsUnit3D",
        "RtsUnitDefinition",
    ]


def get_doc_path():
    return "doc_classes"
