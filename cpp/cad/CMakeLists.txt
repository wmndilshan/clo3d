# cpp/cad — Exact Geometry Kernel headers (Phase 23)
# Header-only stubs — no compilation units required.
# Full GPU-accelerated implementation is on the production roadmap.
# The Python cad/ module provides all semantics today.

# This target exists only to verify the headers compile cleanly.
add_library(cad_headers INTERFACE)
target_include_directories(cad_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cad_headers INTERFACE glm)
