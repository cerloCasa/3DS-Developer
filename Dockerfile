# syntax=docker/dockerfile:1
#
# Ambiente di build per homebrew Nintendo 3DS.
#
# Contiene:
#   - devkitARM, libctru, citro2d, citro3d, 3dsxtool, smdhtool, tex3ds, 3dslink
#     (dall'immagine ufficiale devkitPro)
#   - makerom    (Project_CTR)          -> per generare i .cia
#   - bannertool (fork carstene1ns)     -> banner e suono del menu HOME
#
# makerom e bannertool sono compilati dai sorgenti: i binari Linux ufficiali
# richiedono glibc 2.38+, mentre l'immagine devkitPro e' basata su Debian 12
# (glibc 2.36).
#
# Build dell'immagine:
#   docker build -t 3ds-dev .
#
# Compilare un progetto (dalla cartella del progetto):
#   docker run --rm -v "${PWD}:/project" 3ds-dev make

ARG DEVKITARM_TAG=20260610

# ---------------------------------------------------------------------------
# Stage 1: compila makerom e bannertool sulla stessa base Debian 12
# ---------------------------------------------------------------------------
FROM debian:bookworm-slim AS tools

ARG MAKEROM_VERSION=0.19.0
ARG MAKEROM_SHA256=446bd23919b7e9fa10540a784202d388a0b93ef4d7165f3990481edd2aa2f946
ARG BANNERTOOL_VERSION=1.2.3
ARG BANNERTOOL_SHA256=3ae61ff21c7762e75ba37a57f248cc0d6a9d4bff92207c57f7420a86dfbd08e6

# bannertool richiede CMake >= 3.28: Debian 12 ha la 3.25, quindi si usa bookworm-backports.
RUN echo "deb http://deb.debian.org/debian bookworm-backports main" > /etc/apt/sources.list.d/backports.list \
 && apt-get update \
 && apt-get install -y --no-install-recommends build-essential \
 && apt-get install -y --no-install-recommends -t bookworm-backports cmake \
 && rm -rf /var/lib/apt/lists/*

ADD --checksum=sha256:${MAKEROM_SHA256} \
    https://github.com/3DSGuy/Project_CTR/archive/refs/tags/makerom-v${MAKEROM_VERSION}.tar.gz \
    /src/makerom.tar.gz
ADD --checksum=sha256:${BANNERTOOL_SHA256} \
    https://github.com/carstene1ns/3ds-bannertool/releases/download/${BANNERTOOL_VERSION}/bannertool-${BANNERTOOL_VERSION}.tar.gz \
    /src/bannertool.tar.gz

WORKDIR /src
RUN set -eux; \
    mkdir makerom bannertool; \
    tar -xzf makerom.tar.gz --strip-components=1 -C makerom; \
    tar -xzf bannertool.tar.gz --strip-components=1 -C bannertool; \
    make -C makerom/makerom deps; \
    make -C makerom/makerom -j"$(nproc)"; \
    install -m755 makerom/makerom/bin/makerom /usr/local/bin/makerom

RUN set -eux; \
    cmake -S bannertool -B bannertool/build -DCMAKE_BUILD_TYPE=Release; \
    cmake --build bannertool/build -j"$(nproc)"; \
    install -m755 bannertool/build/bannertool /usr/local/bin/bannertool

# ---------------------------------------------------------------------------
# Stage 2: immagine finale devkitPro + strumenti compilati
# ---------------------------------------------------------------------------
FROM devkitpro/devkitarm:${DEVKITARM_TAG}

COPY --from=tools /usr/local/bin/makerom /usr/local/bin/bannertool /usr/local/bin/

# Gli strumenti devkitPro (3dsxtool, smdhtool, tex3ds, 3dslink) sono in tools/bin.
ENV PATH="${DEVKITPRO}/tools/bin:${DEVKITARM}/bin:${PATH}"

WORKDIR /project
CMD ["make"]
