"""Scene runner: turns queued requests into living-scene watchfaces.

The API (app/main.py) drops request files into /jobs/queue and reads status
files back from /jobs/<job_id>/. Three kinds of request:

  concepts  one Sonnet vision call -> concepts.json (3 scene ideas). Fast, runs in parallel.
  build     the director agent (Claude Code, Opus) builds the scene -> out/v1/
  revise    resumes the same agent session with the user's feedback -> out/vN/

Builds and revisions run one at a time: they share the emulator and CPU.
"""
import json
import os
import re
import shutil
import signal
import subprocess
import threading
import time
import traceback
import uuid
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta, timezone
from pathlib import Path

JOBS = Path(os.environ.get("JOBS_DIR", "/jobs"))
KIT = Path(os.environ.get("KIT", "/kit"))
QUEUE = JOBS / "queue"
AGENT_HOME = JOBS / ".agent-home"

DIRECTOR_MODEL = os.environ.get("DIRECTOR_MODEL", "claude-opus-5-5")
CONCEPT_MODEL = os.environ.get("CONCEPT_MODEL", "claude-sonnet-5")
NARRATOR_MODEL = os.environ.get("NARRATOR_MODEL", "claude-haiku-4-5")
MAX_TURNS = int(os.environ.get("DIRECTOR_MAX_TURNS", "90"))
BUILD_TIMEOUT = int(os.environ.get("BUILD_TIMEOUT_S", str(45 * 60)))
REVISE_TIMEOUT = int(os.environ.get("REVISE_TIMEOUT_S", str(25 * 60)))
NARRATE_EVERY = 20
MAX_BUILDS = int(os.environ.get("MAX_CONCURRENT_BUILDS", "4"))

BUILD_STAGES = ["Concept", "Background", "Sprites + masks", "Scene code", "First look",
                "Review + fixes", "Final check", "Packing"]
REVISE_STAGES = ["Reading your notes", "Changing the scene", "Preview", "Final check", "Packing"]

JOB_ID_RE = re.compile(r"^[0-9a-f]{12}$")


def log(msg):
    print(time.strftime("%H:%M:%S"), msg, flush=True)


def read_json(path, default=None):
    try:
        return json.loads(Path(path).read_text())
    except Exception:
        return default


def write_json(path, data):
    path = Path(path)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(json.dumps(data, indent=2))
    tmp.replace(path)


def claude_configured():
    return bool(os.environ.get("CLAUDE_CODE_OAUTH_TOKEN") or os.environ.get("ANTHROPIC_API_KEY"))


def claude_env():
    env = dict(os.environ)
    env.update({"CLAUDE_CONFIG_DIR": str(AGENT_HOME), "IS_SANDBOX": "1", "KIT": str(KIT)})
    return env


def seed_agent_home():
    """Fresh copy of the kit's settings, skills and subagents; keeps session history."""
    AGENT_HOME.mkdir(parents=True, exist_ok=True)
    for name in ("skills", "agents"):
        shutil.rmtree(AGENT_HOME / name, ignore_errors=True)
        shutil.copytree(KIT / "agent-home" / name, AGENT_HOME / name)
    shutil.copy(KIT / "agent-home" / "settings.json", AGENT_HOME / "settings.json")


def write_health():
    write_json(JOBS / ".runner.json", {"ok": True, "claude_configured": claude_configured(),
                                       "updated": time.time()})


# --- Concepts -----------------------------------------------------------------

CONCEPT_SCHEMA = {
    "type": "object",
    "required": ["concepts"],
    "properties": {"concepts": {"type": "array", "minItems": 3, "maxItems": 3, "items": {
        "type": "object",
        "required": ["title", "pitch", "time", "date", "battery", "disconnected", "minute_event", "ambient", "anchors"],
        "properties": {
            "title": {"type": "string", "description": "2-3 words, uppercase-friendly, e.g. KOI LEAP"},
            "pitch": {"type": "string", "description": "one sentence a non-technical person enjoys reading"},
            "time": {"type": "string", "description": "where the time lives in the scene and how it looks"},
            "date": {"type": "string"},
            "battery": {"type": "string", "description": "which scene elements show the battery level and charging"},
            "disconnected": {"type": "string", "description": "what changes when the phone disconnects"},
            "minute_event": {"type": "string", "description": "2-3 sentences: what happens each minute and how it changes the time"},
            "ambient": {"type": "array", "items": {"type": "string"}, "maxItems": 3},
            "anchors": {"type": "string", "description": "key coordinates on the 200x228 screen, e.g. 'time box x20-180 y186-220; lanterns at (143,61) (165,64) (188,62)'"},
        },
    }}},
}

