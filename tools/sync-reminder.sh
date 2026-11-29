#!/bin/sh
# Shows the steps for keeping several computers in sync when a Claude Code
# session starts (SessionStart hook in .claude/settings.json). It only prints
# a reminder: it runs no git commands. Must stay a single line of valid JSON.
cat <<'JSON'
{"systemMessage":"Sync steps (ChatterGram)\n\n  ARRIVING at this computer:\n    1. git status           check for leftover changes; commit them first\n    2. git pull --rebase    get the other computer's work\n    3. Rebuild and reinstall if anything came in\n\n  LEAVING this computer:\n    1. git status           see what is not committed\n    2. git add / git commit\n    3. git pull --rebase    in case the other computer pushed\n    4. git push\n\n  Or ask Claude: \"pull, rebuild and reinstall\" / \"commit and push\""}
JSON
