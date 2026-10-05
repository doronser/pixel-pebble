"use client";

import { useEffect, useState } from "react";
import { getJSON, postJSON, type ConceptsState } from "@/lib/api";
import { usePoll } from "@/lib/motion";
import PixelButton from "./PixelButton";
import Waiting from "./Waiting";
import styles from "./pixel-ui.module.css";

export default function ConceptPicker({ jobId, onStarted }: { jobId: string; onStarted: () => void }) {
  const [data, setData] = useState<ConceptsState>({ state: "working" });
  const [picked, setPicked] = useState(0);
  const [tweak, setTweak] = useState("");
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    postJSON<ConceptsState>(`/api/jobs/${jobId}/scene/concepts`)
      .then(setData)
      .catch((e: Error) => setData({ state: "error", error: e.message }));
  }, [jobId]);

  usePoll(
    async () => setData(await getJSON<ConceptsState>(`/api/jobs/${jobId}/scene/concepts`)),
    2000,
    data.state === "working",
  );

  async function moreIdeas() {
    setData({ state: "working" });
    setPicked(0);
    await postJSON(`/api/jobs/${jobId}/scene/concepts?again=true`).catch(() => {});
  }

  async function build() {
    setBusy(true);
    setError(null);
    try {
      await postJSON(`/api/jobs/${jobId}/scene/build`, { concept: picked, tweak });
      onStarted();
    } catch (e) {
      setError((e as Error).message);
      setBusy(false);
    }
  }

  if (data.state === "working") {
    return <Waiting label="Looking at your scene for ideas" typical="about 2 minutes" />;
  }
  if (data.state === "error" || !data.concepts?.length) {
    return (
      <div className={styles.stack}>
        <div className={styles.errorBox}>{data.error || "Couldn't come up with ideas this time."}</div>
        <PixelButton onClick={moreIdeas}>↻ Try again</PixelButton>
      </div>
    );
  }

  return (
    <div className={styles.stack}>
      <div className={styles.concepts} role="radiogroup" aria-label="Concepts">
        {data.concepts.map((c, i) => (
          <button
            key={c.title + i}
            className={styles.concept}
            role="radio"
            aria-checked={i === picked}
            onClick={() => setPicked(i)}
          >
            <span className={styles.conceptTitle}>{c.title.toUpperCase()}</span>
            <span className={styles.conceptPitch}>{c.pitch}</span>
            <dl className={styles.conceptFacts}>
              <dt>Time</dt>
              <dd>{c.time}</dd>
              <dt>Minute</dt>
              <dd>{c.minute_event}</dd>
              <dt>Battery</dt>
              <dd>{c.battery}</dd>
            </dl>
          </button>
        ))}
      </div>
      <label className={styles.fieldLabel} htmlFor="tweak">
        Anything to change? (optional)
      </label>
      <textarea
        id="tweak"
        className={styles.textarea}
        placeholder="e.g. make it night time, keep the time at the top"
        value={tweak}
        maxLength={500}
        onChange={(e) => setTweak(e.target.value)}
      />
      {error && <div className={styles.errorBox}>{error}</div>}
      <PixelButton onClick={build} disabled={busy}>
        {busy ? "Starting..." : "▶ Build it · about 15 min"}
      </PixelButton>
      <PixelButton variant="ghost" onClick={moreIdeas}>
        Show me other ideas
      </PixelButton>
    </div>
  );
}
