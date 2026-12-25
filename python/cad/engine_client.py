"""
Engine Client Bridge for compiled C++ Garment Engine (clo3d_engine_cli).
Executes real CAD operations via process isolation, enforces strict timeouts,
handles process crashes and nonzero exit codes, and provides structured results.
"""
import os
import json
import asyncio
from pathlib import Path
from typing import Dict, Any, Optional, Callable


class EngineError(Exception):
    """Base exception for C++ CAD engine bridge errors."""
    pass


class EngineUnavailableError(EngineError):
    """Raised when the compiled C++ engine executable cannot be found or is not executable."""
    pass


class EngineTimeoutError(EngineError):
    """Raised when the C++ engine execution exceeds the allowed timeout."""
    pass


class EngineCrashError(EngineError):
    """Raised when the C++ engine process crashes or exits abnormally with no valid output."""
    pass


class EngineMalformedOutputError(EngineError):
    """Raised when the C++ engine produces unparseable or malformed output."""
    pass


class EngineExecutionError(EngineError):
    """Raised when the C++ engine successfully ran but returned an operational error."""
    def __init__(self, message: str, error_code: str = "ENGINE_ERROR", current_revision: int = 0, data: Optional[Dict[str, Any]] = None):
        super().__init__(message)
        self.error_code = error_code
        self.current_revision = current_revision
        self.data = data or {}


