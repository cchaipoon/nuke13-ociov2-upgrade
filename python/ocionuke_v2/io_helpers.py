"""
Native Nuke 17-style single-node ReadOCIOv2 and WriteOCIOv2 Group builders,
plus legacy Read upgrade helper.
"""

import os
from . import config

_READ_KC_CODE = """
import nuke, ocionuke_v2
n = nuke.thisNode()
k = nuke.thisKnob()
if k:
    name = k.name()
    if name == "file":
        fp = k.value()
        if fp:
            cs = ocionuke_v2.config.parse_colorspace_from_filepath(fp)
            if cs and n.knob("input_transform"):
                vals = list(n.knob("input_transform").values())
                for v in vals:
                    if v == cs or v.endswith("/" + cs):
                        n.knob("input_transform").setValue(v)
                        break
            with n:
                cs_node = nuke.toNode("OCIOv2_In")
                if cs_node and cs:
                    cs_node.knob("in_colorspace_name").setValue(cs)
    elif name == "input_transform":
        val = k.value()
        raw_cs = val.split("/")[-1] if "/" in val else val
        with n:
            cs_node = nuke.toNode("OCIOv2_In")
            if cs_node:
                cs_node.knob("in_colorspace_name").setValue(raw_cs)
    elif name == "raw":
        with n:
            sw = nuke.toNode("RawSwitch")
            if sw:
                sw.knob("which").setValue(1 if k.value() else 0)
""".strip()

_WRITE_KC_CODE = """
import nuke, ocionuke_v2
n = nuke.thisNode()
k = nuke.thisKnob()
if k:
    name = k.name()
    if name == "file":
        fp = (k.value() or "").lower()
        ext = fp.rsplit(".", 1)[-1] if "." in fp else ""
        if ext in ("mov", "mp4", "png", "jpg", "jpeg", "tif", "tiff"):
            n.knob("transform_mode").setValue("Display / View (Bake)")
        elif ext in ("exr", "hdr"):
            n.knob("transform_mode").setValue("ColorSpace")
    if name in ("transform_mode", "file"):
        mode = n.knob("transform_mode").value()
        is_cs = (mode == "ColorSpace")
        is_disp = (mode == "Display / View (Bake)")
        n.knob("output_transform").setVisible(is_cs)
        n.knob("display").setVisible(is_disp)
        n.knob("view").setVisible(is_disp)
        with n:
            sw = nuke.toNode("ModeSwitch")
            if sw:
                sw.knob("which").setValue(0 if is_cs else (1 if is_disp else 2))
    elif name == "output_transform":
        val = k.value()
        raw_cs = val.split("/")[-1] if "/" in val else val
        with n:
            cs_node = nuke.toNode("OCIOv2_Out")
            if cs_node:
                cs_node.knob("out_colorspace_name").setValue(raw_cs)
    elif name == "display":
        disp = k.value()
        info = ocionuke_v2.config.inspect_config()
        views = []
        for d in info.get("displays", []):
            if d.get("name") == disp:
                views = list(d.get("views", []))
                break
        if views and n.knob("view"):
            n.knob("view").setValues(views)
            n.knob("view").setValue(views[0])
        with n:
            dn = nuke.toNode("OCIOv2_Disp")
            if dn:
                dn.knob("display_name").setValue(disp)
                if views:
                    dn.knob("view_name").setValue(views[0])
    elif name == "view":
        with n:
            dn = nuke.toNode("OCIOv2_Disp")
            if dn:
                dn.knob("view_name").setValue(k.value())
""".strip()


def _find_menu_match(entries, raw_name):
    for e in entries:
        if e == raw_name or e.endswith("/" + raw_name):
            return e
    return entries[0] if entries else raw_name


