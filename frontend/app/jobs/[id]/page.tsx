"use client";

import { use, useEffect, useState } from "react";
import { useRouter } from "next/navigation";
import BuildView from "@/components/BuildView";
import ConceptPicker from "@/components/ConceptPicker";
import DitherReveal from "@/components/DitherReveal";
import DitherWipe from "@/components/DitherWipe";
import PixelButton from "@/components/PixelButton";
import ResultView from "@/components/ResultView";
import ScreenCard from "@/components/ScreenCard";
import UploadForm from "@/components/UploadForm";
import Waiting from "@/components/Waiting";
import Watch from "@/components/Watch";
import { getJSON, postJSON, type ConceptsState, type SceneStatus } from "@/lib/api";
import { usePoll } from "@/lib/motion";
import styles from "@/components/pixel-ui.module.css";

type Phase =
  | "loading"
  | "styling"
  | "look"
  | "retry"
  | "concepts"
  | "building"
  | "result"
  | "revise"
  | "still-building"
  | "still-done"
  | "error";

const STEP: Record<Phase, number> = {
  loading: 1,
  styling: 1,
  look: 1,
  retry: 1,
  concepts: 2,
  building: 3,
  result: 4,
  revise: 5,
  "still-building": 4,
  "still-done": 4,
  error: 1,
};

