# CLAUDE.md

Canonical engineering guidance: **[AGENTS.md](AGENTS.md)**. Current technical state: **[docs/engineering/PROJECT_STATE.md](docs/engineering/PROJECT_STATE.md)**.

Claude-specific notes:
- **Environment:** Windows with MinGW-w64 and Git Bash or PowerShell. Python is at `C:/Users/User/AppData/Local/Programs/Python/Python312/python.exe` on the development machine (machine-specific; do not hard-code it in sources).
- **Escapes in scripted edits:** C++ string escapes such as `\n` written through shell heredocs or Python one-liners are easily turned into real newlines. Prefer the file edit tools for code containing escapes.
- **Long tests:** the full CTest run takes about an hour. Run long tests in the background, and do not start a competing build while one is running.
- **Commits:** do not commit or push unless the user asks.
