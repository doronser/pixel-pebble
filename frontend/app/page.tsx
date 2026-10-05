"use client";

import { useRouter } from "next/navigation";
import DitherWipe from "@/components/DitherWipe";
import ScreenCard from "@/components/ScreenCard";
import UploadForm from "@/components/UploadForm";

export default function Home() {
  const router = useRouter();

  return (
    <DitherWipe swapKey="upload">
      <ScreenCard
        step={0}
        title="Frame your photo"
        lead="Turn a photo into a living Pebble Time 2 watchface: the scene tells the time."
      >
        <UploadForm onJobCreated={(jobId) => router.push(`/jobs/${jobId}`)} />
      </ScreenCard>
    </DitherWipe>
  );
}
