def can_build(env, platform):
    # Contour2D writes into a collision polygon, so it needs planar physics.
    return not env["disable_planar"] and not env["disable_physics_planar"]


def configure(env):
    pass


def get_doc_classes():
    return ["Contour2D", "ContourEdgeStyle", "ContourPoints", "ContourStyle"]


def get_doc_path():
    return "doc_classes"