CONCEPT_PROMPT = """You're helping design an animated Pebble Time 2 watchface (200x228 pixels, 64 colors) made from the user's picture.

Read input/art.png (the pixel-art picture) and input/grid.png (the exact watch background, 3x, with a labelled 10px grid for coordinates).

The idea: the scene IS the watchface. The time, date, battery level and phone connection live inside the picture (a sign, a reflection, carved wood, neon, windows, lanterns, clouds...), and every minute something in the scene happens that physically changes the time, like Mario jumping into the "?" blocks of the classic Mario watchface.

Propose 3 genuinely different concepts for THIS picture. Ground each one in things actually visible in it (name them). Each needs a different minute mechanic. Constraints to respect:
- The time uses a 32px pixel font, about 160x34 px for "10:09". It needs a calm, readable area and must stay readable at rest.
- The date is tiny pixel text (about 6x10 px per character).
- The battery needs at least 3 visibly different levels plus charging, using scene elements.
- Small sprites (12-20 art pixels at 2x) animate well; big complex characters don't.
- One event per minute, about 3 seconds long.
Write for the person who took the photo: warm, concrete, no technical words."""


def run_concepts(req):
    job_id = req["job"]
    jd = JOBS / job_id
    out = jd / "concepts.json"
    write_json(out, {"state": "working", "started": time.time()})
    if not claude_configured():
        write_json(out, {"state": "error", "error": "Animated scenes aren't set up on this server yet (no Claude token)."})
        return
    prepare_inputs(jd)
    cmd = ["claude", "-p", CONCEPT_PROMPT, "--model", CONCEPT_MODEL, "--tools", "Read", "--max-turns", "6",
           "--output-format", "json", "--json-schema", json.dumps(CONCEPT_SCHEMA),
           "--no-session-persistence", "--disable-slash-commands", "--dangerously-skip-permissions"]
    try:
        p = subprocess.run(cmd, cwd=jd, env=claude_env(), capture_output=True, text=True, timeout=300)
        result = json.loads(p.stdout or "{}")
        data = result.get("structured_output")
        if isinstance(data, str):
            data = json.loads(data)
        if not data or len(data.get("concepts", [])) < 1:
            raise RuntimeError(f"no concepts in output (rc={p.returncode}): {(p.stdout or p.stderr)[-400:]}")
        write_json(out, {"state": "ready", "concepts": data["concepts"],
                         "cost_usd": result.get("total_cost_usd"), "finished": time.time()})
        log(f"{job_id}: concepts ready")
    except Exception as e:
        log(f"{job_id}: concepts failed: {e}")
        write_json(out, {"state": "error", "error": "Couldn't come up with ideas this time. Try again."})


# --- Build / revise -----------------------------------------------------------

def prepare_inputs(jd):
    """input/art.png (square art) and input/bg.png are written by the API; derive the grid view."""
    inp = jd / "input"
    grid, bg = inp / "grid.png", inp / "bg.png"
    if bg.exists() and (not grid.exists() or grid.stat().st_mtime < bg.stat().st_mtime):
        subprocess.run(["python3", str(KIT / "tools/grid.py"), str(inp / "bg.png"), str(inp / "grid.png")],
                       check=True, capture_output=True)


