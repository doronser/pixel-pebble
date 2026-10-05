# Scene runner: Pebble SDK + emulator (like builder/), gcc for the host renderer,
# Python imaging, and Claude Code for the agent.
FROM python:3.11-slim

RUN apt-get update && apt-get install -y --no-install-recommends \
    nodejs npm libsdl2-2.0-0 libglib2.0-0 libpixman-1-0 zlib1g libsndio7.0 libpng16-16 \
    curl ca-certificates git gcc libc6-dev \
    && rm -rf /var/lib/apt/lists/*

RUN curl -LsSf https://astral.sh/uv/install.sh | sh
ENV PATH="/root/.local/bin:/root/.local/share/uv/tools/pebble-tool/bin:${PATH}"
RUN uv tool install pebble-tool && pebble sdk install latest

RUN pip install --no-cache-dir "pillow==11.*" "numpy==2.*"

# Claude Code (native install). Auth comes from CLAUDE_CODE_OAUTH_TOKEN at runtime.
RUN curl -fsSL https://claude.ai/install.sh | bash && claude --version

COPY . /kit
ENV KIT=/kit JOBS_DIR=/jobs PYTHONUNBUFFERED=1
WORKDIR /jobs
CMD ["python3", "/kit/runner/runner.py"]
