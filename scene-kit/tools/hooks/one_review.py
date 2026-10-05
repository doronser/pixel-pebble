"""PreToolUse hook: the critic reviews each build once.

A second critic call is blocked (exit code 2, the reason goes back to the
agent). The marker lives in the job directory, so a new build starts fresh
while a revision of the same job can't call the critic again.
"""
import json
import os
import sys

event = json.load(sys.stdin)
tool_input = event.get("tool_input") or {}
if str(tool_input.get("subagent_type", "")).lower() != "critic":
    sys.exit(0)
marker = os.path.join(event.get("cwd") or os.getcwd(), ".critic-used")
if os.path.exists(marker):
    print("The critic review is one-time and has already happened for this watchface. "
          "Apply its fixes, check the new preview yourself (states.png and one zoom image), "
          "then run the final emulator check.", file=sys.stderr)
    sys.exit(2)
open(marker, "w").close()
