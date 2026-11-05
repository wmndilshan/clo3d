"""
Engine Client Bridge for compiled C++ Garment Engine (clo3d_engine_cli).
Executes real CAD operations via process isolation, enforces strict timeouts,
handles process crashes and nonzero exit codes, and provides structured results.
"""
import os
import json
import asyncio
from pathlib import Path
from typing import Dict, Any, Optional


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


# Global default instance
global_engine_client = EngineClient()
