def can_build(env, platform):
    return not env["disable_spatial"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "Interactable3D",
        "Interactor3D",
    ]


def get_doc_path():
    return "doc_classes"
