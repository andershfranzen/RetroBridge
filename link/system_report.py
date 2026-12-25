"""Bounded parser for the paired XP system panel and standalone exports."""

import os
import stat
import time

LIMIT = 524288
SCHEMA = {
    "system": ("metric", "value"),
    "disks": ("drive", "total_mib", "available_mib"),
    "registry": ("key", "name", "type", "value"),
    "tasks": ("pid", "parent_pid", "threads", "image"),
    "services": ("name", "display_name", "state", "pid"),
    "devices": ("problem", "category", "description", "service"),
    "drivers": ("description", "provider", "version", "date"),
    "software": ("name", "version", "publisher", "scope"),
    "unavailable": ("section",),
}
STATES = (
    "unknown",
    "stopped",
    "starting",
    "stopping",
    "running",
    "resuming",
    "pausing",
    "paused",
)
SETTINGS = {
    "menu_delay_ms": (0, 1000),
    "keyboard_delay": (0, 3),
    "keyboard_speed": (0, 31),
    "drag_full_windows": (0, 1),
    "ShowInfoTip": (0, 2),
    "TaskbarAnimations": (0, 2),
    "Spooler_start": (2, 3),
    "Themes_start": (2, 3),
}
PANELS = (
    "task_manager",
    "registry_editor",
    "command_prompt",
    "control_panel",
    "services",
    "device_manager",
    "event_viewer",
    "system_properties",
    "programs",
    "disk_manager",
    "date_time",
    "display",
)


def parse(raw):
    if not 0 < len(raw) <= LIMIT or len(raw) % 2:
        raise ValueError("Invalid system report length")
    lines = raw.decode("utf-16le").split("\n")
    if lines[0] != "RB-SYSTEM-1" or lines[-2:] != ["END", ""] or len(lines) > 9000:
        raise ValueError("Incomplete or unsupported XP system report")
    data = {k: [] for k in SCHEMA}
    for line in lines[1:-2]:
        section, *fields = line.split("\t")
        if (
            section not in SCHEMA
            or len(fields) != len(SCHEMA[section])
            or len(line) > 4096
        ):
            raise ValueError("Invalid XP report row")
        row = dict(zip(SCHEMA[section], fields))
        for key, val in row.items():
            if key in (
                "pid",
                "parent_pid",
                "threads",
                "total_mib",
                "available_mib",
                "state",
                "problem",
            ) or (
                key == "value"
                and (section == "system" or row.get("type") == "REG_DWORD")
            ):
                if key == "problem" and not val:
                    row[key] = None
                    continue
                if (
                    not val.isascii()
                    or not val.isdecimal()
                    or len(val) > 10
                    or int(val) > 4294967295
                ):
                    raise ValueError("Invalid XP counter")
                row[key] = int(val)
        if section == "services":
            state = row["state"]
            row["state"] = STATES[state] if state < len(STATES) else "unknown"
        data[section].append(row)
    for disk in data["disks"]:
        total = disk["total_mib"]
        disk["used_mib"] = total - disk["available_mib"]
        disk["used_percent"] = (
            round(100 * disk["used_mib"] / total, 1) if total else None
        )
    return data


def export(folder):
    if folder.is_symlink():
        raise ValueError("Expected the original transfer directory")
    with open(
        folder / "RetroBridge-System.rbs",
        "rb",
        opener=lambda p, f: os.open(p, f | os.O_NOFOLLOW | os.O_NONBLOCK),
    ) as src:
        st = os.fstat(src.fileno())
        if not stat.S_ISREG(st.st_mode):
            raise ValueError("Expected a regular export file")
        return parse(src.read(LIMIT + 1)), int(st.st_mtime)


def live(agent, section="overview"):
    pages = (
        "tasks",
        "services",
        "devices",
        "registry",
        "system",
        "disks",
        "software",
        "drivers",
    )
    op = (
        24 + pages.index(section)
        if section in pages and getattr(agent, "section_reads", False)
        else 20
    )
    with agent.channel(op) as s:
        if agent.num(s) != 0:
            raise RuntimeError(
                "System report unavailable. Use the Community 0.3 XP connector."
            )
        size = agent.num(s)
        if not 0 < size <= LIMIT:
            raise ValueError("Invalid XP report size")
        return parse(agent.read(s, size)), int(time.time())


def select(data, section, query, offset, limit):
    if section == "overview":
        return dict(
            metrics={r["metric"]: r["value"] for r in data["system"]},
            disks=data["disks"],
            tasks=len(data["tasks"]),
            services=len(data["services"]),
            running_services=sum(s["state"] == "running" for s in data["services"]),
            devices=len(data["devices"]),
            installed_programs=len(data["software"]),
            driver_records=len(data["drivers"]),
            device_problems=sum(bool(d["problem"]) for d in data["devices"]),
        )
    rows = data[section]
    if query:
        rows = [
            r
            for r in rows
            if any(query.casefold() in str(v).casefold() for v in r.values())
        ]
    page = rows[offset : offset + limit]
    return dict(
        total=len(rows),
        items=page,
        next_offset=offset + limit if len(rows) > offset + limit else None,
    )


def proposal(folder, values):
    """Replace only the named unsigned proposal, never follow an XP-created link."""
    import struct
    import tempfile

    if folder.is_symlink() or not folder.is_dir():
        raise ValueError("Expected the original transfer directory")
    with tempfile.NamedTemporaryFile(dir=folder, delete=False) as out:
        out.write(struct.pack("<4sIII", b"RBR1", *values))
    try:
        os.replace(out.name, folder / "RetroBridge-Request.rbr")
    finally:
        if os.path.exists(out.name):
            os.unlink(out.name)