def create_read_ociov2(filepath=None):
    """
    Create a single native-looking ReadOCIOv2 Group node (Shift+R) that mimics
    Nuke 17's native OCIO v2 Read node.
    """
    import nuke

    if filepath is None and nuke.GUI:
        filepath = nuke.getClipname("Read (OCIOv2)")
        if not filepath:
            return None

    uri = config.get_active_config_uri()
    ws = config.get_working_space(uri)
    entries, _ = config.get_cascading_colorspace_menu(uri)
    detected_cs = config.parse_colorspace_from_filepath(filepath, uri) if filepath else ws

    grp = nuke.createNode("Group", inpanel=False)
    grp.setName("ReadOCIOv2_1")
    grp.knob("tile_color").setValue(0xA08850FF)  # Nuke Read tan/gold

    with grp:
        rd = nuke.nodes.Read(name="InternalRead")
        rd.knob("raw").setValue(True)
        if filepath:
            rd.knob("file").fromUserText(filepath)

        cs = nuke.nodes.OCIOv2ColorSpace(name="OCIOv2_In", inputs=[rd])
        cs.knob("in_colorspace_name").setValue(detected_cs or ws)
        cs.knob("out_colorspace_name").setValue(ws)

        sw = nuke.nodes.Switch(name="RawSwitch", inputs=[cs, rd])
        sw.knob("which").setValue(0)

        nuke.nodes.Output(name="Output1", inputs=[sw])

    # Expose clean Nuke 17-style Read UI on the Group
    tab = nuke.Tab_Knob("read_tab", "Read (OCIOv2)")
    grp.addKnob(tab)

    for kname in ("file", "format", "first", "before", "last", "after", "frame_mode", "origfirst", "origlast", "on_error", "reload"):
        lk = nuke.Link_Knob(kname)
        lk.makeLink("InternalRead", kname)
        if kname in ("before", "last", "after", "origlast", "reload"):
            lk.clearFlag(nuke.STARTLINE)
        grp.addKnob(lk)

    k_in = nuke.CascadingEnumeration_Knob("input_transform", "Input Transform", entries or [ws])
    k_in.setFlag(nuke.STARTLINE)
    k_in.setTooltip("OCIO v2 input color space (auto-detected via OCIO v2 File Rules / Nuke 17 defaults).")
    grp.addKnob(k_in)
    match_in = _find_menu_match(entries, detected_cs or ws)
    if entries and match_in in entries:
        k_in.setValue(entries.index(match_in))
    else:
        k_in.setValue(match_in)

    lk_premult = nuke.Link_Knob("premultiplied")
    lk_premult.makeLink("InternalRead", "premultiplied")
    lk_premult.clearFlag(nuke.STARTLINE)
    grp.addKnob(lk_premult)

    k_raw = nuke.Boolean_Knob("raw", "Raw Data")
    k_raw.setValue(False)
    k_raw.clearFlag(nuke.STARTLINE)
    k_raw.setTooltip("Bypass OCIOv2 color conversion (for data passes, mattes, normal/depth maps).")
    grp.addKnob(k_raw)

    lk_alpha = nuke.Link_Knob("auto_alpha")
    lk_alpha.makeLink("InternalRead", "auto_alpha")
    lk_alpha.clearFlag(nuke.STARTLINE)
    grp.addKnob(lk_alpha)

    grp.knob("knobChanged").setValue(_READ_KC_CODE)
    grp.knob("label").setValue(
        "[file tail [value file]]\n([if {[value raw]} {return \"raw\"} {return [lindex [split [value input_transform] /] end]}])"
    )
    if nuke.GUI:
        grp.showControlPanel()
    return grp


