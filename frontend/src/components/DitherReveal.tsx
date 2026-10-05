"use client";

import { useEffect, useRef } from "react";
import { bayerAt, usePrefersReducedMotion } from "@/lib/motion";

const STEP_MS = 56; // 17 steps ≈ 950ms

/**
 * Shows an image by revealing it through the 4x4 Bayer thresholds on its 2x
 * art grid, the way the pipeline dithers the art. Re-runs when `src` changes.
 */
export default function DitherReveal({ src, alt, width = 200, height = 228 }: {
  src: string;
  alt: string;
  width?: number;
  height?: number;
}) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const reduce = usePrefersReducedMotion();

  useEffect(() => {
    const canvas = canvasRef.current;
    const ctx = canvas?.getContext("2d");
    if (!canvas || !ctx) return;
    let timer: ReturnType<typeof setInterval> | undefined;
    let cancelled = false;
    const img = new Image();
    img.onload = () => {
      if (cancelled) return;
      const off = document.createElement("canvas");
      off.width = width;
      off.height = height;
      const octx = off.getContext("2d");
      if (!octx) return;
      octx.imageSmoothingEnabled = false;
      octx.drawImage(img, 0, 0, width, height);
      const art = octx.getImageData(0, 0, width, height);
      const frame = ctx.createImageData(width, height);
      const paint = (level: number) => {
        for (let y = 0; y < height; y++)
          for (let x = 0; x < width; x++) {
            const i = (y * width + x) * 4;
            const on = bayerAt(x >> 1, y >> 1) < level;
            frame.data[i] = on ? art.data[i] : 11;
            frame.data[i + 1] = on ? art.data[i + 1] : 6;
            frame.data[i + 2] = on ? art.data[i + 2] : 32;
            frame.data[i + 3] = 255;
          }
        ctx.putImageData(frame, 0, 0);
      };
      if (reduce) {
        paint(16);
        return;
      }
      let level = 0;
      paint(0);
      timer = setInterval(() => {
        level += 1;
        paint(level);
        if (level >= 16 && timer) clearInterval(timer);
      }, STEP_MS);
    };
    img.src = src;
    return () => {
      cancelled = true;
      if (timer) clearInterval(timer);
    };
  }, [src, width, height, reduce]);

  return <canvas ref={canvasRef} width={width} height={height} role="img" aria-label={alt} />;
}
