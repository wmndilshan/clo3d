"""
Tasks, Collaborative Comments, and Notifications.
Defines ProjectTask (TODO, IN_PROGRESS, DONE), comment threads,
and in-app notification abstractions.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import time


@dataclass
class ProjectTask:
    task_id: str
    title: str
    description: str
    assignee: str
    status: str = "TODO" # TODO, IN_PROGRESS, BLOCKED, REVIEW, DONE, CANCELLED
    priority: str = "MEDIUM" # LOW, MEDIUM, HIGH, URGENT
    due_date: str = "2027-06-30"
    related_asset_id: Optional[str] = None
    related_revision_id: str = "R01"


@dataclass
class Notification:
    notification_id: str
    recipient: str
    title: str
    message: str
    event_type: str # REVIEW_REQUESTED, COMMENT_ADDED, APPROVAL_REQUESTED, JOB_COMPLETED, EXPORT_COMPLETED
    read: bool = False
    timestamp: float = field(default_factory=time.time)