def create_write_ociov2():
    """
    Create a single native-looking WriteOCIOv2 Group node (Shift+W) that mimics
    Nuke 17's native OCIO v2 Write node (supports ColorSpace, Display/View Bake, and Raw).
    """
    import nuke

    uri = config.get_active_config_uri()
    info = config.inspect_config(uri)
    ws = config.get_working_space(uri)
    entries, _ = config.get_cascading_colorspace_menu(uri)
    displays = [d["name"] for d in info.get("displays", []) if d.get("name")] or ["sRGB - Display"]
    def_disp = config.get_active_display(uri) or displays[0]
    def_views = []
    for d in info.get("displays", []):
        if d.get("name") == def_disp:
            def_views = list(d.get("views", []))
            break
    def_view = config.get_active_view(uri) or (def_views[0] if def_views else "")

    sel = nuke.selectedNodes()
    upstream = sel[0] if sel else None

    grp = nuke.createNode("Group", inpanel=False)
    grp.setName("WriteOCIOv2_1")
    grp.knob("tile_color").setValue(0xC08050FF)  # Nuke Write amber

    with grp:
        inp = nuke.nodes.Input(name="Input1")

        cs = nuke.nodes.OCIOv2ColorSpace(name="OCIOv2_Out", inputs=[inp])
        cs.knob("in_colorspace_name").setValue(ws)
        cs.knob("out_colorspace_name").setValue(ws)

        disp = nuke.nodes.OCIOv2Display(name="OCIOv2_Disp", inputs=[inp])
        disp.knob("colorspace_name").setValue(ws)
        disp.knob("display_name").setValue(def_disp)
        disp.knob("view_name").setValue(def_view)

        sw = nuke.nodes.Switch(name="ModeSwitch", inputs=[cs, disp, inp])
        sw.knob("which").setValue(0)

        wr = nuke.nodes.Write(name="InternalWrite", inputs=[sw])
        wr.knob("raw").setValue(True)

        nuke.nodes.Output(name="Output1", inputs=[wr])

    if upstream:
        grp.setInput(0, upstream)

    tab = nuke.Tab_Knob("write_tab", "Write (OCIOv2)")
    grp.addKnob(tab)

    for kname in ("channels", "file", "file_type", "create_directories"):
        lk = nuke.Link_Knob(kname)
        lk.makeLink("InternalWrite", kname)
        grp.addKnob(lk)

    grp.addKnob(nuke.Text_Knob("ocio_div", "OCIOv2 Output Transform"))

    k_mode = nuke.Enumeration_Knob(
        "transform_mode",
        "transform type",
        ["ColorSpace", "Display / View (Bake)", "Raw Data"],
    )
    k_mode.setValue("ColorSpace")
    grp.addKnob(k_mode)

    k_out = nuke.CascadingEnumeration_Knob("output_transform", "Output Transform", entries or [ws])
    grp.addKnob(k_out)
    match_out = _find_menu_match(entries, ws)
    if entries and match_out in entries:
        k_out.setValue(entries.index(match_out))
    else:
        k_out.setValue(match_out)

    k_disp = nuke.Enumeration_Knob("display", "display", displays)
    k_disp.setValue(def_disp)
    k_disp.setVisible(False)
    grp.addKnob(k_disp)

    k_view = nuke.Enumeration_Knob("view", "view", def_views or [def_view])
    if def_view in (def_views or []):
        k_view.setValue(def_view)
    k_view.setVisible(False)
    grp.addKnob(k_view)

    k_render = nuke.PyScript_Knob(
        "render_btn",
        "Render",
        "import nuke\nn = nuke.thisNode()\nwith n:\n    w = nuke.toNode('InternalWrite')\n    nuke.execute(w, int(nuke.root()['first_frame'].value()), int(nuke.root()['last_frame'].value()))\n",
    )
    k_render.setFlag(nuke.STARTLINE)
    grp.addKnob(k_render)

    grp.knob("knobChanged").setValue(_WRITE_KC_CODE)
    grp.knob("label").setValue(
        "[file tail [value file]]\n[if {[value transform_mode] == \"ColorSpace\"} {return [lindex [split [value output_transform] /] end]} elseif {[value transform_mode] == \"Raw Data\"} {return \"raw\"} {return \"[value view]\"}]"
    )
    if nuke.GUI:
        grp.showControlPanel()
    return grp


# Keep compatibility aliases
create_ocio_v2_read = create_read_ociov2
create_ocio_v2_write = create_write_ociov2


def convert_selected_reads_to_ociov2():
    """Upgrade selected legacy Read nodes to raw=True + OCIOv2ColorSpace."""
    import nuke

    uri = config.get_active_config_uri()
    working_space = config.get_working_space(uri)
    converted = 0

    for node in nuke.selectedNodes("Read"):
        filepath = node.knob("file").value()
        detected_cs = config.parse_colorspace_from_filepath(filepath, uri) if filepath else working_space

        node.knob("raw").setValue(True)
        dependents = node.dependent(nuke.INPUTS | nuke.HIDDEN_INPUTS)

        cs_node = nuke.nodes.OCIOv2ColorSpace()
        cs_node.setXYpos(node.xpos(), node.ypos() + 90)
        cs_node.setInput(0, node)
        cs_node.knob("in_colorspace_name").setValue(detected_cs or working_space)
        cs_node.knob("out_colorspace_name").setValue(working_space)

        for dep in dependents:
            for i in range(dep.inputs()):
                if dep.input(i) == node:
                    dep.setInput(i, cs_node)
        converted += 1

    return converted
