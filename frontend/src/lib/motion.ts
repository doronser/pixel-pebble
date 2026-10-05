"use client";

import { useEffect, useRef, useSyncExternalStore } from "react";

// The same 4x4 Bayer threshold matrix the art pipeline uses to dither onto
// Pebble's 64 colors. Transitions and reveals step through it, so motion on
// the site looks like it's made of the same pixels as the watchfaces.
export const BAYER_4 = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];

export function bayerAt(x: number, y: number): number {
  return BAYER_4[(y % 4) * 4 + (x % 4)];
}

const query = "(prefers-reduced-motion: reduce)";

export function usePrefersReducedMotion(): boolean {
  return useSyncExternalStore(
    (onChange) => {
      const mq = window.matchMedia(query);
      mq.addEventListener("change", onChange);
      return () => mq.removeEventListener("change", onChange);
    },
    () => window.matchMedia(query).matches,
    () => false,
  );
}

/** Call `fn` now and every `ms` while `active`; the latest `fn` is always used. */
export function usePoll(fn: () => void | Promise<void>, ms: number, active: boolean) {
  const saved = useRef(fn);
  useEffect(() => {
    saved.current = fn;
  });
  useEffect(() => {
    if (!active) return;
    let stopped = false;
    const tick = async () => {
      if (stopped) return;
      try {
        await saved.current();
      } catch {
        // transient network errors: try again next tick
      }
    };
    tick();
    const id = setInterval(tick, ms);
    return () => {
      stopped = true;
      clearInterval(id);
    };
  }, [ms, active]);
}
