# Larus with its external tools: z3, Rocq 9.1.1 (with Stdlib), Vampire and GCLC.
#   docker build -t larus .
#   docker run --rm -v "$PWD":/work -u "$(id -u):$(id -g)" larus -estl problem.p
# The proofs are written to proofs/ in the mounted folder.
# amd64 only: the official Rocq image exists only for amd64.

ARG ROCQ_IMAGE=rocq/rocq-prover:9.1.1

# --- Larus, and the Rocq tactics used by -vrocq ---
FROM ${ROCQ_IMAGE} AS build
WORKDIR /home/rocq/larus
COPY --chown=rocq Makefile ./
COPY --chown=rocq src ./src
COPY --chown=rocq continuous-integration ./continuous-integration
COPY --chown=rocq proofs/general_tactics.v ./proofs/
RUN make -j"$(nproc)" && make check ENGINES=stl && strip larus \
 && opam exec -- rocq compile -R proofs src -q proofs/general_tactics.v

# --- Vampire and GCLC, pinned releases checked against their SHA-256 ---
FROM debian:bookworm-slim AS tools
ARG VAMPIRE_URL=https://github.com/vprover/vampire/releases/download/v5.1.2/vampire-Linux-X64.zip
ARG VAMPIRE_SHA256=133311fd46ec79e43bb36e8d6376e955094f0d7587f83053dc3e364eb269009e
ARG GCLC_URL=https://github.com/janicicpredrag/gclc/releases/download/v2026.3/linux.static.zip
ARG GCLC_SHA256=2ea2ef3130c349304811f4fcabd987b24236b9974b233554904a45b74bcb5ee7
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl unzip \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /tools
RUN curl -fsSL -o vampire.zip "$VAMPIRE_URL" \
 && echo "$VAMPIRE_SHA256  vampire.zip" | sha256sum -c - \
 && unzip -q vampire.zip vampire \
 && curl -fsSL -o gclc.zip "$GCLC_URL" \
 && echo "$GCLC_SHA256  gclc.zip" | sha256sum -c - \
 && unzip -q gclc.zip gclc \
 && chmod 755 vampire gclc && rm -f *.zip

# --- The image ---
FROM ${ROCQ_IMAGE}
USER root
RUN apt-get update \
 && apt-get install -y --no-install-recommends z3 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /home/rocq/larus/larus /usr/local/bin/larus
COPY --from=tools /tools/vampire /tools/gclc /usr/local/bin/
COPY continuous-integration/tests /usr/share/larus/examples
COPY LICENSE README.md /usr/share/doc/larus/
# The Larus tactics in Rocq's user-contrib, as the library src that the proofs of -vrocq
# require, so that they are found from any working folder.
COPY --from=build --chown=rocq /home/rocq/larus/proofs/general_tactics.v /home/rocq/larus/proofs/general_tactics.vo /tmp/tactics/
USER rocq
RUN contrib="$(opam exec -- rocq c -where)/user-contrib/src" \
 && mkdir -p "$contrib" && mv /tmp/tactics/* "$contrib/" \
 && opam exec -- sh -c 'dirname "$(command -v rocq)"' > /tmp/rocq-bin
USER root
# opam does not run as root, nor for a user given by docker run -u: the switch's bin folder
# is put in the PATH by this script
RUN printf '#!/bin/sh\n# the Rocq of the opam switch in the PATH, whatever the user\nexport PATH="%s:$PATH"\nexec /usr/local/bin/larus "$@"\n' \
      "$(cat /tmp/rocq-bin)" > /usr/local/bin/larus-entrypoint \
 && chmod 755 /usr/local/bin/larus-entrypoint && rm -rf /tmp/rocq-bin /tmp/tactics
LABEL org.opencontainers.image.title="Larus" \
      org.opencontainers.image.description="Prover for coherent logic, with z3, Rocq, Vampire and GCLC" \
      org.opencontainers.image.source="https://github.com/janicicpredrag/Larus" \
      org.opencontainers.image.licenses="GPL-3.0-only"
USER rocq
WORKDIR /work
ENTRYPOINT ["/usr/local/bin/larus-entrypoint"]