def prepare_project(jd):
    proj = jd / "project"
    if not proj.exists():
        shutil.copytree(KIT / "template", proj)
        shutil.copy(KIT / "engine/stage.c", proj / "src/c/stage.c")
        shutil.copy(KIT / "engine/stage.h", proj / "src/c/stage.h")
        pkg = read_json(proj / "package.json")
        pkg["pebble"]["uuid"] = str(uuid.uuid4())
        pkg["name"] = f"scene-{jd.name}"
        concept = read_json(jd / "concept.json", {})
        pkg["pebble"]["displayName"] = (concept.get("title") or "Living Scene").title()[:24]
        write_json(proj / "package.json", pkg)
    shutil.copy(jd / "input/bg.png", proj / "resources/images/bg.png")
    (jd / "captures").mkdir(exist_ok=True)


class Status:
    def __init__(self, jd):
        self.path = jd / "scene_status.json"
        self.data = read_json(self.path, {}) or {}
        self.lock = threading.Lock()

    def update(self, **kw):
        with self.lock:
            self.data.update(kw)
            self.data["updated_at"] = time.time()
            write_json(self.path, self.data)

    def add_line(self, text):
        text = " ".join(text.split())[:140].rstrip(".")
        with self.lock:
            lines = self.data.setdefault("lines", [])
            if text and (not lines or lines[-1]["text"] != text):
                lines.append({"t": time.time(), "text": text})
                self.data["lines"] = lines[-30:]
            self.data["updated_at"] = time.time()
            write_json(self.path, self.data)


def build_stage(jd, since):
    """Infer progress from what the agent has written (no model needed)."""
    proj, caps = jd / "project", jd / "captures"
    stage = 0
    if (proj / "CONCEPT.md").exists():
        stage = 1
    imgs = [p for p in (proj / "resources/images").glob("*.png") if p.name != "bg.png"]
    if stage >= 1 and imgs:
        stage = 2
    if (proj / "src/c/scene.c").exists():
        stage = max(stage, 3)
    previews = sorted(d for d in caps.glob("*") if d.is_dir() and d.name != "final" and d.stat().st_mtime >= since)
    if previews:
        stage = max(stage, 4 + min(len(previews) - 1, 1))
    if (caps / "final").exists() and (caps / "final").stat().st_mtime >= since:
        stage = max(stage, 6)
    return stage


def revise_stage(jd, since):
    caps = jd / "captures"
    stage = 0
    if (jd / "project/src/c/scene.c").stat().st_mtime >= since:
        stage = 1
    if any(d.stat().st_mtime >= since for d in caps.glob("*") if d.is_dir() and d.name != "final"):
        stage = 2
    if (caps / "final").exists() and (caps / "final").stat().st_mtime >= since:
        stage = 3
    return stage


def latest_preview(jd, since):
    candidates = []
    for p in (jd / "captures").glob("*/minute/rest.png"):
        candidates.append(p)
    for p in (jd / "captures").glob("*/rest.png"):
        candidates.append(p)
    candidates = [p for p in candidates if p.stat().st_mtime >= since]
    if not candidates:
        return None
    return str(max(candidates, key=lambda p: p.stat().st_mtime).relative_to(jd))


NARRATOR_PROMPT = """You write the live progress line for someone waiting while an AI builds their animated watchface from their photo.

Here is what it just did (newest last):
{events}

Write ONE line, at most 90 characters, present tense, plain and friendly, specific to what's happening (e.g. "Drawing the bat's wings wider so it reads as a bat"). No file names, no code words, don't mention AI or agents. Output only the line."""


def describe_event(ev):
    """One short plain description per stream-json event, for the narrator."""
    if ev.get("type") != "assistant":
        return None
    out = []
    for c in ev.get("message", {}).get("content", []):
        if c.get("type") == "text" and c.get("text", "").strip():
            out.append("said: " + c["text"].strip().replace("\n", " ")[:220])
        elif c.get("type") == "tool_use":
            inp = c.get("input", {})
            if c["name"] in ("Agent", "Task"):
                out.append("asked a helper: " + str(inp.get("description") or inp.get("prompt", ""))[:160])
            elif c["name"] == "Bash":
                out.append("ran: " + str(inp.get("description") or inp.get("command", ""))[:140])
            elif c["name"] in ("Write", "Edit"):
                out.append(f"edited {Path(str(inp.get('file_path', ''))).name}")
            elif c["name"] == "Read":
                out.append(f"looked at {Path(str(inp.get('file_path', ''))).name}")
    return "; ".join(out) or None


