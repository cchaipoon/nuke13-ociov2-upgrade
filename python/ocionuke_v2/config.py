"""
Native Nuke 17.1v3-matched OCIOv2 Project Settings, config inspection, and caching.
Supports Foundry's official Nuke 17 OCIO configs (fn-nuke_cg-config-v3.0.0_aces-v2.0_ocio-v2.4, etc.)
as well as OpenColorIO v2.6 built-in ACES 2.1 configs and custom .ocio files.
Compatible with Python 3.7 (Nuke 13.0v2).
"""

import glob
import json
import os
import platform
import subprocess

ENV_VAR = "OCIO_V2"


def _find_nuke17_ocio_dirs():
    """Auto-discover official Nuke 17/16 OCIOConfigs directories on Windows, macOS, and Linux."""
    dirs = []
    custom_dir = os.environ.get("OCIOV2_CONFIGS_DIR", "").strip()
    if custom_dir and os.path.isdir(custom_dir):
        dirs.append(custom_dir)

    sys_name = platform.system()
    patterns = []
    if sys_name == "Windows":
        patterns = [
            r"C:/Program Files/Nuke17*/plugins/OCIOConfigs/configs",
            r"C:/Program Files/Nuke16*/plugins/OCIOConfigs/configs",
        ]
    elif sys_name == "Darwin":
        patterns = [
            "/Applications/Nuke17*/Nuke17*.app/Contents/MacOS/plugins/OCIOConfigs/configs",
            "/Applications/Nuke16*/Nuke16*.app/Contents/MacOS/plugins/OCIOConfigs/configs",
        ]
    else:
        patterns = [
            "/usr/local/Nuke17*/plugins/OCIOConfigs/configs",
            "/opt/Nuke17*/plugins/OCIOConfigs/configs",
            "/usr/local/Nuke16*/plugins/OCIOConfigs/configs",
            "/opt/Nuke16*/plugins/OCIOConfigs/configs",
        ]

    for pat in patterns:
        for match in sorted(glob.glob(pat), reverse=True):
            if os.path.isdir(match) and match not in dirs:
                dirs.append(match)
    return dirs


def _norm_uri(uri):
    """Normalize filesystem config paths to forward slashes so Nuke File_knob works identically on all OSes."""
    if not uri:
        return ""
    s = str(uri).strip()
    if s.startswith("ocio://"):
        return s
    return s.replace("\\", "/")


def _build_preset_choices():
    """Build the OCIO config dropdown: discovered Nuke 17 Foundry configs + OCIO 2.6 built-ins."""
    choices = []
    seen = set()
    nuke17_configs = [
        "fn-nuke_cg-config-v3.0.0_aces-v2.0_ocio-v2.4",
        "fn-nuke_studio-config-v3.0.0_aces-v2.0_ocio-v2.4",
        "fn-nuke_cg-config-v2.2.0_aces-v1.3_ocio-v2.4",
        "fn-nuke_studio-config-v2.2.0_aces-v1.3_ocio-v2.4",
    ]
    for cfg_dir in _find_nuke17_ocio_dirs():
        for name in nuke17_configs:
            if name in seen:
                continue
            path = _norm_uri(os.path.join(cfg_dir, name + ".ocio"))
            if os.path.isfile(path):
                choices.append((name, path))
                seen.add(name)

    # Always include OpenColorIO v2.6 built-in ACES 2.1 / 2.0 configs (works even without Nuke 17 installed)
    choices.extend([
        ("studio-config-v5.0.0_aces-v2.1_ocio-v2.6", "ocio://studio-config-latest"),
        ("cg-config-v5.0.0_aces-v2.1_ocio-v2.6", "ocio://cg-config-latest"),
        ("studio-config-v4.0.0_aces-v2.0_ocio-v2.5", "ocio://studio-config-v4.0.0_aces-v2.0_ocio-v2.5"),
        ("cg-config-v4.0.0_aces-v2.0_ocio-v2.5", "ocio://cg-config-v4.0.0_aces-v2.0_ocio-v2.5"),
        ("custom", "custom"),
    ])
    return choices


PRESET_CHOICES = _build_preset_choices()
DEFAULT_CONFIG_URI = PRESET_CHOICES[0][1]

_INSPECT_CACHE = {}
_UPDATING_ROOT = False


def get_dist_dir():
    here = os.path.dirname(os.path.abspath(__file__))
    return os.path.abspath(os.path.join(here, ".."))


