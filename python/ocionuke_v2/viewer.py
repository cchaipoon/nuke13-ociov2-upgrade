"""
Native Nuke 17-style ViewerProcess registration powered by OCIOv2Display.
Clean Display/View names, removes legacy Nuke 13 sRGB/rec709 clutter, and syncs
with Project Settings -> OCIOv2 Color.
"""

from functools import partial
from . import config

_REGISTERED_NAMES = set()


def _make_ociov2_display(config_uri, working_space, display_name, view_name, **kwargs):
    """Factory callback invoked by Nuke when a Viewer selects an OCIOv2 ViewerProcess."""
    import nuke

    node = nuke.nodes.OCIOv2Display()
    if config_uri:
        node.knob("config_path").setValue(str(config_uri).replace("\\", "/"))
    if working_space:
        node.knob("colorspace_name").setValue(working_space)
    node.knob("display_name").setValue(display_name)
    node.knob("view_name").setValue(view_name)
    return node


def restore_legacy_viewers():
    """Switch Nuke Viewer back to legacy Nuke 13.0 default ViewerProcesses (sRGB, rec709, rec1886)."""
    import nuke
    import nukescripts

    for name in list(_REGISTERED_NAMES):
        try:
            nuke.ViewerProcess.unregister(name)
        except Exception:
            pass
    _REGISTERED_NAMES.clear()

    try:
        nukescripts.ViewerProcess.register_default_viewer_processes()
    except Exception:
        pass

    nuke.knobDefault("Viewer.viewerProcess", "sRGB")
    for v in nuke.allNodes("Viewer"):
        try:
            v.knob("viewerProcess").setValue("sRGB")
        except Exception:
            pass


def remove_legacy_viewers():
    """Unregister legacy Nuke 13 sRGB / rec709 / rec1886 ViewerProcesses."""
    import nuke

    for legacy in ("sRGB", "rec709", "rec1886"):
        try:
            if legacy in nuke.ViewerProcess.registeredNames():
                nuke.ViewerProcess.unregister(legacy)
        except Exception:
            pass


def register_viewers(
    config_uri=None,
    working_space=None,
    active_display=None,
    active_view=None,
    show_all_displays=False,
    remove_legacy=True,
    set_default=True,
):
    """
    Register clean Nuke 17-style ViewerProcesses from the active OCIO v2.x config.
    By default, shows the active Monitor Display's views cleanly (no clutter),
    and removes legacy Nuke 13 sRGB / rec709 / rec1886 viewer LUTs.
    """
    import nuke

    uri = config_uri or config.get_active_config_uri()
    info = config.inspect_config(uri)
    ws = working_space or config.get_working_space(uri)
    target_display = active_display or config.get_active_display(uri) or info.get("default_display", "")
    target_view = active_view or config.get_active_view(uri) or info.get("default_view", "")

    # Unregister previously registered OCIOv2 ViewerProcesses
    for name in list(_REGISTERED_NAMES):
        try:
            nuke.ViewerProcess.unregister(name)
        except Exception:
            pass
    _REGISTERED_NAMES.clear()

    # Remove legacy Nuke 13 non-OCIOv2 ViewerProcesses so artists don't accidentally view ACEScg wrong
    if remove_legacy:
        remove_legacy_viewers()

    default_vp_name = None
    registered = []

    displays_list = info.get("displays", [])
    if not show_all_displays and target_display:
        filtered = [d for d in displays_list if d.get("name") == target_display]
        if filtered:
            displays_list = filtered

    for disp_entry in displays_list:
        disp_name = disp_entry.get("name", "")
        for view_name in disp_entry.get("views", []):
            # Clean Nuke 17 format: "ACES 2.0 - SDR 100 nits (Rec.709) (sRGB - Display)"
            vp_name = "{} ({})".format(view_name, disp_name)
            nuke.ViewerProcess.register(
                name=vp_name,
                call=partial(_make_ociov2_display, uri, ws, disp_name, view_name),
                args=(),
                kwargs={},
            )
            _REGISTERED_NAMES.add(vp_name)
            registered.append(vp_name)
            if disp_name == target_display and view_name == target_view:
                default_vp_name = vp_name

    if not default_vp_name and registered:
        default_vp_name = registered[0]

    if set_default and default_vp_name:
        nuke.knobDefault("Viewer.viewerProcess", default_vp_name)
        for v in nuke.allNodes("Viewer"):
            try:
                v.knob("viewerProcess").setValue(default_vp_name)
            except Exception:
                pass

    return registered
