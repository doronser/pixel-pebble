"use client";

import { useState } from "react";
import { sceneFile, type SceneStatus } from "@/lib/api";
import PixelButton from "./PixelButton";
import Watch from "./Watch";
import styles from "./pixel-ui.module.css";

const VIEWS: { file: string; label: string }[] = [
  { file: "minute.gif", label: "Every minute" },
  { file: "tap.gif", label: "Wrist flick" },
  { file: "launch.gif", label: "Opening" },
  { file: "rest.png", label: "At rest" },
  { file: "state-battery15.png", label: "Battery low" },
  { file: "state-charging.png", label: "Charging" },
  { file: "state-bt-off.png", label: "Phone disconnected" },
];

export default function ResultView({
  jobId,
  status,
  onRevise,
}: {
  jobId: string;
  status: SceneStatus;
  onRevise: () => void;
}) {
  const latest = status.version ?? 1;
  const [version, setVersion] = useState(latest);
  const files = version === latest ? (status.files ?? []) : VIEWS.map((v) => v.file);
  const views = VIEWS.filter((v) => files.includes(v.file));
  const [view, setView] = useState(views[0]?.file ?? "rest.png");
  const concept = status.concept;
  const base = `out/v${version}`;

  return (
    <div className={styles.stack}>
      <Watch>
        {/* eslint-disable-next-line @next/next/no-img-element */}
        <img src={sceneFile(jobId, `${base}/${view}`, status.updated_at)} alt={`Watchface: ${view}`} />
      </Watch>
      <div className={styles.chips} role="group" aria-label="Preview">
        {views.map((v) => (
          <button key={v.file} className={styles.chip} aria-pressed={view === v.file} onClick={() => setView(v.file)}>
            {v.label}
          </button>
        ))}
      </div>
      {concept && <p className={styles.lead}>{concept.pitch}</p>}

      {latest > 1 && (
        <div className={styles.versions} role="group" aria-label="Version">
          {Array.from({ length: latest }, (_, i) => i + 1).map((v) => (
            <button key={v} className={styles.chip} aria-pressed={v === version} onClick={() => setVersion(v)}>
              v{v}
            </button>
          ))}
        </div>
      )}

      <PixelButton href={`/api/jobs/${jobId}/scene/download?v=${version}`} download>
        ⬇ Download .pbw
      </PixelButton>
      <div className={styles.qrBox}>
        {/* eslint-disable-next-line @next/next/no-img-element */}
        <img src={`/api/jobs/${jobId}/scene/qr.png?v=${version}`} alt="QR code to download on your phone" />
      </div>
      <ol className={styles.installSteps}>
        <li>
          Scan the code with your phone, or download the file there.
        </li>
        <li>
          Open it with the <b>Pebble</b> app. Turn on Developer Mode if it asks.
        </li>
        <li>Pick it on the watch. Flick your wrist to see it move.</li>
      </ol>
      <PixelButton variant="secondary" onClick={onRevise}>
        Ask for changes
      </PixelButton>
    </div>
  );
}
