"use client";

import { useLayoutEffect, useRef } from "react";
import { bayerAt, usePrefersReducedMotion } from "@/lib/motion";
import styles from "./pixel-ui.module.css";

const CELL = 8; // px per dither cell
const DURATION = 280; // ms

/**
 * Screen transition: whenever `swapKey` changes, the new screen appears
 * behind a full cover of night-colored cells that dissolves in Bayer order
 * over 280ms, in 17 hard steps. Reduced motion: instant.
 */
export default function DitherWipe({ swapKey, children }: { swapKey: string; children: React.ReactNode }) {
  const hostRef = useRef<HTMLDivElement>(null);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const firstRun = useRef(true);
  const reduce = usePrefersReducedMotion();

  // Layout effect: the cover is painted before the browser shows the new screen.
  useLayoutEffect(() => {
    if (firstRun.current) {
      firstRun.current = false;
      return;
    }
    const canvas = canvasRef.current;
    const host = hostRef.current;
    if (!canvas || !host || reduce) return;
    const w = Math.ceil(host.clientWidth / CELL);
    const h = Math.ceil(host.clientHeight / CELL);
    canvas.width = w;
    canvas.height = h;
    const ctx = canvas.getContext("2d");
    if (!ctx) return;
    const draw = (level: number) => {
      ctx.clearRect(0, 0, w, h);
      ctx.fillStyle = "#0b0620";
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (bayerAt(x, y) < level) ctx.fillRect(x, y, 1, 1);
    };
    draw(16);
    const start = performance.now();
    let raf = 0;
    const tick = (now: number) => {
      const p = Math.min(1, (now - start) / DURATION);
      draw(16 - Math.floor(p * 17));
      if (p < 1) raf = requestAnimationFrame(tick);
      else ctx.clearRect(0, 0, w, h);
    };
    raf = requestAnimationFrame(tick);
    // Move keyboard/screen-reader focus to the new screen's heading.
    host.querySelector<HTMLElement>("[data-autofocus]")?.focus({ preventScroll: true });
    return () => cancelAnimationFrame(raf);
  }, [swapKey, reduce]);

  return (
    <div ref={hostRef} className={styles.wipeHost}>
      {children}
      <canvas ref={canvasRef} className={styles.wipe} aria-hidden="true" />
    </div>
  );
}