def get_tool_path(tool_name):
    dist_dir = get_dist_dir()
    base = tool_name[:-4] if tool_name.lower().endswith(".exe") else tool_name
    names = [base + ".exe", base] if os.name == "nt" else [base]
    for n in names:
        for sub in ("bin", ""):
            path = os.path.join(dist_dir, sub, n) if sub else os.path.join(dist_dir, n)
            if os.path.isfile(path):
                return path
    return base + (".exe" if os.name == "nt" else "")


def _build_tool_env():
    env = os.environ.copy()
    dist_dir = get_dist_dir()
    bin_dir = os.path.join(dist_dir, "bin")
    env["PATH"] = dist_dir + os.pathsep + bin_dir + os.pathsep + env.get("PATH", "")
    sys_name = platform.system()
    if sys_name == "Darwin":
        env["DYLD_LIBRARY_PATH"] = dist_dir + os.pathsep + env.get("DYLD_LIBRARY_PATH", "")
    elif sys_name == "Linux":
        env["LD_LIBRARY_PATH"] = dist_dir + os.pathsep + env.get("LD_LIBRARY_PATH", "")
    return env


def _run_inspect(args):
    exe = get_tool_path("ociov2_inspect")
    env = _build_tool_env()

    startupinfo = None
    if os.name == "nt":
        startupinfo = subprocess.STARTUPINFO()
        startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW

    proc = subprocess.run(
        [exe] + list(args),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
        env=env,
        startupinfo=startupinfo,
        check=False,
    )
    if proc.returncode != 0:
        err = (proc.stderr or proc.stdout or "").strip()
        raise RuntimeError("ociov2_inspect failed ({}): {}".format(proc.returncode, err))
    return json.loads(proc.stdout)


def get_ocio_version():
    if "__version__" not in _INSPECT_CACHE:
        data = _run_inspect(["--version"])
        _INSPECT_CACHE["__version__"] = data.get("ocio_version", "unknown")
    return _INSPECT_CACHE["__version__"]


def get_builtin_configs():
    if "__builtins__" not in _INSPECT_CACHE:
        data = _run_inspect(["--builtins"])
        _INSPECT_CACHE["__builtins__"] = data.get("builtins", [])
    return list(_INSPECT_CACHE["__builtins__"])


def inspect_config(config_uri=None, force_reload=False):
    uri = config_uri or get_active_config_uri()
    if not force_reload and uri in _INSPECT_CACHE:
        return _INSPECT_CACHE[uri]
    data = _run_inspect(["--config", uri])
    _INSPECT_CACHE[uri] = data
    return data


def _extract_colorspace_from_role_label(val, info=None):
    """Convert Nuke 17 role label like 'scene_linear (ACEScg)' -> 'ACEScg'."""
    if not val:
        return ""
    s = str(val).strip()
    if info:
        roles = info.get("roles", {})
        for rname, rcs in roles.items():
            if s == "{} ({})".format(rname, rcs) or s == rname:
                return rcs
    if " (" in s and s.endswith(")"):
        prefix = s.split(" (", 1)[0]
        if prefix in (
            "scene_linear",
            "compositing_log",
            "color_timing",
            "texture_paint",
            "color_picking",
            "matte_paint",
            "aces_interchange",
            "cie_xyz_d65_interchange",
            "data",
            "default",
        ):
            return s.split(" (", 1)[1][:-1]
    return s


