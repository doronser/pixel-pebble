"use client";

import { useState } from "react";
import { getJSON, postJSON, sceneFile, type SceneStatus } from "@/lib/api";
import { usePoll } from "@/lib/motion";
import DitherReveal from "./DitherReveal";
import PixelButton from "./PixelButton";
import SegmentedProgress from "./SegmentedProgress";
import Watch from "./Watch";
import styles from "./pixel-ui.module.css";

function clock(seconds: number) {
  const s = Math.max(0, Math.floor(seconds));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

export default function BuildView({
  jobId,
  initial,
  onDone,
  onShowStill,
  onBackToConcepts,
}: {
  jobId: string;
  initial?: SceneStatus;
  onDone: (s: SceneStatus) => void;
  onShowStill: () => void;
  onBackToConcepts: () => void;
}) {
  const [status, setStatus] = useState<SceneStatus>(initial ?? { state: "queued" });
  const [stillReady, setStillReady] = useState(false);
  const [now, setNow] = useState(() => Date.now());

  const live = status.state === "queued" || status.state === "running" || status.state === "paused";
  usePoll(
    async () => {
      const s = await getJSON<SceneStatus>(`/api/jobs/${jobId}/scene/status`);
      setStatus(s);
      setNow(Date.now());
      if (s.state === "done") onDone(s);
    },
    2500,
    live,
  );
  usePoll(
    async () => {
      const s = await getJSON<{ state: string }>(`/api/jobs/${jobId}/status`);
      setStillReady(s.state === "done");
    },
    5000,
    live && !stillReady,
  );

  async function retry() {
    if (status.kind === "revise") return onBackToConcepts();
    try {
      await postJSON(`/api/jobs/${jobId}/scene/build`, { retry: true });
      setStatus({ state: "queued" });
    } catch {
      onBackToConcepts();
    }
  }

  const stages = status.stages ?? [];
  const stage = status.stage ?? 0;
  const lines = status.lines ?? [];
  const elapsed = status.started_at ? now / 1000 - status.started_at : 0;

  async function resume() {
    try {
      await postJSON(`/api/jobs/${jobId}/scene/resume`);
      setStatus({ ...status, state: "queued", queue_position: 0 });
    } catch {
      // stays paused; the runner resumes it on its own after the reset
    }
  }

  if (status.state === "paused") {
    return (
      <div className={styles.stack}>
        <SegmentedProgress total={Math.max(stages.length, 1)} done={stage} active={false} />
        <div className={styles.errorBox}>{status.error || "Paused."}</div>
        <p className={styles.note}>
          Nothing is lost: it picks up exactly where it stopped. You can close this page.
        </p>
        <PixelButton onClick={resume}>▶ Resume now</PixelButton>
        {stillReady && (
          <PixelButton variant="ghost" onClick={onShowStill}>
            Install the still version meanwhile
          </PixelButton>
        )}
      </div>
    );
  }

  if (status.state === "error") {
    return (
      <div className={styles.stack}>
        <div className={styles.errorBox}>{status.error || "The build stopped."}</div>
        <PixelButton onClick={retry}>↻ Try again</PixelButton>
        <PixelButton variant="secondary" onClick={onBackToConcepts}>
          Pick another concept
        </PixelButton>
        {stillReady && (
          <PixelButton variant="ghost" onClick={onShowStill}>
            Install the still version instead
          </PixelButton>
        )}
      </div>
    );
  }

  return (
    <div className={styles.stack}>
      <SegmentedProgress total={Math.max(stages.length, 1)} done={stage} active={status.state === "running"} />
      <div className={styles.meta}>
        <span>
          {status.state === "queued"
            ? status.queue_position
              ? `IN LINE · ${status.queue_position} AHEAD`
              : "STARTING"
            : (stages[stage] ?? "WORKING").toUpperCase()}
        </span>
        <span>{status.state === "running" ? clock(elapsed) : ""}</span>
      </div>

      <Watch caption={status.preview ? "Latest look from the build" : "Your scene will appear here"}>
        {status.preview ? (
          <DitherReveal key={status.preview} src={sceneFile(jobId, status.preview, status.updated_at)} alt="Latest preview" />
        ) : null}
      </Watch>

      <div className={styles.log} aria-live="polite">
        {lines.slice(-3, -1).map((l) => (
          <span key={l.t} className={styles.logOld}>
            {l.text}
          </span>
        ))}
        <span className={styles.logNow}>
          {status.state === "queued"
            ? status.queue_position
              ? `Waiting for ${status.queue_position === 1 ? "another watchface" : `${status.queue_position} other watchfaces`} to finish building first`
              : "Starting up"
            : (lines.at(-1)?.text ?? "Getting ready")}
        </span>
      </div>

      {stages.length > 0 && (
        <ol className={styles.stages}>
          {stages.map((s, i) => (
            <li key={s} data-state={i < stage ? "done" : i === stage ? "current" : "todo"}>
              {s}
            </li>
          ))}
        </ol>
      )}

      <p className={styles.note}>
        {status.state === "queued"
          ? "Watchfaces are built one at a time. Yours starts as soon as the one ahead is done."
          : "Usually 15–25 minutes."}{" "}
        You can close this page and come back to the same link.
      </p>
      {stillReady && (
        <PixelButton variant="secondary" onClick={onShowStill}>
          A still version is ready to install now
        </PixelButton>
      )}
    </div>
  );
}
