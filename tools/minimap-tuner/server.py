#!/usr/bin/env python3
"""Loopback-only Karta portrait minimap aspect-ratio tuner server (stdlib only)."""
import argparse
import json
import math
import os
import tempfile
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent

STATIC_FILES = {
    "/": ("index.html", "text/html; charset=utf-8"),
    "/index.html": ("index.html", "text/html; charset=utf-8"),
    "/style.css": ("style.css", "text/css; charset=utf-8"),
    "/app.mjs": ("app.mjs", "text/javascript; charset=utf-8"),
    "/model.mjs": ("model.mjs", "text/javascript; charset=utf-8"),
}

CONFIG_BOUNDS = {
    "aspectRatio": (0.45, 1.65),
    "expandedBaseW": (80.0, 280.0),
    "compactBaseW": (56.0, 200.0),
    "baseGapExpanded": (4.0, 32.0),
    "baseGapCompact": (2.0, 24.0),
    "padXExpanded": (8.0, 48.0),
    "padXCompact": (6.0, 36.0),
    "previewInsetExpanded": (1.0, 14.0),
    "previewInsetCompact": (1.0, 10.0),
    "labelStripExpanded": (14.0, 42.0),
    "labelStripCompact": (12.0, 34.0),
    "maxPanelWExpandedRatio": (0.45, 0.98),
    "maxPanelHDesktopRatio": (0.40, 0.95),
    "maxPanelHFocusedRatio": (0.40, 0.95),
    "compactMaxPanelWRatio": (0.25, 0.90),
    "compactMaxPanelHRatio": (0.20, 0.85),
}

VALID_ASPECT_TARGETS = {"card", "preview"}
VALID_MODES = {"DesktopCenter", "OverviewFocused", "OverviewCompact"}
VALID_GRIDS = {"grid-4x3", "grid-3x2", "grid-5x3", "grid-2x2", "grid-1x4"}
VALID_BACKDROPS = {"light-desktop", "dark-aurora", "overview-dim"}
VALID_STAGE_MODES = {"native", "sim"}
VALID_SIM_RES = {"1440x2560", "1080x1920", "2560x1440"}