def parse_colorspace_from_filepath(filepath, config_uri=None):
    """
    Match Nuke 17's exact Read Input Transform resolution:
    1. Check explicit filename colorspace token via OCIO v2 File Rules (ignoring generic ACES2065-1 fallback).
    2. Otherwise apply Nuke 17's Project Settings default LUTs by file extension:
       - .mov/.mp4/.mxf/.avi/.jpg/.jpeg/.tga/.bmp -> 8-bit/16-bit sRGB (sRGB Encoded Rec.709 (sRGB))
       - .png/.tif/.tiff -> 16-bit files
       - .dpx/.cin -> log files (ACEScct)
       - .exr/.hdr -> float files (ACEScg)
    """
    uri = config_uri or get_active_config_uri()
    info = inspect_config(uri)
    fp = filepath or ""
    base_lower = os.path.basename(fp).lower()
    ext = os.path.splitext(base_lower)[1]

    # 1. Check if filename explicitly mentions a colorspace name from the active config
    for cs in info.get("colorspaces", []):
        name = cs.get("name", "")
        if len(name) >= 4 and name.lower() in base_lower:
            return name

    # 2. Check OCIO File Rules — use it if it matched a non-default rule (not generic ACES2065-1)
    try:
        data = _run_inspect(["--config", uri, "--parse-file", fp])
        rule_cs = data.get("colorspace", "")
        default_interchange = info.get("roles", {}).get("aces_interchange", "ACES2065-1")
        if rule_cs and rule_cs != default_interchange:
            return rule_cs
    except Exception:
        pass

    # 3. Nuke 17 Default LUT Settings by file format
    if ext in (".exr", ".hdr", ".tx", ".sxr"):
        return _extract_colorspace_from_role_label(get_root_value("ociov2_lut_float", ""), info) or get_working_space(uri)
    if ext in (".dpx", ".cin"):
        return _extract_colorspace_from_role_label(get_root_value("ociov2_lut_log", ""), info) or "ACEScct"
    if ext in (".tif", ".tiff", ".png", ".mov", ".mp4", ".mxf", ".avi", ".mkv"):
        return _extract_colorspace_from_role_label(get_root_value("ociov2_lut_16bit", ""), info) or "sRGB Encoded Rec.709 (sRGB)"
    return _extract_colorspace_from_role_label(get_root_value("ociov2_lut_8bit", ""), info) or "sRGB Encoded Rec.709 (sRGB)"


def clear_cache():
    _INSPECT_CACHE.clear()


def _preset_label_to_uri(label):
    for lbl, uri in PRESET_CHOICES:
        if lbl == label:
            return uri
    return DEFAULT_CONFIG_URI


def _uri_to_preset_label(uri):
    norm = os.path.normcase(os.path.normpath(uri)) if uri and not uri.startswith("ocio://") else uri
    for lbl, u in PRESET_CHOICES:
        u_norm = os.path.normcase(os.path.normpath(u)) if u and not u.startswith("ocio://") and u != "custom" else u
        if u_norm == norm:
            return lbl
    return "custom"


def get_root_value(knob_name, default=""):
    try:
        import nuke
        k = nuke.root().knob(knob_name)
        if k is not None:
            val = k.value()
            if val is not None and str(val).strip() != "":
                return val
    except Exception:
        pass
    return default


def get_active_config_uri():
    try:
        import nuke
        root = nuke.root()
        k_preset = root.knob("ociov2_preset")
        if k_preset is not None:
            lbl = k_preset.value()
            if lbl == "custom":
                k_custom = root.knob("ociov2_custom_config")
                if k_custom and k_custom.value():
                    return _norm_uri(k_custom.value())
            else:
                return _norm_uri(_preset_label_to_uri(lbl))
        k = root.knob("ociov2_config")
        if k and k.value():
            return _norm_uri(k.value())
    except Exception:
        pass
    return _norm_uri(os.environ.get(ENV_VAR, DEFAULT_CONFIG_URI) or DEFAULT_CONFIG_URI)


def get_working_space(config_uri=None):
    info = inspect_config(config_uri)
    ws = get_root_value("ociov2_working_space", "")
    if ws:
        return _extract_colorspace_from_role_label(ws, info)
    return info.get("roles", {}).get("scene_linear", "ACEScg")


def _build_display_view_choices(info):
    """Build Nuke 17-style 'View (Display)' list for Thumbnails and Monitor Out dropdowns."""
    items = []
    for d in info.get("displays", []):
        dname = d.get("name", "")
        for vname in d.get("views", []):
            items.append("{} ({})".format(vname, dname))
    return items or ["ACES 2.0 - SDR 100 nits (Rec.709) (sRGB - Display)"]


def _parse_view_display_label(label, info=None):
    """Split 'View Name (Display Name)' -> (display_name, view_name) matching config displays."""
    if label and info:
        for d in info.get("displays", []):
            dname = d.get("name", "")
            suffix = " ({})".format(dname)
            if label.endswith(suffix):
                return dname, label[:-len(suffix)]
    if info:
        return info.get("default_display", ""), info.get("default_view", "")
    return "", ""


def get_active_display(config_uri=None):
    info = inspect_config(config_uri)
    mo = get_root_value("ociov2_monitor_out", "")
    if mo:
        d, _ = _parse_view_display_label(mo, info)
        if d:
            return d
    d = get_root_value("ociov2_display", "")
    if d:
        return str(d).strip()
    return info.get("default_display", "")


