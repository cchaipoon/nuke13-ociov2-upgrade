"""
Nuke 17-style OCIOv2 panels and quick actions.
"""

import os
import subprocess
from . import config


def open_project_color_settings():
    """Open Nuke's Project Settings panel directly so the artist can edit the OCIOv2 Color tab."""
    import nuke

    config.ensure_root_knobs()
    nuke.showSettings()


def show_config_manager():
    """Alias: open Project Settings (OCIOv2 Color tab) directly like native Nuke 17."""
    open_project_color_settings()


def validate_active_config():
    """Run ociocheck on the active OCIOv2 config and show the report."""
    import nuke

    uri = config.get_active_config_uri()
    exe = config.get_tool_path("ociocheck")
    env = config._build_tool_env()

    try:
        proc = subprocess.run(
            [exe, "--iconfig", uri],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            universal_newlines=True,
            env=env,
            check=False,
        )
        output = (proc.stdout or "") + "\n" + (proc.stderr or "")
        title = "ociocheck PASSED" if proc.returncode == 0 else "ociocheck REPORTED ISSUES"
        nuke.message("{} ({})\n\n{}".format(title, uri, output.strip()[:2500]))
    except Exception as exc:
        nuke.message("Could not run ociocheck:\n{}".format(exc))


def show_about():
    """Display active OCIOv2 runtime and config summary."""
    import nuke

    uri = config.get_active_config_uri()
    info = config.inspect_config(uri)
    nuke.message(
        "Nuke 13.0 OCIOv2 Upgrade (Nuke 17-style UI)\n"
        "----------------------------------------\n"
        "OpenColorIO Runtime: {}\n"
        "Active Config: {}\n"
        "Config Name: {}\n"
        "Config Version: {}.{}\n"
        "Working Space: {}\n"
        "Monitor Display: {}\n"
        "Default View: {}\n"
        "Active ColorSpaces: {}\n"
        "Named Transforms: {}\n"
        "Built-in Configs Available: {}\n\n"
        "Tip: Press 'S' -> 'OCIOv2 Color' tab to change config, working space, or monitor display live.".format(
            info.get("ocio_version", "?"),
            uri,
            info.get("config_name", ""),
            info.get("config_major", 2),
            info.get("config_minor", 0),
            config.get_working_space(uri),
            config.get_active_display(uri),
            config.get_active_view(uri),
            len(info.get("colorspaces", [])),
            len(info.get("named_transforms", [])),
            len(info.get("builtins", [])),
        )
    )
