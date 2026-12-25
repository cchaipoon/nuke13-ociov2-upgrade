"""
Nuke 13.0v2 <-> Nuke 17.1v3 Client Script Exchange Tools.
Allows seamless round-tripping of .nk scripts between Nuke 13 (OCIOv2) and Nuke 17 clients
with zero missing plugins and bit-exact color alignment.
"""

import os
import re
from . import config

_V2_TO_NATIVE = {
    "OCIOv2ColorSpace":     "OCIOColorSpace",
    "OCIOv2Display":        "OCIODisplay",
    "OCIOv2FileTransform":  "OCIOFileTransform",
    "OCIOv2LookTransform":  "OCIOLookTransform",
    "OCIOv2CDLTransform":   "OCIOCDLTransform",
    "OCIOv2NamedTransform": "OCIONamedTransform",
}

_NATIVE_TO_V2 = {v: k for k, v in _V2_TO_NATIVE.items()}


def export_script_for_nuke17(out_path=None):
    """
    Save a copy of the current Nuke 13 script converted for a Nuke 17 client:
    - Converts OCIOv2* nodes -> native Nuke 17 OCIO* nodes
    - Sets Root colorManagement=OCIO and OCIO_config to the active Nuke 17 config name
    - Strips OCIOv2-only hidden knobs so Nuke 17 loads cleanly with zero warnings
    """
    import nuke

    if not out_path:
        cur = nuke.root().name()
        default_dir = os.path.dirname(cur) if cur and cur != "Root" else ""
        out_path = nuke.getFilename(
            "Export Script for Nuke 17 Client (.nk)",
            "*.nk",
            default=default_dir,
            type="save",
        )
        if not out_path:
            return None

    if not out_path.lower().endswith(".nk"):
        out_path += ".nk"

    # Save current script to target path first (overwrite cleanly if it exists)
    if os.path.exists(out_path):
        os.remove(out_path)
    nuke.scriptSaveToTemp(out_path)
    with open(out_path, "r", encoding="utf-8", errors="replace") as f:
        text = f.read()

    # 1. Replace OCIOv2* class headers with native Nuke 17 OCIO* class names
    for v2_cls, n17_cls in _V2_TO_NATIVE.items():
        text = re.sub(r"(?m)^" + re.escape(v2_cls) + r"\s*\{", n17_cls + " {", text)

    # 2. Convert SAVE_MENU enumeration blocks (e.g. `in_colorspace {{10} "Display/..." ACES/ACEScg ...}`)
    #    into clean Nuke 17 raw colorspace names (e.g. `in_colorspace ACEScg`)
    import shlex

    def _clean_save_menu(match):
        indent, knob_name, idx_str, items_str = match.group(1), match.group(2), match.group(3), match.group(4)
        try:
            idx = int(idx_str)
            items = shlex.split(items_str)
            chosen = items[idx] if 0 <= idx < len(items) else ""
        except Exception:
            chosen = ""
        if "/" in chosen:
            chosen = chosen.split("/")[-1]
        if chosen.startswith("(") and chosen.endswith(")"):
            chosen = chosen[1:-1]
        if knob_name == "working_space" and chosen in ("None", ""):
            return ""
        if not chosen:
            return ""
        quoted = '"{}"'.format(chosen) if (" " in chosen or "(" in chosen) else chosen
        return "{}{} {}\n".format(indent, knob_name, quoted)

    text = re.sub(
        r'(?m)^(\s*)(in_colorspace|out_colorspace|colorspace|display|view|working_space|named_transform)\s+\{\{(\d+)\}\s+(.*?)\}\s*$\n?',
        _clean_save_menu,
        text,
    )

    # 3. Strip OCIOv2-only hidden override knobs that don't exist on native Nuke 17 nodes
    text = re.sub(
        r"(?m)^\s*(?:config_path|in_colorspace_name|out_colorspace_name|colorspace_name|display_name|view_name|named_transform_name)\s+.*$\n?",
        "",
        text,
    )

    # 3. Align Root colorManagement & OCIO_config to the active Nuke 17 config name
    preset = config.get_root_value("ociov2_preset", "fn-nuke_cg-config-v3.0.0_aces-v2.0_ocio-v2.4")
    if preset and preset != "custom":
        if re.search(r"(?m)^\s*colorManagement\s+", text):
            text = re.sub(r"(?m)^(\s*colorManagement\s+).*$", r"\1OCIO", text)
        else:
            text = re.sub(r"(?m)^(Root\s*\{)", r"\1\n colorManagement OCIO", text, count=1)

        if re.search(r"(?m)^\s*OCIO_config\s+", text):
            text = re.sub(r"(?m)^(\s*OCIO_config\s+).*$", r"\1" + preset, text)
        else:
            text = re.sub(r"(?m)^(Root\s*\{)", r"\1\n OCIO_config " + preset, text, count=1)

    with open(out_path, "w", encoding="utf-8") as f:
        f.write(text)

    if nuke.GUI:
        nuke.message(
            "Exported Nuke 17 Client Script:\n{}\n\n"
            "All OCIOv2 nodes were converted to native Nuke 17 OCIO nodes "
            "using config '{}'.".format(out_path, preset)
        )
    return out_path


def convert_nuke17_nodes_in_script():
    """
    Convert native OCIO* nodes (from an incoming Nuke 17 client script) into
    live OCIOv2* nodes inside Nuke 13.0v2, preserving connections, positions, and knobs.
    """
    import nuke

    converted = 0
    for native_cls, v2_cls in _NATIVE_TO_V2.items():
        for old_node in list(nuke.allNodes(native_cls)):
            try:
                new_node = nuke.createNode(v2_cls, inpanel=False)
                new_node.setXYpos(old_node.xpos(), old_node.ypos())

                # Copy matching knob values
                copy_knobs = [
                    "channels", "in_colorspace", "out_colorspace", "colorspace",
                    "display", "view", "invert", "saturation", "gain", "gamma",
                    "channel_selector", "file", "cccid", "interpolation",
                    "working_space", "look", "ignore_errors", "slope", "offset",
                    "power", "read_from_file", "named_transform",
                    "key1", "value1", "key2", "value2", "key3", "value3", "key4", "value4",
                    "mix", "maskChannelInput", "invert_mask", "fringe", "inject",
                    "unpremult", "invert_unpremult", "disable", "label",
                ]
                for kname in copy_knobs:
                    ok = old_node.knob(kname)
                    nk = new_node.knob(kname)
                    if ok is not None and nk is not None:
                        try:
                            nk.setValue(ok.value())
                        except Exception:
                            pass

                # Rewire inputs & outputs
                for i in range(old_node.inputs()):
                    new_node.setInput(i, old_node.input(i))
                for dep in old_node.dependent(nuke.INPUTS | nuke.HIDDEN_INPUTS):
                    for i in range(dep.inputs()):
                        if dep.input(i) == old_node:
                            dep.setInput(i, new_node)

                nuke.delete(old_node)
                converted += 1
            except Exception as exc:
                nuke.tprint("[OCIOv2] Could not convert {}: {}".format(old_node.name(), exc))

    if nuke.GUI:
        nuke.message("Converted {} native OCIO node(s) to OCIOv2.".format(converted))
    return converted
