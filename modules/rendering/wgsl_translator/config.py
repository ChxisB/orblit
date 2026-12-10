def can_build(env, platform):
    # The translator runs in the editor at export. The Web template never carries it.
    return env.editor_build and env["rendering_device"]


def configure(env):
    pass
