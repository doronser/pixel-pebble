"use client";

import { useEffect, useState } from "react";
import styles from "./pixel-ui.module.css";

/**
 * For waits without real progress events (a single model call): say what's
 * happening, how long it usually takes, and how long it's been. No fake bar.
 */
export default function Waiting({ label, typical }: { label: string; typical: string }) {
  const [start] = useState(() => Date.now());
  const [now, setNow] = useState(start);
  useEffect(() => {
    const id = setInterval(() => setNow(Date.now()), 1000);
    return () => clearInterval(id);
  }, []);
  const s = Math.floor((now - start) / 1000);
  return (
    <div className={styles.stack} role="status">
      <div className={styles.log}>
        <span className={styles.logNow}>{label}</span>
      </div>
      <div className={styles.meta}>
        <span>USUALLY {typical.toUpperCase()}</span>
        <span>
          {Math.floor(s / 60)}:{String(s % 60).padStart(2, "0")}
        </span>
      </div>
    </div>
  );
}
