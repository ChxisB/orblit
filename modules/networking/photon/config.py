def can_build(env, platform):
    return platform in ("linuxbsd", "macos", "windows")


def configure(env):
    pass


def get_doc_classes():
    return ["PhotonMultiplayerPeer"]


def get_doc_path():
    return "doc_classes"
