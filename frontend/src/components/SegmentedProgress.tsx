import styles from "./pixel-ui.module.css";

/** Segments fill only on real events. The current one blinks; nothing else loops. */
export default function SegmentedProgress({ total, done, active = true }: { total: number; done: number; active?: boolean }) {
  return (
    <div
      className={styles.segs}
      style={{ gridTemplateColumns: `repeat(${total}, 1fr)` }}
      role="progressbar"
      aria-valuemin={0}
      aria-valuemax={total}
      aria-valuenow={done}
    >
      {Array.from({ length: total }, (_, i) => (
        <i
          key={i}
          className={styles.seg}
          data-state={i < done ? "done" : i === done && active ? "current" : "todo"}
        />
      ))}
    </div>
  );
}
