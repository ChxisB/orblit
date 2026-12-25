def can_build(env, platform):
    return not env["disable_spatial"] and not env["disable_physics_spatial"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "GroundBrush",
        "GroundGrass",
        "GroundPalette",
        "GroundProp",
        "GroundSlot",
        "GroundStroke",
        "GroundTile",
        "Ground3D",
    ]


def get_doc_path():
    return "doc_classes"
