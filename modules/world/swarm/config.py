def can_build(env, platform):
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "SwarmAnchor",
        "SwarmLifetimeSystem",
        "SwarmMotionSystem",
        "SwarmSchedule",
        "SwarmSystem",
        "SwarmTemplate",
        "SwarmView",
        "SwarmWorld",
    ]


def get_doc_path():
    return "doc_classes"
