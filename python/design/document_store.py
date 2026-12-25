"""
Workspace/session-scoped store for active Persistent Garment Documents (Phase 10).

Truthfulness & authority rules:
- All document construction, parameter bounds validation, serialization, migration,
  and deterministic fingerprint calculation happen in the C++ engine (`clo3d_engine_cli`).
- This store tracks session state (active document JSON produced by the C++ engine,
  file path if saved/opened, bounded revision undo/redo snapshots, and fit/motion
  result history for before/after engineering comparison) with workspace isolation.

Document lifecycle (Phase 14, the same rules as the desktop's ReplacementGuard):
- Replacing a session document that has unsaved changes (create / open) is refused with UNSAVED_CHANGES unless the
  caller discards them explicitly (`replacement_blocked`).
- Engine calls are awaited, so the session document can change meanwhile. Every state change increments `version`;
  a result computed for another version is refused (`DocumentConflictError`), and a save marks the document saved
  only if it is still the version that was written.
"""
from copy import deepcopy
from dataclasses import dataclass, field
from threading import Lock
from typing import Any, Dict, List, Optional, Tuple
import time


class DocumentConflictError(Exception):
    """The session document changed while an operation on an earlier state of it was running."""

    code = "DOCUMENT_CHANGED"


@dataclass
class SessionDocumentState:
    workspace_id: str
    session_id: str
    document: Optional[Dict[str, Any]] = None
    file_path: Optional[str] = None
    dirty: bool = False
    version: int = 0
    undo_stack: List[Dict[str, Any]] = field(default_factory=list)
    redo_stack: List[Dict[str, Any]] = field(default_factory=list)
    fit_history: List[Dict[str, Any]] = field(default_factory=list)
    motion_history: List[Dict[str, Any]] = field(default_factory=list)
    fit_proposal: Optional[Dict[str, Any]] = None   # improve_garment_fit: {"commands", "document_id", "revision", "path"}