export default function JobPage({ params }: { params: Promise<{ id: string }> }) {
  const { id } = use(params);
  const router = useRouter();
  const [phase, setPhase] = useState<Phase>("loading");
  const [error, setError] = useState("");
  const [guidance, setGuidance] = useState("");
  const [scene, setScene] = useState<SceneStatus | undefined>();
  const [animated, setAnimated] = useState(true); // is the scene runner set up?
  const [feedback, setFeedback] = useState("");
  const [busy, setBusy] = useState(false);

  // Work out where this job is, so a reloaded link lands on the right step.
  useEffect(() => {
    (async () => {
      getJSON<{ guidance?: string }>(`/api/jobs/${id}/meta`).then((m) => setGuidance(m.guidance ?? "")).catch(() => {});
      getJSON<{ claude_configured: boolean }>(`/api/scene/health`)
        .then((h) => setAnimated(h.claude_configured))
        .catch(() => setAnimated(false));
      try {
        const avatar = await getJSON<{ state: string; message?: string }>(`/api/jobs/${id}/avatar-status`);
        if (avatar.state === "error") {
          setError(avatar.message || "Couldn't make the pixel art.");
          return setPhase("error");
        }
        if (avatar.state !== "ready") return setPhase("styling");
        const s = await getJSON<SceneStatus>(`/api/jobs/${id}/scene/status`);
        setScene(s);
        if (["queued", "running", "paused", "error"].includes(s.state)) return setPhase("building");
        if (s.state === "done") return setPhase("result");
        const c = await getJSON<ConceptsState>(`/api/jobs/${id}/scene/concepts`).catch(() => ({ state: "unknown" }));
        setPhase(c.state === "ready" || c.state === "working" ? "concepts" : "look");
      } catch {
        setError("This watchface doesn't exist (anymore).");
        setPhase("error");
      }
    })();
  }, [id]);

  usePoll(
    async () => {
      const a = await getJSON<{ state: string; message?: string }>(`/api/jobs/${id}/avatar-status`);
      if (a.state === "ready") setPhase("look");
      if (a.state === "error") {
        setError(a.message || "Couldn't make the pixel art.");
        setPhase("error");
      }
    },
    2000,
    phase === "styling",
  );

  usePoll(
    async () => {
      const s = await getJSON<{ state: string; message?: string }>(`/api/jobs/${id}/status`);
      if (s.state === "done") setPhase("still-done");
      if (s.state === "error") {
        setError(s.message || "The build failed.");
        setPhase("error");
      }
    },
    2500,
    phase === "still-building",
  );

  async function buildStill() {
    setBusy(true);
    try {
      const s = await getJSON<{ state: string }>(`/api/jobs/${id}/status`).catch(() => ({ state: "unknown" }));
      if (s.state === "unknown") await postJSON(`/api/jobs/${id}/build`);
      setPhase(s.state === "done" ? "still-done" : "still-building");
    } catch (e) {
      setError((e as Error).message);
      setPhase("error");
    } finally {
      setBusy(false);
    }
  }

  async function sendRevision() {
    setBusy(true);
    try {
      await postJSON(`/api/jobs/${id}/scene/revise`, { feedback });
      setScene(undefined);
      setFeedback("");
      setPhase("building");
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }

  let title = "";
  let lead: string | undefined;
  let body: React.ReactNode = null;

  switch (phase) {
    case "loading":
      title = "Loading";
      break;

    case "styling":
      title = "Painting your pixel art";
      body = <Waiting label="Turning your photo into pixel art" typical="20–40 seconds" />;
      break;

    case "look":
      title = "Your pixel scene";
      lead = "This is the picture your watchface is made from, exactly as the watch shows it.";
      body = (
        <div className={styles.stack}>
          <Watch>
            <DitherReveal src={`/api/jobs/${id}/scene_bg.png`} alt="Your pixel-art scene" />
          </Watch>
          <PixelButton onClick={() => setPhase("concepts")} disabled={!animated}>
            ▶ Make it alive
          </PixelButton>
          {!animated && <p className={styles.note}>Animated scenes aren&apos;t switched on for this server yet.</p>}
          <PixelButton variant="secondary" onClick={buildStill} disabled={busy}>
            Just a still watchface
          </PixelButton>
          <PixelButton variant="ghost" onClick={() => setPhase("retry")}>
            Try a different photo or style
          </PixelButton>
        </div>
      );
      break;

    case "retry":
      title = "Try another take";
      lead = "Change the guidance, or pick a new photo.";
      body = (
        <div className={styles.stack}>
          <UploadForm
            key={guidance}
            submitLabel="▶ Make pixel art"
            sourceJobId={id}
            initialGuidance={guidance}
            onJobCreated={(newId) => router.push(`/jobs/${newId}`)}
          />
          <PixelButton variant="ghost" onClick={() => setPhase("look")}>
            Back to this one
          </PixelButton>
        </div>
      );
      break;

    case "concepts":
      title = "Pick what happens";
      lead = "Three ideas for your scene. Each one says where the time lives and what happens every minute.";
      body = <ConceptPicker jobId={id} onStarted={() => setPhase("building")} />;
      break;

    case "building":
      title = scene?.kind === "revise" ? "Making your changes" : "Building your scene";
      body = (
        <BuildView
          jobId={id}
          initial={scene}
          onDone={(s) => {
            setScene(s);
            setPhase("result");
          }}
          onShowStill={buildStill}
          onBackToConcepts={() => setPhase("concepts")}
        />
      );
      break;

    case "result":
      title = scene?.concept?.title ? scene.concept.title.toUpperCase() : "Your watchface";
      body = scene ? <ResultView jobId={id} status={scene} onRevise={() => setPhase("revise")} /> : null;
      break;

    case "revise":
      title = "Ask for changes";
      lead = "It picks up where it left off, so changes are quicker than a new build.";
      body = (
        <div className={styles.stack}>
          <label className={styles.fieldLabel} htmlFor="feedback">
            What should change?
          </label>
          <textarea
            id="feedback"
            className={styles.textarea}
            placeholder="e.g. make the bat bigger and slower, keep the neon pink"
            value={feedback}
            maxLength={1500}
            onChange={(e) => setFeedback(e.target.value)}
          />
          {error && <div className={styles.errorBox}>{error}</div>}
          <PixelButton onClick={sendRevision} disabled={busy || !feedback.trim()}>
            {busy ? "Sending..." : "▶ Make changes · about 5 min"}
          </PixelButton>
          <PixelButton variant="ghost" onClick={() => setPhase("result")}>
            Back to the watchface
          </PixelButton>
        </div>
      );
      break;

    case "still-building":
      title = "Building your still watchface";
      body = <Waiting label="Packing your pixel art into a watchface" typical="under a minute" />;
      break;

    case "still-done":
      title = "Your still watchface";
      body = (
        <div className={styles.stack}>
          <Watch>
            {/* eslint-disable-next-line @next/next/no-img-element */}
            <img src={`/api/jobs/${id}/screenshot.png`} alt="Your watchface" />
          </Watch>
          <PixelButton href={`/api/jobs/${id}/download`} download>
            ⬇ Download .pbw
          </PixelButton>
          <div className={styles.qrBox}>
            {/* eslint-disable-next-line @next/next/no-img-element */}
            <img src={`/api/jobs/${id}/qr.png`} alt="QR code to download on your phone" />
          </div>
          <ol className={styles.installSteps}>
            <li>Scan the code with your phone, or download the file there.</li>
            <li>
              Open it with the <b>Pebble</b> app. Turn on Developer Mode if it asks.
            </li>
          </ol>
          {animated && (
            <PixelButton variant="secondary" onClick={() => setPhase(scene?.state && scene.state !== "none" ? "building" : "concepts")}>
              {scene?.state && scene.state !== "none" ? "Back to the animated one" : "Make it alive instead"}
            </PixelButton>
          )}
        </div>
      );
      break;

    case "error":
      title = "Something went wrong";
      body = (
        <div className={styles.stack}>
          <div className={styles.errorBox}>{error}</div>
          <PixelButton onClick={() => router.push("/")}>← Start over</PixelButton>
        </div>
      );
      break;
  }

  return (
    <DitherWipe swapKey={phase}>
      <ScreenCard step={STEP[phase]} title={title} lead={lead}>
        {body}
      </ScreenCard>
    </DitherWipe>
  );
}
