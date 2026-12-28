# SPDX-License-Identifier: GPL-3.0-or-later
"""Where the things are that this repository can't contain: the game's data, Kickstart ROMs, Workbench
disks and the emulator. Set them in local.cfg (see local.cfg.example) or as environment variables."""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
settings = {}
if (ROOT / "local.cfg").exists():
    for line in (ROOT / "local.cfg").read_text().splitlines():
        name, sign, value = line.partition("=")
        if sign and not line.startswith("#"):
            settings[name.strip()] = value.strip()


def get(name, default):
    return Path(os.environ.get(name) or settings.get(name) or default).expanduser()


DATA = get("SHOCK_DATA", ROOT / "data")         # the PC CD version's data files, and SAVGAM00.DAT to SAVGAM07.DAT
LOGS_FROM = get("SHOCK_LOGS", DATA)             # has CITALOG.RES and CITBARK.RES
GRID_SAVES = get("SHOCK_GRID_SAVES", ROOT / "data/grid")        # SAVGAM00.DAT has a grid puzzle in a side panel
LEVER_SAVES = get("SHOCK_LEVER_SAVES", ROOT / "data/lever")     # SAVGAM07.DAT is in front of level 2's lever
FSUAE = get("FSUAE", "/Applications/FS-UAE.app/Contents/MacOS/fs-uae")
KICK = {"3.0": get("KICKSTART_30", ROOT / "data/kick30.rom"), "3.1": get("KICKSTART_31", ROOT / "data/kick31.rom")}
WORKBENCH = {"3.0": get("WORKBENCH_30", ROOT / "data/wb30.adf"), "3.1": get("WORKBENCH_31", ROOT / "data/wb31.adf")}