def get_active_view(config_uri=None):
    info = inspect_config(config_uri)
    mo = get_root_value("ociov2_monitor_out", "")
    if mo:
        _, v = _parse_view_display_label(mo, info)
        if v:
            return v
    v = get_root_value("ociov2_view", "")
    if v:
        return str(v).strip()
    return info.get("default_view", "")


def show_all_displays_in_viewer():
    try:
        import nuke
        k = nuke.root().knob("ociov2_all_displays_in_viewer")
        if k is not None:
            return bool(k.value())
    except Exception:
        pass
    return False


def get_colorspace_names(config_uri=None):
    info = inspect_config(config_uri)
    return [cs["name"] for cs in info.get("colorspaces", []) if cs.get("name")]


def get_cascading_colorspace_menu(config_uri=None):
    """Return (menu_entries, raw_names) formatted with Family/Name + Roles exactly like Nuke 17."""
    info = inspect_config(config_uri)
    entries = []
    raws = []
    for cs in info.get("colorspaces", []):
        name = cs.get("name", "")
        if not name:
            continue
        fam = (cs.get("family") or "").replace("\\", "/")
        entries.append("{}/{}".format(fam, name) if fam else name)
        raws.append(name)
    for rname, rcs in info.get("roles", {}).items():
        entries.append("Roles/{} ({})".format(rname, rcs))
        raws.append(rcs)
    return entries, raws


def _build_role_and_cs_choices(info):
    """Build Nuke 17 Project Settings dropdown list: roles first ('role (ColorSpace)'), then all colorspaces."""
    items = []
    roles = info.get("roles", {})
    for rname, rcs in roles.items():
        items.append("{} ({})".format(rname, rcs))
    for cs in info.get("colorspaces", []):
        name = cs.get("name", "")
        if name and name not in items:
            items.append(name)
    return items or ["scene_linear (ACEScg)"]


def _set_enum_values(knob, values, preferred=None):
    if not knob or not values:
        return
    vals = list(values)
    knob.setValues(vals)
    if preferred and preferred in vals:
        knob.setValue(vals.index(preferred))
    else:
        knob.setValue(0)


def _derive_config_defaults(info, choices):
    """Match Nuke 17's exact default LUT settings using the config's own OCIO roles."""
    roles = info.get("roles", {})

    def _pick_role(role_keys, fallback_names):
        for rk in role_keys:
            rcs = roles.get(rk, "")
            if rcs:
                lbl = "{} ({})".format(rk, rcs)
                if lbl in choices:
                    return lbl
                if rcs in choices:
                    return rcs
        for fn in fallback_names:
            if fn in choices:
                return fn
        return choices[0] if choices else ""

    def_disp = info.get("default_display", "")
    def_view = info.get("default_view", "")
    def_dv = "{} ({})".format(def_view, def_disp) if (def_view and def_disp) else ""

    return {
        "working_space": _pick_role(("scene_linear", "rendering", "aces_interchange"), ("ACEScg",)),
        "thumbnails": def_dv,
        "monitor_out": def_dv,
        "lut_8bit": _pick_role(("matte_paint", "texture_paint", "color_picking"), ("ACEScct", "sRGB Encoded Rec.709 (sRGB)")),
        "lut_16bit": _pick_role(("texture_paint", "color_picking"), ("sRGB Encoded Rec.709 (sRGB)",)),
        "lut_log": _pick_role(("compositing_log", "color_timing", "matte_paint"), ("ACEScct",)),
        "lut_float": _pick_role(("scene_linear", "aces_interchange"), ("ACEScg",)),
    }


