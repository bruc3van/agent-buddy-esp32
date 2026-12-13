import json
import os
import sys
import urllib.request
from pathlib import Path

BRAIN = Path.home() / ".gemini" / "antigravity" / "brain"
TOOLS = {"run_command": "Bash", "read_file": "Read", "write_file": "Write", "edit_file": "Edit",
         "search_web": "WebSearch", "ask_question": "request_user_input", "spawn_subagent": "Agent"}


def norm_path(path):
    return os.path.normcase(str(Path(path).expanduser().resolve()))


def turn_tokens(path):
    tokens = {}
    try:
        with path.open("rb") as f:
            for line in f:
                row = json.loads(line)
                if row.get("type") == "USER_INPUT":
                    tokens.clear()
                if row.get("type") == "PLANNER_RESPONSE":
                    for field in ("input_tokens", "output_tokens", "cache_read_tokens"):
                        tokens[field] = tokens.get(field, 0) + (row.get(field) or 0)
    except (ValueError, OSError):
        return {}
    return tokens


def event_data(name, data):
    sid = data.get("conversationId")
    if not sid or (data.get("rootConversationId") or sid) != sid:
        return None
    # 三个客户端共用 hooks.json，只处理桌面版的会话。
    folder = BRAIN / sid
    if norm_path(folder.parent) != norm_path(BRAIN) or sid in (".", ".."):
        return None
    transcript = Path(data.get("transcriptPath") or "")
    if norm_path(transcript.parent) != norm_path(folder / ".system_generated" / "logs"):
        return None
    if transcript.name not in ("transcript_full.jsonl", "transcript.jsonl"):
        return None
    ev = {"hook_event_name": name, "session_id": sid, "model": data.get("modelName"),
          "cwd": data.get("cwd") or (data.get("workspacePaths") or [""])[0]}
    if name in ("PreToolUse", "PostToolUse"):
        call = data.get("toolCall") or {}
        tool = call.get("name", "")
        args = call.get("args") or {}
        ev["tool_name"] = TOOLS.get(tool, tool)
        if tool == "call_mcp_tool":
            ev["tool_name"] = "mcp__" + (args.get("ToolName") or tool)
        if name == "PreToolUse":
            ev["tool_input"] = {"command": args.get("CommandLine"), "query": args.get("query"),
                                "file_path": args.get("Path"), "questions": args.get("questions")}
        elif data.get("error"):
            ev["hook_event_name"] = "PostToolUseFailure"
    elif name == "Stop":
        reason = data.get("terminationReason")
        if reason == "USER_CANCELED":
            ev["hook_event_name"] = "SessionEnd"
        elif data.get("error") or reason == "ERROR" or (reason or "").startswith("MAX_"):
            ev.update(hook_event_name="StopFailure", error=data.get("error") or reason)
        elif data.get("fullyIdle") is False:
            ev["hook_event_name"] = "Background"
        else:
            ev["tokens"] = turn_tokens(transcript)
    return ev


def main(name, url):
    try:
        ev = event_data(name, json.load(sys.stdin.buffer))
        if ev:
            req = urllib.request.Request(url, data=json.dumps(ev).encode(), headers={"Content-Type": "application/json"})
            urllib.request.urlopen(req, timeout=0.2).close()
    except (OSError, ValueError, TypeError, AttributeError):
        pass
    # allow 保留 Antigravity 的默认审批策略。
    print({"PreToolUse": '{"decision":"allow"}', "Stop": '{"decision":"stop"}'}.get(name, "{}"))


if __name__ == "__main__":
    main(sys.argv[1], "http://127.0.0.1:47823/antigravity")
