def can_build(env, platform):
    # The translator runs in the editor at export. The Web template never carries it.
    return env.editor_build


def configure(env):
    pass