def ensure_root_knobs():
    """Create a 100% Nuke 17.1v3-matched 'OCIOv2 Color' tab in Project Settings (S)."""
    global _UPDATING_ROOT
    try:
        import nuke
    except ImportError:
        return

    _UPDATING_ROOT = True
    try:
        root = nuke.root()
        uri = os.environ.get(ENV_VAR, DEFAULT_CONFIG_URI) or DEFAULT_CONFIG_URI
        info = inspect_config(uri)
        choices = _build_role_and_cs_choices(info)
        dv_choices = _build_display_view_choices(info)
        defaults = _derive_config_defaults(info, choices)
        cfg_ver = "v{}.{}".format(info.get("config_major", 2), info.get("config_minor", 4))

        if root.knob("ociov2_tab") is None:
            root.addKnob(nuke.Tab_Knob("ociov2_tab", "OCIOv2 Color"))

        if root.knob("ociov2_preset") is None:
            k = nuke.Enumeration_Knob("ociov2_preset", "OCIO config", [p[0] for p in PRESET_CHOICES])
            k.setTooltip("Select a Nuke 17 Foundry OCIO config, OCIO 2.6 built-in ACES 2.1 config, or 'custom'.")
            root.addKnob(k)
            _set_enum_values(k, [p[0] for p in PRESET_CHOICES], _uri_to_preset_label(uri))

        if root.knob("ociov2_reload_btn") is None:
            k = nuke.PyScript_Knob(
                "ociov2_reload_btn",
                "Reload Config",
                "import ocionuke_v2; ocionuke_v2.config.apply_root_settings(force_reload=True, reset_to_config_defaults=True)",
            )
            k.clearFlag(nuke.STARTLINE)
            root.addKnob(k)

        if root.knob("ociov2_custom_config") is None:
            k = nuke.File_Knob("ociov2_custom_config", "custom OCIO config")
            root.addKnob(k)
            k.setValue("" if _uri_to_preset_label(uri) != "custom" else uri)
            k.setEnabled(root.knob("ociov2_preset").value() == "custom")

        if root.knob("ociov2_version") is None:
            k = nuke.Text_Knob("ociov2_version", "OCIO config Version", cfg_ver)
            root.addKnob(k)

        if root.knob("ociov2_config") is None:
            k = nuke.String_Knob("ociov2_config", "resolved URI")
            root.addKnob(k)
            k.setValue(uri)
            k.setVisible(False)

        if root.knob("ociov2_div2") is None:
            root.addKnob(nuke.Text_Knob("ociov2_div2", "default LUT settings"))

        if root.knob("ociov2_working_space") is None:
            k = nuke.Enumeration_Knob("ociov2_working_space", "working space", choices)
            root.addKnob(k)
            _set_enum_values(k, choices, defaults["working_space"])

        if root.knob("ociov2_thumbnails") is None:
            k = nuke.Enumeration_Knob("ociov2_thumbnails", "Thumbnails", dv_choices)
            root.addKnob(k)
            _set_enum_values(k, dv_choices, defaults["thumbnails"])

        if root.knob("ociov2_monitor_out") is None:
            k = nuke.Enumeration_Knob("ociov2_monitor_out", "Monitor Out", dv_choices)
            root.addKnob(k)
            _set_enum_values(k, dv_choices, defaults["monitor_out"])

        lut_defaults = [
            ("ociov2_lut_8bit", "8-bit files", defaults["lut_8bit"]),
            ("ociov2_lut_16bit", "16-bit files", defaults["lut_16bit"]),
            ("ociov2_lut_log", "log files", defaults["lut_log"]),
            ("ociov2_lut_float", "float files", defaults["lut_float"]),
        ]
        for kname, klabel, kdef in lut_defaults:
            if root.knob(kname) is None:
                k = nuke.Enumeration_Knob(kname, klabel, choices)
                root.addKnob(k)
                _set_enum_values(k, choices, kdef)

        if root.knob("ociov2_all_displays_in_viewer") is None:
            k = nuke.Boolean_Knob("ociov2_all_displays_in_viewer", "show all displays in Viewer menu")
            k.setFlag(nuke.STARTLINE)
            root.addKnob(k)
            k.setValue(False)
    finally:
        _UPDATING_ROOT = False