def narrate(events):
    if not events:
        return None
    prompt = NARRATOR_PROMPT.format(events="\n".join(f"- {e}" for e in events[-12:]))
    try:
        p = subprocess.run(["claude", "-p", prompt, "--model", NARRATOR_MODEL, "--tools", "", "--max-turns", "1",
                            "--no-session-persistence", "--disable-slash-commands"],
                           env=claude_env(), capture_output=True, text=True, timeout=60)
        line = (p.stdout or "").strip().splitlines()
        return line[0].strip().strip('"') if line else None
    except Exception:
        return None


def fallback_line(events):
    for e in reversed(events):
        if e.startswith("said: "):
            return e[6:].split(". ")[0][:110]
    return None


def run_agent(jd, status, cmd, timeout, stage_fn, since):
    """Run claude, stream its log, keep stage/preview/narration current. Returns the result event."""
    events, pending = [], []
    result = {}
    stop = threading.Event()

    def narrator():
        last = time.time()
        while not stop.wait(3):
            status.update(stage=stage_fn(jd, since), preview=latest_preview(jd, since))
            if pending and time.time() - last >= NARRATE_EVERY:
                batch = events[-12:]
                pending.clear()
                last = time.time()
                line = narrate(batch) or fallback_line(batch)
                if line:
                    status.add_line(line)

    t = threading.Thread(target=narrator, daemon=True)
    t.start()
    logf = open(jd / "agent-log.jsonl", "a")
    proc = subprocess.Popen(cmd, cwd=jd, env=claude_env(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, start_new_session=True)
    deadline = time.time() + timeout
    killer = threading.Timer(timeout, lambda: os.killpg(proc.pid, signal.SIGTERM))
    killer.start()
    turns = 0
    try:
        for line in proc.stdout:
            logf.write(line)
            logf.flush()
            try:
                ev = json.loads(line)
            except ValueError:
                continue
            if ev.get("type") == "assistant":
                turns += 1
                d = describe_event(ev)
                if d:
                    events.append(d)
                    pending.append(d)
            elif ev.get("type") == "result":
                result = ev
            if turns % 5 == 0:
                status.update(turns=turns)
        proc.wait()
    finally:
        killer.cancel()
        stop.set()
        t.join(timeout=5)
        logf.close()
    if time.time() >= deadline:
        result.setdefault("subtype", "timeout")
    result["returncode"] = proc.returncode
    return result


LIMIT_RE = re.compile(r"(hit your [a-z ]*limit|usage limit|limit reached)", re.I)
RESET_RE = re.compile(r"resets\s+(\d{1,2})(?::(\d{2}))?\s*(am|pm)?", re.I)


def usage_limited(result):
    """Claude Code reports a hit usage limit as a normal 'success' whose text is the limit message."""
    text = str(result.get("result", ""))
    return bool(LIMIT_RE.search(text)) and len(text) < 300, text


def reset_time(text):
    """'... resets 8:50am (UTC)' -> epoch seconds of the next such time (UTC), or None."""
    m = RESET_RE.search(text)
    if not m:
        return None
    hour, minute, ampm = int(m.group(1)), int(m.group(2) or 0), (m.group(3) or "").lower()
    if ampm == "pm" and hour < 12:
        hour += 12
    if ampm == "am" and hour == 12:
        hour = 0
    now = datetime.now(timezone.utc)
    t = now.replace(hour=hour % 24, minute=minute, second=0, microsecond=0)
    if t <= now:
        t += timedelta(days=1)
    return t.timestamp()


def finalize(jd, version, status):
    status.update(stage=len(status.data.get("stages", [])) - 1)
    out = jd / "out" / f"v{version}"
    p = subprocess.run([str(KIT / "tools/finalize.sh"), str(jd), str(out)], capture_output=True, text=True,
                       env=claude_env(), timeout=600)
    if p.returncode != 0:
        raise RuntimeError("packing failed: " + (p.stdout + p.stderr)[-600:])
    return out


def run_build(req):
    job_id = req["job"]
    jd = JOBS / job_id
    status = Status(jd)
    resume = req["kind"] == "resume"
    kind = status.data.get("kind", "build") if resume else req["kind"]
    revise = kind == "revise"
    if resume:
        version = int(status.data.get("version") or 1)
        since = float(status.data.get("started_at") or time.time())
        status.update(state="running", queue_position=0, finished_at=None, error=None, paused_until=None)
        status.add_line("Picking up where it left off")
    else:
        version = int(status.data.get("version") or 0) + 1 if revise else 1
        since = time.time()
        status.update(state="running", kind=kind, version=version, stage=0, queue_position=0,
                      stages=REVISE_STAGES if revise else BUILD_STAGES, started_at=since, finished_at=None,
                      error=None, paused_until=None, lines=[] if not revise else status.data.get("lines", []),
                      turns=0)
    if not claude_configured():
        status.update(state="error", error="Animated scenes aren't set up on this server yet (no Claude token).")
        return
    try:
        prepare_inputs(jd)
        base = ["--model", DIRECTOR_MODEL, "--max-turns", str(MAX_TURNS), "--dangerously-skip-permissions",
                "--output-format", "stream-json", "--verbose"]
        if resume:
            session = status.data.get("session_id")
            if not session:
                raise RuntimeError("no agent session to resume")
            prompt = ("You were paused by a usage limit. Continue exactly where you left off, following the "
                      "living-scene workflow to the end (don't redo finished steps; if the critic already "
                      "reviewed, apply its fixes rather than asking again). Stop once project/RESULT.md is written.")
            cmd = ["claude", "-p", prompt, "--resume", session] + base
            result = run_agent(jd, status, cmd, BUILD_TIMEOUT, revise_stage if revise else build_stage, since)
        elif revise:
            session = status.data.get("session_id")
            if not session:
                raise RuntimeError("no agent session to resume")
            feedback = (req.get("feedback") or status.data.get("feedback") or "").strip()[:1500]
            prompt = (f"The user looked at version {version - 1} of this watchface and asked for changes:\n\n"
                      f"\"{feedback}\"\n\nMake those changes and keep everything they didn't mention. "
                      f"Preview as r{version}-1 and check the result yourself (the user's feedback is the review, "
                      "so don't call the critic). Then run the final emulator check as `final`, update "
                      "project/RESULT.md and stop.")
            status.add_line("Reading your notes")
            cmd = ["claude", "-p", prompt, "--resume", session] + base
            result = run_agent(jd, status, cmd, REVISE_TIMEOUT, revise_stage, since)
        else:
            # A new build (e.g. a different concept) starts from a clean project.
            for d in ("project", "captures", "out"):
                shutil.rmtree(jd / d, ignore_errors=True)
            (jd / ".critic-used").unlink(missing_ok=True)
            prepare_project(jd)
            session = str(uuid.uuid4())
            status.update(session_id=session)
            concept = read_json(jd / "concept.json", {})
            tweak = (concept.get("tweak") or "").strip()
            prompt = ("Build the living-scene watchface for this job. Use the living-scene skill and follow its "
                      "workflow and the bar. The user picked the concept in concept.json"
                      + (f" and added this note, which wins over everything else: \"{tweak}\"" if tweak else "")
                      + ". Work autonomously; nobody will answer questions. Stop once project/RESULT.md is written.")
            status.add_line(f"Starting on “{concept.get('title', 'your scene').title()}”")
            cmd = ["claude", "-p", prompt, "--session-id", session] + base
            result = run_agent(jd, status, cmd, BUILD_TIMEOUT, build_stage, since)

        status.update(turns=result.get("num_turns"), cost_usd=result.get("total_cost_usd"),
                      agent_result=result.get("subtype"))
        limited, text = usage_limited(result)
        if limited:
            until = reset_time(text)
            when = datetime.fromtimestamp(until, timezone.utc).strftime("%H:%M UTC") if until else "later"
            status.update(state="paused", finished_at=time.time(), paused_until=until,
                          error=f"Paused: the Claude usage limit was reached. It resumes automatically at {when}.")
            status.add_line("Paused until the usage limit resets")
            log(f"{job_id}: paused by usage limit until {when}")
            return
        if not (jd / "project/src/c/scene.c").exists():
            raise RuntimeError(f"the agent stopped before writing the scene ({result.get('subtype')})")
        status.add_line("Packing your watchface")
        out = finalize(jd, version, status)
        status.update(state="done", finished_at=time.time(), outputs=str(out.relative_to(jd)),
                      stage=len(status.data["stages"]), preview=f"out/v{version}/rest.png")
        log(f"{job_id}: v{version} done in {(time.time() - since) / 60:.1f} min, {result.get('num_turns')} turns")
    except Exception as e:
        log(f"{job_id}: {req['kind']} failed: {e}\n{traceback.format_exc()}")
        status.update(state="error", error=str(e)[:400], finished_at=time.time())


# --- Queue ---------------------------------------------------------------------

def main():
    QUEUE.mkdir(parents=True, exist_ok=True)
    seed_agent_home()
    write_health()

    concepts = ThreadPoolExecutor(max_workers=2)
    waiting = []
    active = set()
    lock = threading.Lock()

    def enqueue(req, note=None):
        with lock:
            if req["job"] in active or any(r["job"] == req["job"] for r in waiting):
                return
            waiting.append(req)
            position = len(waiting)
        st = Status(JOBS / req["job"])
        st.update(state="queued", kind=req["kind"], queue_position=position, error=None)
        if note:
            st.add_line(note)

    def refresh_positions():
        for i, r in enumerate(waiting):
            Status(JOBS / r["job"]).update(queue_position=i + 1)

    def build_worker():
        while True:
            with lock:
                req = waiting.pop(0) if waiting else None
                if req:
                    active.add(req["job"])
                    refresh_positions()
            if not req:
                time.sleep(1)
                continue
            try:
                run_build(req)
            finally:
                with lock:
                    active.discard(req["job"])

    # Builds a previous container was running (or had queued) start again from the top.
    for st in sorted(JOBS.glob("*/scene_status.json"), key=lambda p: p.stat().st_mtime):
        d = read_json(st, {})
        if d.get("state") in ("running", "queued") and JOB_ID_RE.match(st.parent.name):
            req = {"job": st.parent.name, "kind": d.get("kind") or "build", "feedback": d.get("feedback", "")}
            if d.get("state") == "running" and d.get("session_id") and req["kind"] == "build" and d.get("turns"):
                req["kind"] = "resume"  # continue the same session rather than starting over
            if req["kind"] == "revise" and not req["feedback"]:
                # Nothing to act on: go back to the finished version.
                d.update(state="done" if d.get("outputs") else "error", error=None if d.get("outputs") else
                         "Interrupted by a server update. Try again.")
                write_json(st, d)
                continue
            if req["kind"] == "revise" and not d.get("session_id"):
                req["kind"] = "build"
            enqueue(req, "Picking up again after a server update")

    for _ in range(MAX_BUILDS):
        threading.Thread(target=build_worker, daemon=True).start()
    log(f"scene runner up (claude configured: {claude_configured()}, {MAX_BUILDS} concurrent builds)")

    last_health = 0
    while True:
        for f in sorted(QUEUE.glob("*.json")):
            req = read_json(f)
            f.unlink(missing_ok=True)
            if not req or not JOB_ID_RE.match(str(req.get("job", ""))):
                continue
            log(f"{req['job']}: {req.get('kind')} requested")
            if req.get("kind") == "concepts":
                concepts.submit(run_concepts, req)
            elif req.get("kind") in ("build", "revise", "resume"):
                enqueue(req)
        if time.time() - last_health > 30:
            write_health()
            last_health = time.time()
            # Paused by a usage limit: resume a couple of minutes after it resets.
            for st in JOBS.glob("*/scene_status.json"):
                d = read_json(st, {})
                until = d.get("paused_until")
                if d.get("state") == "paused" and until and time.time() > until + 120:
                    enqueue({"job": st.parent.name, "kind": "resume"})
        time.sleep(1)


if __name__ == "__main__":
    main()
