import styles from "./pixel-ui.module.css";

type Variant = "primary" | "secondary" | "ghost";

export default function PixelButton({
  variant = "primary",
  children,
  onClick,
  disabled,
  type = "button",
  href,
  download,
}: {
  variant?: Variant;
  children: React.ReactNode;
  onClick?: () => void;
  disabled?: boolean;
  type?: "button" | "submit";
  href?: string;
  download?: boolean;
}) {
  const className = `${styles.btn} ${styles[variant]}`;
  if (href) {
    return (
      <a className={className} href={href} download={download}>
        {children}
      </a>
    );
  }
  return (
    <button type={type} className={className} onClick={onClick} disabled={disabled}>
      {children}
    </button>
  );
}