def apply_root_settings(force_reload=False, update_views_only=False, reset_to_config_defaults=False):
    """Sync Project Settings knobs -> $OCIO_V2, ViewerProcesses, and OCIOv2 nodes."""
    global _UPDATING_ROOT
    import nuke
    from . import viewer

    if _UPDATING_ROOT:
        return

    _UPDATING_ROOT = True
    try:
        root = nuke.root()
        uri = get_active_config_uri()
        os.environ[ENV_VAR] = uri
        if root.knob("ociov2_config"):
            root.knob("ociov2_config").setValue(uri)
        if root.knob("ociov2_custom_config") and root.knob("ociov2_preset"):
            root.knob("ociov2_custom_config").setEnabled(root.knob("ociov2_preset").value() == "custom")

        if force_reload:
            clear_cache()

        info = inspect_config(uri, force_reload=force_reload)
        if root.knob("ociov2_version"):
            root.knob("ociov2_version").setValue(
                "v{}.{}".format(info.get("config_major", 2), info.get("config_minor", 4))
            )

        choices = _build_role_and_cs_choices(info)
        dv_choices = _build_display_view_choices(info)
        defaults = _derive_config_defaults(info, choices)

        if not update_views_only:
            if root.knob("ociov2_working_space"):
                cur_ws = root.knob("ociov2_working_space").value()
                target_ws = defaults["working_space"] if (reset_to_config_defaults or cur_ws not in choices) else cur_ws
                _set_enum_values(root.knob("ociov2_working_space"), choices, target_ws)

            if root.knob("ociov2_thumbnails"):
                cur_th = root.knob("ociov2_thumbnails").value()
                target_th = defaults["thumbnails"] if (reset_to_config_defaults or cur_th not in dv_choices) else cur_th
                _set_enum_values(root.knob("ociov2_thumbnails"), dv_choices, target_th)

            if root.knob("ociov2_monitor_out"):
                cur_mo = root.knob("ociov2_monitor_out").value()
                target_mo = defaults["monitor_out"] if (reset_to_config_defaults or cur_mo not in dv_choices) else cur_mo
                _set_enum_values(root.knob("ociov2_monitor_out"), dv_choices, target_mo)

            lut_map = {
                "ociov2_lut_8bit": defaults["lut_8bit"],
                "ociov2_lut_16bit": defaults["lut_16bit"],
                "ociov2_lut_log": defaults["lut_log"],
                "ociov2_lut_float": defaults["lut_float"],
            }
            for kname, def_val in lut_map.items():
                k = root.knob(kname)
                if k:
                    cur = k.value()
                    target = def_val if (reset_to_config_defaults or cur not in choices) else cur
                    _set_enum_values(k, choices, target)

        active_disp = get_active_display(uri)
        active_view = get_active_view(uri)
        ws = get_working_space(uri)

        viewer.register_viewers(
            config_uri=uri,
            working_space=ws,
            active_display=active_disp,
            active_view=active_view,
            show_all_displays=show_all_displays_in_viewer(),
            set_default=True,
        )

        if not update_views_only:
            for cls in ("OCIOv2ColorSpace", "OCIOv2Display", "OCIOv2LookTransform", "OCIOv2NamedTransform"):
                for n in nuke.allNodes(cls, recurseGroups=True):
                    if not n.knob("config_path").value():
                        rk = n.knob("reload_config")
                        if rk:
                            rk.execute()
    finally:
        _UPDATING_ROOT = False


def on_root_knob_changed():
    if _UPDATING_ROOT:
        return
    try:
        import nuke
        k = nuke.thisKnob()
        if not k:
            return
        name = k.name()
        if name in ("ociov2_preset", "ociov2_custom_config"):
            apply_root_settings(force_reload=True, reset_to_config_defaults=True)
        elif name == "ociov2_working_space":
            apply_root_settings(force_reload=False, reset_to_config_defaults=False)
        elif name in ("ociov2_monitor_out", "ociov2_thumbnails", "ociov2_all_displays_in_viewer"):
            apply_root_settings(force_reload=False, update_views_only=True)
    except Exception as exc:
        try:
            import nuke
            nuke.tprint("[OCIOv2] Project Settings update error: {}".format(exc))
        except Exception:
            pass


def set_active_config(config_uri, working_space=None, refresh_viewers=True):
    global _UPDATING_ROOT
    uri = (config_uri or DEFAULT_CONFIG_URI).strip()
    os.environ[ENV_VAR] = uri
    clear_cache()
    info = inspect_config(uri, force_reload=True)
    try:
        import nuke
        ensure_root_knobs()
        _UPDATING_ROOT = True
        root = nuke.root()
        lbl = _uri_to_preset_label(uri)
        _set_enum_values(root.knob("ociov2_preset"), [p[0] for p in PRESET_CHOICES], lbl)
        if lbl == "custom":
            root.knob("ociov2_custom_config").setValue(uri)
            root.knob("ociov2_custom_config").setEnabled(True)
    except Exception:
        pass
    finally:
        _UPDATING_ROOT = False

    if refresh_viewers:
        apply_root_settings(force_reload=False, reset_to_config_defaults=True)
    return info
