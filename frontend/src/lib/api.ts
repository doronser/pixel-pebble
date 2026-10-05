export type Concept = {
  title: string;
  pitch: string;
  time: string;
  date: string;
  battery: string;
  disconnected: string;
  minute_event: string;
  ambient: string[];
  anchors?: string;
  tweak?: string;
};

export type ConceptsState = {
  state: "working" | "ready" | "error" | "unknown";
  concepts?: Concept[];
  error?: string;
};

export type SceneStatus = {
  state: "none" | "queued" | "running" | "paused" | "done" | "error";
  paused_until?: number | null;
  kind?: "build" | "revise";
  version?: number;
  stage?: number;
  stages?: string[];
  lines?: { t: number; text: string }[];
  preview?: string | null;
  queue_position?: number;
  started_at?: number;
  updated_at?: number;
  error?: string | null;
  files?: string[];
  concept?: Concept;
  runner?: { alive: boolean; claude_configured: boolean };
};

export async function getJSON<T>(url: string): Promise<T> {
  const res = await fetch(url, { cache: "no-store" });
  if (!res.ok) throw new Error(`${res.status}`);
  return res.json();
}

export async function postJSON<T>(url: string, body?: unknown): Promise<T> {
  const res = await fetch(url, {
    method: "POST",
    headers: body ? { "Content-Type": "application/json" } : undefined,
    body: body ? JSON.stringify(body) : undefined,
  });
  if (!res.ok) {
    const detail = await res.json().catch(() => null);
    throw new Error(detail?.detail || "Something went wrong. Try again.");
  }
  return res.json();
}

export function sceneFile(jobId: string, rel: string, bust?: number | string) {
  return `/api/jobs/${jobId}/scene/file/${rel}${bust ? `?t=${bust}` : ""}`;
}
