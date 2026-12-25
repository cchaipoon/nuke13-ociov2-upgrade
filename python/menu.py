"""
Nuke 13.0v2 GUI menu hook (menu.py) — Native Nuke 17-style OCIOv2 UX.
"""

import os
import nuke

if os.environ.get("NUKE13_OCIOV2_DISABLE", "").strip().lower() not in ("1", "true", "yes"):
    import ocionuke_v2

    try:
        ocionuke_v2.config.ensure_root_knobs()
        ocionuke_v2.viewer.remove_legacy_viewers()
    except Exception:
        pass

    # 1. Image toolbar shortcuts: Read (OCIOv2) [Shift+R] and Write (OCIOv2) [Shift+W]
    nodes_toolbar = nuke.toolbar("Nodes")
    image_menu = nodes_toolbar.findItem("Image")
    if image_menu is not None:
        image_menu.addSeparator()
        image_menu.addCommand(
            "Read (OCIOv2)",
            "ocionuke_v2.io_helpers.create_read_ociov2()",
            "shift+r",
            icon="Read.png",
        )
        image_menu.addCommand(
            "Write (OCIOv2)",
            "ocionuke_v2.io_helpers.create_write_ociov2()",
            "shift+w",
            icon="Write.png",
        )

    # 2. Color -> OCIOv2 toolbar menu with native OCIO.png icon
    color_menu = nodes_toolbar.findItem("Color")
    if color_menu is None:
        color_menu = nodes_toolbar.addMenu("Color")

    ocio_v2_toolbar = color_menu.addMenu("OCIOv2", icon="OCIO.png")
    ocio_v2_toolbar.addCommand(
        "OCIOv2ColorSpace",
        "nuke.createNode('OCIOv2ColorSpace')",
        "alt+shift+c",
        icon="OCIO.png",
    )
    ocio_v2_toolbar.addCommand("OCIOv2Display", "nuke.createNode('OCIOv2Display')", icon="OCIO.png")
    ocio_v2_toolbar.addCommand("OCIOv2FileTransform", "nuke.createNode('OCIOv2FileTransform')", icon="OCIO.png")
    ocio_v2_toolbar.addCommand("OCIOv2LookTransform", "nuke.createNode('OCIOv2LookTransform')", icon="OCIO.png")
    ocio_v2_toolbar.addCommand("OCIOv2CDLTransform", "nuke.createNode('OCIOv2CDLTransform')", icon="OCIO.png")
    ocio_v2_toolbar.addCommand("OCIOv2NamedTransform", "nuke.createNode('OCIOv2NamedTransform')", icon="OCIO.png")

    # 3. Clean top-level OCIOv2 menu
    menubar = nuke.menu("Nuke")
    top_menu = menubar.addMenu("OCIOv2")
    top_menu.addCommand(
        "Project Color Settings (OCIOv2)...",
        "ocionuke_v2.panel.open_project_color_settings()",
    )
    top_menu.addSeparator()
    top_menu.addCommand(
        "Read (OCIOv2)",
        "ocionuke_v2.io_helpers.create_read_ociov2()",
        "shift+r",
        icon="Read.png",
    )
    top_menu.addCommand(
        "Write (OCIOv2)",
        "ocionuke_v2.io_helpers.create_write_ociov2()",
        "shift+w",
        icon="Write.png",
    )
    top_menu.addCommand(
        "Upgrade Selected Legacy Reads to OCIOv2",
        "ocionuke_v2.io_helpers.convert_selected_reads_to_ociov2()",
    )
    top_menu.addSeparator()
    top_menu.addCommand(
        "Convert Incoming Nuke 17 OCIO Nodes -> OCIOv2",
        "ocionuke_v2.exchange.convert_nuke17_nodes_in_script()",
    )
    top_menu.addCommand(
        "Export Script for Nuke 17 Client (.nk)...",
        "ocionuke_v2.exchange.export_script_for_nuke17()",
    )
    top_menu.addSeparator()
    top_menu.addCommand(
        "Switch Viewer to OCIOv2 (ACES 2.1 / 2.0)",
        "ocionuke_v2.config.apply_root_settings(force_reload=False)",
    )
    top_menu.addCommand(
        "Switch Viewer to Legacy Nuke 13 (sRGB / OCIO 1.1.1)",
        "ocionuke_v2.viewer.restore_legacy_viewers()",
    )
    top_menu.addSeparator()
    top_menu.addCommand(
        "Reload Config & Refresh Viewers",
        "ocionuke_v2.config.apply_root_settings(force_reload=True)",
    )
    top_menu.addCommand(
        "Validate Active Config (ociocheck)",
        "ocionuke_v2.panel.validate_active_config()",
    )
    top_menu.addCommand(
        "About OCIOv2 (OpenColorIO 2.6 / ACES 2.1)...",
        "ocionuke_v2.panel.show_about()",
    )
