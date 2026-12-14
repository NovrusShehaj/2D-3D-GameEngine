# Local stand-in for GitHub's ubuntu-24.04 runner image (ADR 0012): Ubuntu
# 24.04, pinned by digest, plus the preinstalled tools the workflow's steps
# assume (sudo, make/gcc, cmake, git, python3). Every job still runs its own
# apt-get "Dependencies" step. scripts/ci_local.py builds this image on first use.
FROM docker.io/library/ubuntu:24.04@sha256:b7521181b30c566b297c6b60a0a59124213353c05552c67c76285ffef2866486
RUN export DEBIAN_FRONTEND=noninteractive \
 && apt-get update -qq \
 && apt-get install -y -qq --no-install-recommends sudo build-essential cmake git \
      python3 ca-certificates curl xz-utils file > /dev/null \
 && rm -rf /var/lib/apt/lists/*
