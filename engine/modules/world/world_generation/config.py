def can_build(env, platform):
    # The palette paints into tile maps and grid maps, so both must be built.
    return not env["disable_planar"] and not env["disable_spatial"]


def configure(env):
    env.module_add_dependencies("world_generation", ["noise", "tilemap", "gridmap"])


def get_doc_classes():
    return [
        "WorldFalloffPass",
        "WorldGenerator",
        "WorldGrid",
        "WorldNoisePass",
        "WorldPalette",
        "WorldPass",
        "WorldScatterPass",
        "WorldThresholdPass",
    ]


def get_doc_path():
    return "doc_classes"
