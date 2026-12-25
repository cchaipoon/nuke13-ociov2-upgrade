"""
Nuke 13.0v2 startup hook (init.py) for the Nuke 17-style OCIOv2 Upgrade Suite.
Loads isolated OpenColorIO v2.x DLLs, registers NDK plugins, attaches live Project Settings
callbacks, and registers clean native ViewerProcesses.
"""

import os
import sys
import nuke

# Allow launching pure Legacy Nuke 13.0v2 via NUKE13_OCIOV2_DISABLE=1
if os.environ.get("NUKE13_OCIOV2_DISABLE", "").strip().lower() in ("1", "true", "yes"):
    nuke.tprint("[OCIOv2] Disabled via NUKE13_OCIOV2_DISABLE=1 (Legacy Nuke 13.0 mode)")
else:
    _THIS_DIR = os.path.dirname(os.path.abspath(__file__))
    _BIN_DIR = os.path.join(_THIS_DIR, "bin")

    # Ensure OS dynamic loader resolves OpenColorIO_2_x library from this plugin directory
    os.environ["PATH"] = _THIS_DIR + os.pathsep + _BIN_DIR + os.pathsep + os.environ.get("PATH", "")
    if os.name == "nt":
        try:
            import ctypes
            ctypes.windll.kernel32.SetDllDirectoryW(_THIS_DIR)
        except Exception:
            pass
    elif sys.platform == "darwin":
        os.environ["DYLD_LIBRARY_PATH"] = _THIS_DIR + os.pathsep + os.environ.get("DYLD_LIBRARY_PATH", "")
    else:
        os.environ["LD_LIBRARY_PATH"] = _THIS_DIR + os.pathsep + os.environ.get("LD_LIBRARY_PATH", "")

    if _THIS_DIR not in sys.path:
        sys.path.insert(0, _THIS_DIR)

    nuke.pluginAddPath(_THIS_DIR)

    try:
        import ocionuke_v2
        if not os.environ.get("OCIO_V2"):
            os.environ["OCIO_V2"] = ocionuke_v2.config.DEFAULT_CONFIG_URI
        elif not os.environ["OCIO_V2"].startswith("ocio://"):
            os.environ["OCIO_V2"] = os.environ["OCIO_V2"].replace("\\", "/")
    except Exception:
        if not os.environ.get("OCIO_V2"):
            os.environ["OCIO_V2"] = "ocio://studio-config-latest"

    # Use Nuke's exact native PixelIop Color-node tile color (no bright blue override)
    nuke.knobDefault("OCIOv2FileTransform.label", "[file tail [value file]]")
    nuke.knobDefault("OCIOv2LookTransform.label", "[value look]")

    def _ociov2_autolabel():
        node = nuke.thisNode()
        cls = node.Class()
        if cls == "OCIOv2ColorSpace":
            def _cs(override_name, enum_name):
                ov = node.knob(override_name).value() if node.knob(override_name) else ""
                if ov:
                    return ov
                ek = node.knob(enum_name)
                if ek:
                    try:
                        raw = ek.enumName(int(ek.getValue()))
                        return raw.split("/")[-1] if "/" in raw else raw
                    except Exception:
                        return str(ek.value()).split("/")[-1]
                return ""
            src = _cs("in_colorspace_name", "in_colorspace")
            dst = _cs("out_colorspace_name", "out_colorspace")
            if src == dst:
                return node.name()
            return "{}\n({} / {})".format(node.name(), src, dst)
        return None

    nuke.addAutolabel(_ociov2_autolabel, nodeClass="OCIOv2ColorSpace")

    try:
        import ocionuke_v2

        def _on_script_load():
            try:
                ocionuke_v2.config.ensure_root_knobs()
                ocionuke_v2.config.apply_root_settings(force_reload=False)
            except Exception as exc:
                nuke.tprint("[OCIOv2] Warning during onScriptLoad: {}".format(exc))

        nuke.addOnScriptLoad(_on_script_load)
        nuke.addKnobChanged(ocionuke_v2.config.on_root_knob_changed, nodeClass="Root")
        nuke.addOnCreate(ocionuke_v2.viewer.remove_legacy_viewers, nodeClass="Viewer")

        # Initialize clean Nuke 17-style Project Settings & ViewerProcesses on startup
        ocionuke_v2.config.ensure_root_knobs()
        ocionuke_v2.viewer.register_viewers(
            config_uri=ocionuke_v2.config.get_active_config_uri(),
            working_space=ocionuke_v2.config.get_working_space(),
            active_display=ocionuke_v2.config.get_active_display(),
            active_view=ocionuke_v2.config.get_active_view(),
            show_all_displays=ocionuke_v2.config.show_all_displays_in_viewer(),
            remove_legacy=True,
            set_default=True,
        )
        nuke.tprint(
            "[OCIOv2] Loaded OpenColorIO {} (config: {})".format(
                ocionuke_v2.config.get_ocio_version(),
                ocionuke_v2.config.get_active_config_uri(),
            )
        )
    except Exception as exc:
        nuke.tprint("[OCIOv2] Initialization error: {}".format(exc))
