import styles from "./pixel-ui.module.css";

/** A Pebble Time 2 bezel around a 200x228 screen. */
export default function Watch({ children, caption }: { children: React.ReactNode; caption?: string }) {
  return (
    <figure className={styles.stack} style={{ margin: 0, alignItems: "center" }}>
      <div className={styles.watch}>
        <div className={styles.watchScreen}>{children}</div>
      </div>
      {caption && <figcaption className={styles.watchCaption}>{caption}</figcaption>}
    </figure>
  );
}
