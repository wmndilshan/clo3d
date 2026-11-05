"""
Design Review Workflow, Comments, 2D/3D Annotations, and Approval Gates.
Supports structured review threads, spatial annotations, versioned reviews,
and explicit approval gates.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import time


@dataclass
class ReviewComment:
    comment_id: str
    author: str
    text: str
    timestamp: float = field(default_factory=time.time)
    revision_id: str = "R01"
    coord_2d: Optional[Tuple[float, float]] = None
    coord_3d: Optional[Tuple[float, float, float]] = None
    target_element: str = "GARMENT" # GARMENT, PATTERN, MATERIAL, COLORWAY, RENDER
    resolved: bool = False
    replies: List['ReviewComment'] = field(default_factory=list)


@dataclass
class DesignReview:
    review_id: str
    project_id: str
    revision_id: str = "R01"
    status: str = "OPEN" # OPEN, CHANGES_REQUESTED, APPROVED, REJECTED
    comments: List[ReviewComment] = field(default_factory=list)
    audit_log: List[Dict[str, Any]] = field(default_factory=list)

    def add_comment(self, comment: ReviewComment) -> None:
        self.comments.append(comment)
        self.audit_log.append({
            "action": "ADD_COMMENT",
            "author": comment.author,
            "timestamp": time.time(),
            "comment_id": comment.comment_id
        })

    def update_status(self, new_status: str, reviewer: str) -> None:
        self.status = new_status
        self.audit_log.append({
            "action": "UPDATE_STATUS",
            "reviewer": reviewer,
            "new_status": new_status,
            "timestamp": time.time()
        })
