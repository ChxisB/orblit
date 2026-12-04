def can_build(env, platform):
    return not env["disable_spatial"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "BodyController3D",
        "CameraBoom3D",
        "CameraDirector3D",
        "ControllerSwitch3D",
        "DeviceSampler",
        "FirstPersonController3D",
        "ScreenSampler",
        "ThirdPersonController3D",
        "VirtualCamera3D",
    ]


def get_doc_path():
    return "doc_classes"
