import StepRail from "./StepRail";
import styles from "./pixel-ui.module.css";

export default function ScreenCard({
  step,
  title,
  lead,
  children,
}: {
  step: number;
  title: string;
  lead?: string;
  children: React.ReactNode;
}) {
  return (
    <section className={styles.screen}>
      <StepRail step={step} />
      <div className={styles.screenBody}>
        <h1 className={styles.title} tabIndex={-1} data-autofocus>
          {title}
        </h1>
        {lead && <p className={styles.lead}>{lead}</p>}
        {children}
      </div>
    </section>
  );
}
