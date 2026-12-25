"""
Render job: a garment document rendered by the real desktop renderer (2026-12-04).

The desktop application is the renderer (OpenGL); there is no second rendering implementation here. The job runs
    clo3d_desktop --project <document> --wait-fit --smoke-frames N --view3d --collapse-studio --render <png>
which builds the document's garment through the C++ engine path, fits it, applies the document's scene settings
(camera, background, light) and writes the 3D scene region only. The PNG is verified (signature, IHDR size, SHA-256)
before success is reported.

Safety: outputs go only into the render directory (CLO3D_RENDER_DIR, default <repo>/renders); the file name is
sanitised. The process is killed on cancellation or timeout. Without an OpenGL context (e.g. a headless server) the
desktop cannot start and the job FAILS with the process output; nothing is fabricated.
"""
import asyncio
import hashlib
import os
import re
import struct
import uuid
from pathlib import Path
from typing import Any, Callable, Dict, Optional

_REPO = Path(__file__).resolve().parent.parent.parent


def desktop_binary() -> Optional[str]:
    env = os.environ.get("CLO3D_DESKTOP_BIN")
    if env and os.path.isfile(env):
        return env
    for c in (_REPO / "build" / "apps" / "desktop" / "clo3d_desktop.exe", _REPO / "build" / "apps" / "desktop" / "clo3d_desktop"):
        if c.is_file():
            return str(c)
    return None


def render_dir() -> Path:
    d = Path(os.environ.get("CLO3D_RENDER_DIR", str(_REPO / "renders")))
    d.mkdir(parents=True, exist_ok=True)
    return d


def safe_output_name(name: str) -> str:
    stem = re.sub(r"[^A-Za-z0-9_.-]", "_", Path(name).name)[:80] or "render"
    if not stem.lower().endswith(".png"):
        stem += ".png"
    return stem


def png_info(path: Path) -> Dict[str, Any]:
    data = path.read_bytes()
    if len(data) < 24 or data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        raise ValueError(f"{path} is not a PNG file")
    width, height = struct.unpack(">II", data[16:24])
    return {"width": width, "height": height, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


async def run_render(document_path: str, output_name: str = "render.png", frames: int = 3,
                     is_cancelled: Optional[Callable[[], bool]] = None, timeout_s: float = 600.0,
                     report_progress: Optional[Callable[[int, int, str], None]] = None) -> Dict[str, Any]:
    exe = desktop_binary()
    if not exe:
        raise RuntimeError("RENDERER_UNAVAILABLE: clo3d_desktop binary not found (set CLO3D_DESKTOP_BIN)")
    if not os.path.isfile(document_path):
        raise RuntimeError(f"DOCUMENT_NOT_FOUND: {document_path}")
    out = render_dir() / safe_output_name(output_name)
    # Rendered under a name of its own and moved into place when verified: a failed, cancelled or simultaneous render
    # never removes or mixes up an existing picture.
    part = out.with_name(f"{out.stem}.{uuid.uuid4().hex[:8]}.part.png")
    args = [exe, "--project", document_path, "--wait-fit", "--smoke-frames", str(max(1, min(frames, 120))),
            "--view3d", "--collapse-studio", "--render", str(part)]
    if report_progress:
        report_progress(0, 2, "BUILDING_AND_FITTING")
    proc = await asyncio.create_subprocess_exec(*args, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT,
                                                cwd=str(Path(exe).parent))
    loop = asyncio.get_running_loop()
    deadline = loop.time() + timeout_s
    output = b""
    reader = asyncio.ensure_future(proc.stdout.read())
    try:
        while True:
            if is_cancelled and is_cancelled():
                proc.kill()
                await proc.wait()
                return {"cancelled": True}
            if loop.time() > deadline:
                proc.kill()
                await proc.wait()
                raise RuntimeError(f"RENDER_TIMEOUT: renderer did not finish in {timeout_s}s")
            done, _ = await asyncio.wait({reader}, timeout=0.25)
            if done:
                output = reader.result()
                break
    finally:
        if not reader.done():   # cancelled, timed out, or this task itself was cancelled: no renderer is left running
            reader.cancel()
            if proc.returncode is None:
                proc.kill()
            await proc.wait()
            part.unlink(missing_ok=True)
    await proc.wait()
    text = output.decode("utf-8", errors="replace")
    if proc.returncode != 0 or not part.is_file():
        part.unlink(missing_ok=True)
        raise RuntimeError(f"RENDER_FAILED: exit code {proc.returncode}; output: {text[-800:]}")
    try:
        info = png_info(part)
        os.replace(part, out)
    finally:
        part.unlink(missing_ok=True)
    if report_progress:
        report_progress(2, 2, "RENDERED")
    project_line = next((l for l in text.splitlines() if l.startswith("PROJECT ")), "")
    smoke_line = next((l for l in text.splitlines() if l.startswith("SMOKE ")), "")
    return {"status": "completed", "render_path": str(out), "image": info, "renderer": "clo3d_desktop (OpenGL)",
            "project": project_line, "fit": smoke_line,
            "note": "Presentation render of the simulated garment; not a photometric or physical validation"}