def _is_finite_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def validate_payload(payload):
    if not isinstance(payload, dict) or payload.get("schema_version") != 1:
        raise ValueError("Invalid schema_version")

    raw_cfg = payload.get("portrait_config")
    if not isinstance(raw_cfg, dict):
        raise ValueError("Missing portrait_config")

    aspect_target = raw_cfg.get("aspectTarget")
    if aspect_target not in VALID_ASPECT_TARGETS:
        raise ValueError("Invalid aspectTarget")

    show_summary = raw_cfg.get("showSummaryCount")
    if type(show_summary) is not int or show_summary not in (1, 2):
        raise ValueError("Invalid showSummaryCount")

    clean_cfg = {
        "aspectTarget": aspect_target,
        "showSummaryCount": show_summary,
    }
    for key, (lo, hi) in CONFIG_BOUNDS.items():
        val = raw_cfg.get(key)
        if not _is_finite_number(val) or not (lo <= float(val) <= hi):
            raise ValueError(f"Invalid {key}")
        clean_cfg[key] = round(float(val), 4)

    raw_preview = payload.get("preview")
    if not isinstance(raw_preview, dict):
        raw_preview = {}

    mode = raw_preview.get("mode", "DesktopCenter")
    if mode not in VALID_MODES:
        raise ValueError("Invalid preview.mode")

    grid_preset = raw_preview.get("gridPreset", "grid-4x3")
    if grid_preset not in VALID_GRIDS:
        raise ValueError("Invalid preview.gridPreset")

    backdrop = raw_preview.get("backdrop", "light-desktop")
    if backdrop not in VALID_BACKDROPS:
        raise ValueError("Invalid preview.backdrop")

    stage_mode = raw_preview.get("stageMode", "native")
    if stage_mode not in VALID_STAGE_MODES:
        raise ValueError("Invalid preview.stageMode")

    sim_res = raw_preview.get("simResolution", "1440x2560")
    if sim_res not in VALID_SIM_RES:
        raise ValueError("Invalid preview.simResolution")

    focus_weight = raw_preview.get("focusWeight", 1.0)
    if not _is_finite_number(focus_weight) or not (0.0 <= float(focus_weight) <= 1.0):
        raise ValueError("Invalid preview.focusWeight")

    preset_id = payload.get("preset_id", "custom")
    if not isinstance(preset_id, str) or len(preset_id) > 64:
        raise ValueError("Invalid preset_id")

    result = {
        "schema_version": 1,
        "tool": "karta-minimap-tuner",
        "preset_id": preset_id,
        "portrait_config": clean_cfg,
        "preview": {
            "mode": mode,
            "gridPreset": grid_preset,
            "backdrop": backdrop,
            "stageMode": stage_mode,
            "simResolution": sim_res,
            "focusWeight": round(float(focus_weight), 3),
        },
    }

    ref = payload.get("computed_reference_1440x2560")
    if isinstance(ref, dict):
        clean_ref = {}
        for section_name in ("desktopCenter", "overviewCompact"):
            section = ref.get(section_name)
            if isinstance(section, dict):
                clean_section = {}
                for k, v in section.items():
                    if isinstance(k, str) and len(k) <= 40 and _is_finite_number(v):
                        clean_section[k] = round(float(v), 4)
                if clean_section:
                    clean_ref[section_name] = clean_section
        if clean_ref:
            result["computed_reference_1440x2560"] = clean_ref

    return result


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        return

    def reply(self, code, data, mime="application/json; charset=utf-8"):
        if not isinstance(data, bytes):
            data = json.dumps(data, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def allowed_origin(self):
        port = self.server.server_port
        bind_host = self.server.bind_host
        hosts = {f"127.0.0.1:{port}", f"localhost:{port}", f"[::1]:{port}"}
        if bind_host:
            hosts.add(f"{bind_host}:{port}")
        host = self.headers.get("Host")
        if host not in hosts:
            return False
        origin = self.headers.get("Origin")
        if origin is not None and origin not in {f"http://{h}" for h in hosts}:
            return False
        return True

    def do_GET(self):
        if not self.allowed_origin():
            return self.reply(403, {"error": "Local origin required"})
        path = self.path.split("?", 1)[0]
        if path == "/api/saved":
            try:
                raw = self.server.state_file.read_text(encoding="utf-8")
                return self.reply(200, json.loads(raw))
            except FileNotFoundError:
                return self.reply(200, None)
            except (ValueError, OSError):
                return self.reply(500, {"error": "Cannot read saved parameters"})

        if path not in STATIC_FILES:
            return self.reply(404, {"error": "Not found"})
        filename, mime = STATIC_FILES[path]
        target = (ROOT / filename).resolve()
        if target.parent != ROOT:
            return self.reply(403, {"error": "Forbidden"})
        return self.reply(200, target.read_bytes(), mime)

    def do_POST(self):
        if not self.allowed_origin():
            return self.reply(403, {"error": "Local origin required"})
        path = self.path.split("?", 1)[0]
        if path != "/api/save":
            return self.reply(404, {"error": "Not found"})
        try:
            size = int(self.headers.get("Content-Length", "0"))
            content_type = (self.headers.get("Content-Type") or "").split(";", 1)[0].strip().lower()
            if not (0 < size <= 32768) or content_type != "application/json":
                raise ValueError("Invalid request headers or payload size")
            parsed = json.loads(self.rfile.read(size).decode("utf-8"))
            data = validate_payload(parsed)
            data["saved_at"] = datetime.now(timezone.utc).isoformat()
        except (ValueError, KeyError, TypeError, UnicodeDecodeError) as exc:
            return self.reply(400, {"error": f"Invalid parameters: {exc}"})

        tmp_name = None
        try:
            self.server.state_file.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(
                mode="w",
                dir=self.server.state_file.parent,
                delete=False,
                encoding="utf-8",
            ) as handle:
                tmp_name = handle.name
                json.dump(data, handle, ensure_ascii=False, indent=2)
                handle.write("\n")
            os.replace(tmp_name, self.server.state_file)
            return self.reply(200, data)
        except OSError:
            if tmp_name:
                Path(tmp_name).unlink(missing_ok=True)
            return self.reply(500, {"error": "Cannot save parameters"})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1", help="Bind address (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8766, help="Listen port (default: 8766)")
    parser.add_argument(
        "--state-file",
        type=Path,
        default=ROOT / "final-ratios.json",
        help="Path for saved parameters (override for isolated testing)",
    )
    args = parser.parse_args()
    server = ThreadingHTTPServer((args.host, args.port), Handler)
    server.bind_host = args.host
    server.state_file = args.state_file.resolve()
    print(
        f"Karta 竖屏 Minimap 比例调节台：http://{args.host}:{server.server_port}\n"
        f"保存位置：{server.state_file}",
        flush=True,
    )
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        server.server_close()


if __name__ == "__main__":
    main()
