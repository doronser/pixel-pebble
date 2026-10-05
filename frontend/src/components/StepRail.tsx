import styles from "./pixel-ui.module.css";

export const STEPS = ["Photo", "Pixel look", "Concept", "Build", "Install", "Changes"] as const;

export default function StepRail({ step }: { step: number }) {
  return (
    <div className={styles.rail}>
      <ol className={styles.railSteps} aria-label="Progress">
        {STEPS.map((label, i) => (
          <li
            key={label}
            className={styles.railStep}
            data-state={i < step ? "done" : i === step ? "current" : "todo"}
            aria-current={i === step ? "step" : undefined}
            aria-label={label}
          />
        ))}
      </ol>
      <div className={styles.railLabel}>
        <b>{STEPS[step].toUpperCase()}</b>
        <span>
          {step + 1} / {STEPS.length}
        </span>
      </div>
    </div>
  );
}