class DocumentStore:
    def __init__(self) -> None:
        self._lock = Lock()
        self._sessions: Dict[Tuple[str, str], SessionDocumentState] = {}

    def _key(self, workspace_id: str, session_id: str) -> Tuple[str, str]:
        return (workspace_id or "ws_default", session_id or "default_session")

    def get(self, workspace_id: str, session_id: str) -> Optional[SessionDocumentState]:
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            return deepcopy(st) if st else None

    def get_document(self, workspace_id: str, session_id: str) -> Optional[Dict[str, Any]]:
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            return deepcopy(st.document) if (st and st.document is not None) else None

    def version(self, workspace_id: str, session_id: str) -> int:
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            return st.version if st else 0

    @staticmethod
    def _check_version(st: Optional[SessionDocumentState], expected: Optional[int]) -> None:
        current = st.version if st else 0
        if expected is not None and current != expected:
            raise DocumentConflictError(
                "The session document changed while this operation was running; its result was not applied. Nothing was replaced.")

    def replacement_blocked(self, workspace_id: str, session_id: str) -> Optional[str]:
        """Why the session document may not be replaced now (None: nothing unsaved)."""
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            if st is None or st.document is None or not st.dirty:
                return None
            return (f"'{st.document.get('name')}' (rev {st.document.get('revision')}) has unsaved changes. Save it first "
                    f"(save_garment_document), or discard them explicitly (discard_unsaved=true, needs approval). Nothing was replaced.")

    def set_document(
        self,
        workspace_id: str,
        session_id: str,
        document: Dict[str, Any],
        file_path: Optional[str] = None,
        push_undo: bool = True,
        dirty: bool = True,
        expected_version: Optional[int] = None,
    ) -> SessionDocumentState:
        with self._lock:
            k = self._key(workspace_id, session_id)
            st = self._sessions.get(k)
            self._check_version(st, expected_version)
            if st is None:
                st = SessionDocumentState(workspace_id=k[0], session_id=k[1])
                self._sessions[k] = st
            if push_undo and st.document is not None:
                st.undo_stack.append(deepcopy(st.document))
                if len(st.undo_stack) > 32:
                    st.undo_stack.pop(0)
                st.redo_stack.clear()
            elif not push_undo:
                st.undo_stack.clear()
                st.redo_stack.clear()
            st.document = deepcopy(document)
            if file_path is not None:
                st.file_path = file_path
            st.dirty = dirty
            st.version += 1
            return deepcopy(st)

    def mark_saved(self, workspace_id: str, session_id: str, file_path: str,
                   expected_version: Optional[int] = None) -> Optional[SessionDocumentState]:
        """Records a completed save. With `expected_version` (the version that was written), a document that changed
        since stays dirty: the newer edits are not on disk."""
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            if st is None:
                return None
            if expected_version is not None and st.version != expected_version:
                return deepcopy(st)
            st.file_path = file_path
            st.dirty = False
            return deepcopy(st)

    def can_undo(self, workspace_id: str, session_id: str) -> bool:
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            return bool(st and st.undo_stack)

    def undo(self, workspace_id: str, session_id: str,
             expected_version: Optional[int] = None) -> Tuple[Optional[Dict[str, Any]], Optional[Dict[str, Any]]]:
        """Reverts to previous document snapshot; returns (restored_doc, replaced_doc)."""
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            self._check_version(st, expected_version)
            if not st or not st.undo_stack or st.document is None:
                return None, None
            replaced = deepcopy(st.document)
            st.redo_stack.append(replaced)
            restored = st.undo_stack.pop()
            st.document = deepcopy(restored)
            st.dirty = True
            st.version += 1
            return deepcopy(restored), replaced

    def redo(self, workspace_id: str, session_id: str) -> Tuple[Optional[Dict[str, Any]], Optional[Dict[str, Any]]]:
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            if not st or not st.redo_stack or st.document is None:
                return None, None
            replaced = deepcopy(st.document)
            st.undo_stack.append(replaced)
            restored = st.redo_stack.pop()
            st.document = deepcopy(restored)
            st.dirty = True
            st.version += 1
            return deepcopy(restored), replaced

    def record_fit(
        self,
        workspace_id: str,
        session_id: str,
        revision: Optional[int],
        fit_result: Dict[str, Any],
    ) -> None:
        with self._lock:
            k = self._key(workspace_id, session_id)
            st = self._sessions.get(k)
            if st is None:
                st = SessionDocumentState(workspace_id=k[0], session_id=k[1])
                self._sessions[k] = st
            st.fit_history.append({
                "timestamp": time.time(),
                "revision": revision,
                "garment": fit_result.get("garment"),
                "fingerprint": (fit_result.get("fit") or {}).get("fingerprint") or (fit_result.get("document") or {}).get("construction", {}).get("fingerprint"),
                "fit": deepcopy(fit_result.get("fit")),
            })
            if len(st.fit_history) > 20:
                st.fit_history.pop(0)

    def record_motion(
        self,
        workspace_id: str,
        session_id: str,
        revision: Optional[int],
        motion_result: Dict[str, Any],
    ) -> None:
        with self._lock:
            k = self._key(workspace_id, session_id)
            st = self._sessions.get(k)
            if st is None:
                st = SessionDocumentState(workspace_id=k[0], session_id=k[1])
                self._sessions[k] = st
            st.motion_history.append({
                "timestamp": time.time(),
                "revision": revision,
                "garment": motion_result.get("garment"),
                "quality": motion_result.get("quality"),
                "fingerprint": (motion_result.get("fit") or {}).get("fingerprint"),
                "clips": deepcopy(motion_result.get("clips")),
            })
            if len(st.motion_history) > 20:
                st.motion_history.pop(0)

    def set_fit_proposal(self, workspace_id: str, session_id: str, proposal: Optional[Dict[str, Any]]) -> None:
        with self._lock:
            k = self._key(workspace_id, session_id)
            st = self._sessions.setdefault(k, SessionDocumentState(workspace_id=k[0], session_id=k[1]))
            st.fit_proposal = deepcopy(proposal)

    def snapshot_summary(self, workspace_id: str, session_id: str) -> Dict[str, Any]:
        with self._lock:
            st = self._sessions.get(self._key(workspace_id, session_id))
            if not st or st.document is None:
                return {"has_document": False}
            d = st.document
            return {
                "has_document": True,
                "document_id": d.get("documentId"),
                "name": d.get("name"),
                "garment_kind": d.get("garmentKind"),
                "document_revision": d.get("revision"),
                "file_path": st.file_path,
                "dirty": st.dirty,
                "construction_fingerprint": (d.get("construction") or {}).get("fingerprint"),
                "material_preset": (d.get("material") or {}).get("presetId"),
                "material_provenance": (d.get("material") or {}).get("provenanceStatus"),
                "design": deepcopy((d.get("pattern") or {}).get("design")) if d.get("garmentKind") == "pattern" else None,
                "has_fit_proposal": bool(st.fit_proposal),
                "undo_depth": len(st.undo_stack),
                "fit_runs": len(st.fit_history),
                "motion_runs": len(st.motion_history),
            }


global_document_store = DocumentStore()
