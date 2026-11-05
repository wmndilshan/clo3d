"""
Server-side authoritative session/workspace/revision state.

This is the thing that was missing per the 2026-08-22 audit (F1/F2 in
14_security_audit.md): the live API previously trusted whatever
`expected_revision`/workspace the client sent. This module is the
single source of truth the API now checks against instead.

In-memory only (process-lifetime). Replacing this with a real database is
future work, but even in-memory it must be authoritative: the server, not
the client, decides what the "current" revision is.
"""
from dataclasses import dataclass, field
from threading import Lock
from typing import Dict, Optional

from python.workspace.workspace_model import Workspace, ProjectMember


class RevisionConflictError(Exception):
    """Raised when a client's expected_revision does not match server state."""
    def __init__(self, session_id: str, expected: int, actual: int):
        self.session_id = session_id
        self.expected = expected
        self.actual = actual
        super().__init__(
            f"Revision conflict for session '{session_id}': client expected "
            f"{expected}, server is at {actual}"
        )


@dataclass
class SessionRecord:
    session_id: str
    workspace_id: str
    revision: int = 0


class SessionStore:
    """Authoritative, server-side scene-revision tracking per session."""

    def __init__(self):
        self._sessions: Dict[str, SessionRecord] = {}
        self._lock = Lock()

    def get_or_create(self, session_id: str, workspace_id: str) -> SessionRecord:
        with self._lock:
            rec = self._sessions.get(session_id)
            if rec is None:
                rec = SessionRecord(session_id=session_id, workspace_id=workspace_id)
                self._sessions[session_id] = rec
            return rec

    def current_revision(self, session_id: str) -> Optional[int]:
        rec = self._sessions.get(session_id)
        return rec.revision if rec else None

    def check_and_advance(self, session_id: str, workspace_id: str, expected_revision: int) -> int:
        """
        Compare-and-swap: if expected_revision matches the server's current
        revision for this session, advance it by one and return the new
        revision. Otherwise raise RevisionConflictError. Fails closed: an
        unknown session with expected_revision != 0 is also a conflict,
        since the client is asserting state the server never produced.
        """
        with self._lock:
            rec = self._sessions.get(session_id)
            if rec is None:
                if expected_revision != 0:
                    raise RevisionConflictError(session_id, expected_revision, 0)
                rec = SessionRecord(session_id=session_id, workspace_id=workspace_id)
                self._sessions[session_id] = rec
            if rec.revision != expected_revision:
                raise RevisionConflictError(session_id, expected_revision, rec.revision)
            rec.revision += 1
            return rec.revision


class WorkspaceRegistry:
    """
    Authoritative workspace/membership store. The live API resolves
    workspace_id/user_id against this registry instead of trusting
    unauthenticated client claims of role/permission.
    """

    def __init__(self):
        self._workspaces: Dict[str, Workspace] = {}
        self._lock = Lock()
        # A single default workspace + admin user exists so the API is
        # usable out of the box in dev/test without a full auth system.
        # This is explicitly a development default, not a security model —
        # a real deployment must wire real authentication before exposing
        # this API beyond localhost.
        default = Workspace(workspace_id="ws_default", name="Default Workspace")
        default.add_member(ProjectMember(user_id="user_admin", username="admin", role="OWNER"))
        default.add_member(ProjectMember(user_id="user_dev", username="dev", role="DESIGNER"))
        default.add_member(ProjectMember(user_id="user_viewer", username="viewer", role="VIEWER"))
        self._workspaces[default.workspace_id] = default

    def get(self, workspace_id: str) -> Optional[Workspace]:
        return self._workspaces.get(workspace_id)

    def register(self, workspace: Workspace) -> None:
        with self._lock:
            self._workspaces[workspace.workspace_id] = workspace


global_session_store = SessionStore()
global_workspace_registry = WorkspaceRegistry()
