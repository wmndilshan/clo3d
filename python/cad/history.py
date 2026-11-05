"""
Phase 23 Pillar 13 — Geometry History.
Every edit records before/after state, affected entities, constraint updates.
Independent from AI history.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Dict, Any, Optional
import time
import uuid


@dataclass
class GeometryEdit:
    """An immutable record of one geometry edit."""
    edit_id: str = field(default_factory=lambda: f"gedit_{uuid.uuid4().hex[:10]}")
    operation: str = ""          # INSERT_NODE, DELETE_NODE, MOVE_VERTEX, etc.
    entity_ids: List[str] = field(default_factory=list)
    before: Dict[str, Any] = field(default_factory=dict)
    after: Dict[str, Any] = field(default_factory=dict)
    constraint_updates: List[str] = field(default_factory=list)  # constraint_ids affected
    author: str = "USER"
    timestamp: float = field(default_factory=time.time)


class GeometryHistory:
    """
    Geometry-only edit history. Independent from AI history.
    Supports undo/redo with full before/after state.
    """

    def __init__(self, max_history: int = 500):
        self._undo_stack: List[GeometryEdit] = []
        self._redo_stack: List[GeometryEdit] = []
        self._max_history = max_history

    def record(self, edit: GeometryEdit):
        """Record a new edit. Clears redo stack (new branch)."""
        self._undo_stack.append(edit)
        self._redo_stack.clear()
        if len(self._undo_stack) > self._max_history:
            self._undo_stack.pop(0)

    def undo(self) -> Optional[GeometryEdit]:
        """Pop most recent edit from undo stack, push to redo."""
        if not self._undo_stack:
            return None
        edit = self._undo_stack.pop()
        self._redo_stack.append(edit)
        return edit

    def redo(self) -> Optional[GeometryEdit]:
        """Pop most recent edit from redo stack, push to undo."""
        if not self._redo_stack:
            return None
        edit = self._redo_stack.pop()
        self._undo_stack.append(edit)
        return edit

    def history(self, last_n: Optional[int] = None) -> List[GeometryEdit]:
        if last_n is None:
            return list(self._undo_stack)
        return list(self._undo_stack[-last_n:])

    def can_undo(self) -> bool:
        return len(self._undo_stack) > 0

    def can_redo(self) -> bool:
        return len(self._redo_stack) > 0

    @property
    def depth(self) -> int:
        return len(self._undo_stack)