class EngineClient:
    """Client for dispatching tool requests to the compiled C++ CAD engine."""

    def __init__(self, bin_path: Optional[str] = None):
        self._bin_path = bin_path or self._discover_binary()

    @staticmethod
    def _discover_binary() -> Optional[str]:
        # 1. Check environment variable
        env_bin = os.environ.get("CLO3D_ENGINE_BIN")
        if env_bin and os.path.isfile(env_bin):
            return env_bin

        # 2. Check standard project build paths
        root_dir = Path(__file__).resolve().parent.parent.parent
        candidates = [
            root_dir / "build" / "cpp" / "tools" / "clo3d_engine_cli.exe",
            root_dir / "build" / "cpp" / "tools" / "clo3d_engine_cli",
            root_dir / "build" / "apps" / "tools" / "clo3d_engine_cli.exe",
        ]
        for c in candidates:
            if c.is_file():
                return str(c)

        return None

    @property
    def binary_path(self) -> Optional[str]:
        return self._bin_path

    def is_available(self) -> bool:
        return bool(self._bin_path and os.path.isfile(self._bin_path) and os.access(self._bin_path, os.X_OK))

    async def execute_tool(
        self,
        name: str,
        params: Optional[Dict[str, Any]] = None,
        expected_revision: int = 0,
        request_id: Optional[str] = None,
        timeout_s: float = 5.0,
    ) -> Dict[str, Any]:
        """
        Executes a tool on the compiled C++ CAD engine via subprocess stdin/stdout.

        Returns structured dict:
            {
                "success": bool,
                "currentRevision": int,
                "data": dict,
                "error": str,
                "errorCode": str
            }
        """
        if not self.is_available():
            raise EngineUnavailableError(
                f"CLO3D C++ engine binary not found at '{self._bin_path or 'unresolved'}'"
            )

        payload = {
            "name": name,
            "version": "1.0",
            "expectedRevision": expected_revision,
            "requestId": request_id or "",
            "params": params or {},
        }
        payload_bytes = json.dumps(payload).encode("utf-8")

        proc = None
        try:
            proc = await asyncio.create_subprocess_exec(
                self._bin_path,  # type: ignore
                stdin=asyncio.subprocess.PIPE,
                stdout=asyncio.subprocess.PIPE,
                stderr=asyncio.subprocess.PIPE,
            )

            stdout_data, stderr_data = await asyncio.wait_for(
                proc.communicate(input=payload_bytes),
                timeout=timeout_s,
            )
        except asyncio.TimeoutError:
            if proc:
                try:
                    proc.kill()
                    await proc.wait()
                except Exception:
                    pass
            raise EngineTimeoutError(
                f"C++ engine tool '{name}' timed out after {timeout_s}s"
            )
        except Exception as e:
            if proc:
                try:
                    proc.kill()
                    await proc.wait()
                except Exception:
                    pass
            raise EngineCrashError(f"C++ engine execution failed to start: {str(e)}")

        raw_stdout = stdout_data.decode("utf-8", errors="replace").strip()
        raw_stderr = stderr_data.decode("utf-8", errors="replace").strip()

        if not raw_stdout:
            exit_code = proc.returncode
            raise EngineCrashError(
                f"C++ engine exited with code {exit_code} and produced no output. Stderr: {raw_stderr}"
            )

        try:
            result = json.loads(raw_stdout)
        except json.JSONDecodeError as e:
            raise EngineMalformedOutputError(
                f"Failed to parse C++ engine JSON response: {str(e)}. Raw output: {raw_stdout[:200]}"
            )

        if not isinstance(result, dict):
            raise EngineMalformedOutputError(
                f"Engine returned non-object JSON: {type(result)}"
            )

        return result

    async def run_streaming(
        self,
        name: str,
        params: Optional[Dict[str, Any]] = None,
        on_progress: Optional[Callable[[Dict[str, Any]], None]] = None,
        is_cancelled: Optional[Callable[[], bool]] = None,
        timeout_s: float = 3600.0,
        poll_s: float = 0.25,
        request_id: Optional[str] = None,
    ) -> Dict[str, Any]:
        """
        Runs a long engine operation with streamed progress (engine request root "stream": true).

        The engine writes one JSON object per line: {"event": "progress", ...} while it works and
        {"event": "result", ...} last. Progress events are passed to `on_progress` as they arrive (real
        work units reported by the engine, never estimated here). `is_cancelled` is polled every `poll_s`
        seconds; when it returns True the engine process is killed and {"cancelled": True} is returned.

        Raises EngineUnavailableError, EngineTimeoutError, EngineCrashError or EngineMalformedOutputError
        exactly as execute_tool does; an operational rejection by the engine is returned as the result
        dict with success False (not raised).
        """
        if not self.is_available():
            raise EngineUnavailableError(
                f"CLO3D C++ engine binary not found at '{self._bin_path or 'unresolved'}'"
            )
        payload = {
            "name": name,
            "version": "1.0",
            "expectedRevision": 0,
            "requestId": request_id or "",
            "stream": True,
            "params": params or {},
        }
        try:
            proc = await asyncio.create_subprocess_exec(
                self._bin_path,  # type: ignore
                stdin=asyncio.subprocess.PIPE,
                stdout=asyncio.subprocess.PIPE,
                stderr=asyncio.subprocess.PIPE,
                limit=64 * 1024 * 1024,   # one event is one line; a line can carry a whole garment document (default: 64 KB)
            )
        except Exception as e:
            raise EngineCrashError(f"C++ engine execution failed to start: {str(e)}")

        async def _kill() -> None:
            try:
                proc.kill()
                await proc.wait()
            except Exception:
                pass

        assert proc.stdin is not None and proc.stdout is not None
        proc.stdin.write(json.dumps(payload).encode("utf-8"))
        await proc.stdin.drain()
        proc.stdin.close()

        loop = asyncio.get_running_loop()
        deadline = loop.time() + timeout_s
        result: Optional[Dict[str, Any]] = None
        pending_line: Optional["asyncio.Task[bytes]"] = None
        try:
            while True:
                if is_cancelled and is_cancelled():
                    await _kill()
                    return {"cancelled": True, "success": False, "errorCode": "CANCELLED",
                            "error": f"engine operation '{name}' cancelled; process terminated"}
                if loop.time() > deadline:
                    await _kill()
                    raise EngineTimeoutError(f"C++ engine operation '{name}' timed out after {timeout_s}s")
                if pending_line is None:
                    pending_line = asyncio.ensure_future(proc.stdout.readline())
                done, _ = await asyncio.wait({pending_line}, timeout=poll_s)
                if not done:
                    continue
                raw = pending_line.result()
                pending_line = None
                if not raw:
                    break  # end of output
                text = raw.decode("utf-8", errors="replace").strip()
                if not text:
                    continue
                try:
                    event = json.loads(text)
                except json.JSONDecodeError as e:
                    await _kill()
                    raise EngineMalformedOutputError(
                        f"Failed to parse C++ engine event: {str(e)}. Raw line: {text[:200]}"
                    )
                if not isinstance(event, dict):
                    await _kill()
                    raise EngineMalformedOutputError(f"Engine event is not an object: {type(event)}")
                kind = event.get("event")
                if kind == "progress":
                    if on_progress:
                        on_progress(event)
                elif kind == "result":
                    result = event
                else:
                    # Non-streamed (single object) answer, e.g. an early validation error.
                    result = event
        finally:
            if pending_line is not None and not pending_line.done():
                pending_line.cancel()
        stderr_data = await proc.stderr.read() if proc.stderr else b""
        await proc.wait()
        if result is None:
            raise EngineCrashError(
                f"C++ engine exited with code {proc.returncode} without a result. "
                f"Stderr: {stderr_data.decode('utf-8', errors='replace').strip()[:500]}"
            )
        result.pop("event", None)
        return result


# Global default instance
global_engine_client = EngineClient()
