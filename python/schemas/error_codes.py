"""
Formal API error contract (Phase 27 Wave 3, P2-2). Previously the API
returned ad-hoc strings ("FORBIDDEN", "REVISION_CONFLICT") with no shared
enum and no consistent HTTP-status mapping. This module is the single
source of truth for both, so every endpoint reports errors the same way
and a client can programmatically distinguish failure modes instead of
string-matching free-text messages.
"""
from enum import Enum


class ErrorCode(str, Enum):
    VALIDATION_ERROR = "VALIDATION_ERROR"
    AUTHENTICATION_ERROR = "AUTHENTICATION_ERROR"
    AUTHORIZATION_ERROR = "AUTHORIZATION_ERROR"
    REVISION_CONFLICT = "REVISION_CONFLICT"
    TOOL_NOT_FOUND = "TOOL_NOT_FOUND"
    JOB_NOT_FOUND = "JOB_NOT_FOUND"
    JOB_CANCELLED = "JOB_CANCELLED"
    APPROVAL_REQUIRED = "APPROVAL_REQUIRED"
    BACKEND_UNAVAILABLE = "BACKEND_UNAVAILABLE"
    INTERNAL_ERROR = "INTERNAL_ERROR"


# HTTP status code each ErrorCode is reported with. Used by main.py so the
# mapping lives in exactly one place instead of being re-decided ad hoc at
# each call site.
ERROR_CODE_HTTP_STATUS = {
    ErrorCode.VALIDATION_ERROR: 422,
    ErrorCode.AUTHENTICATION_ERROR: 401,
    ErrorCode.AUTHORIZATION_ERROR: 403,
    ErrorCode.REVISION_CONFLICT: 409,
    ErrorCode.TOOL_NOT_FOUND: 404,
    ErrorCode.JOB_NOT_FOUND: 404,
    ErrorCode.JOB_CANCELLED: 409,
    ErrorCode.APPROVAL_REQUIRED: 403,
    ErrorCode.BACKEND_UNAVAILABLE: 503,
    ErrorCode.INTERNAL_ERROR: 500,
}
