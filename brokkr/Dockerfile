# syntax=docker/dockerfile:1

# gyc and gyllir are downloaded as prebuilt .deb release assets - gyc from github.com/GNU-Ymir/gymir,
# gyllir from github.com/GNU-Ymir/Gyllir. YMIR_VERSION at the repo root is the single source of truth
# for the build-args, which have no default on purpose; every CI workflow computes them from it.
# To build locally:
#   . ./YMIR_VERSION
#   GCC_MAJOR="${GCC_VERSION%%.*}"
#   docker build \
#     --build-arg GYC_RELEASE_TAG="$GYC_VERSION" \
#     --build-arg GYC_ASSET="gyc-${GCC_MAJOR}_${GYC_VERSION}_amd64.deb" \
#     --build-arg GYLLIR_RELEASE_TAG="$GYLLIR_VERSION" \
#     --build-arg GYLLIR_ASSET="gyllir_${GYLLIR_VERSION}_amd64.deb" \
#     --build-arg LLVM_VERSION="$LLVM_VERSION" \
#     .
ARG GYC_RELEASE_TAG
ARG GYC_ASSET
ARG GYLLIR_RELEASE_TAG
ARG GYLLIR_ASSET
ARG LLVM_VERSION

FROM ubuntu:26.04 AS toolchain
ARG GYC_RELEASE_TAG
ARG GYC_ASSET
ARG GYLLIR_RELEASE_TAG
ARG GYLLIR_ASSET
ARG LLVM_VERSION
ENV DEBIAN_FRONTEND=noninteractive

RUN test -n "$GYC_RELEASE_TAG" && test -n "$GYC_ASSET" && test -n "$GYLLIR_RELEASE_TAG" \
    && test -n "$GYLLIR_ASSET" && test -n "$LLVM_VERSION" || \
    (echo "GYC_*, GYLLIR_* and LLVM_VERSION build-args are required - see YMIR_VERSION" >&2 && exit 1)

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl build-essential git libgmp-dev libmpfr-dev "llvm-${LLVM_VERSION}-dev" \
    && rm -rf /var/lib/apt/lists/*

RUN curl -fsSL -o /tmp/gyc.deb \
        "https://github.com/GNU-Ymir/gymir/releases/download/${GYC_RELEASE_TAG}/${GYC_ASSET}" \
    && apt-get update \
    && apt-get install -y --no-install-recommends /tmp/gyc.deb \
    && rm -f /tmp/gyc.deb \
    && rm -rf /var/lib/apt/lists/*

RUN curl -fsSL -o /tmp/gyllir.deb \
        "https://github.com/GNU-Ymir/Gyllir/releases/download/${GYLLIR_RELEASE_TAG}/${GYLLIR_ASSET}" \
    && apt-get update \
    && apt-get install -y --no-install-recommends /tmp/gyllir.deb \
    && rm -f /tmp/gyllir.deb \
    && rm -rf /var/lib/apt/lists/*

RUN gyc --version && gyllir --version

FROM toolchain AS build
WORKDIR /brokkr
COPY . .

RUN gyllir build --release
RUN gyllir test --dry

FROM build AS test
RUN ./brokkr.test -sf

# Depends on `test` so a .deb can never be produced from a tree whose tests fail. Ships midgard as
# gyc's .deb does: its libs renamed -lgymidgard-<debug|release|tests>_<major.minor>, and its sources
# under include/ymir/<major.minor>, where brokkr's --iprefix looks for them.
FROM test AS package
ARG BROKKR_VERSION_NUMBER
ARG GCC_MAJOR_VERSION
ARG LLVM_VERSION
ARG MIDGARD_VERSION

RUN test -n "$BROKKR_VERSION_NUMBER" && test -n "$GCC_MAJOR_VERSION" && test -n "$MIDGARD_VERSION" || \
    (echo "BROKKR_VERSION_NUMBER, GCC_MAJOR_VERSION and MIDGARD_VERSION build-args are required" >&2 && exit 1)

RUN git clone --quiet --branch "${MIDGARD_VERSION}" --depth 1 https://github.com/GNU-Ymir/yruntime.git /yruntime
WORKDIR /yruntime
RUN gyllir build

RUN SHORT="$(echo "${MIDGARD_VERSION}" | sed -nE 's/^([0-9]+\.[0-9]+).*/\1/p')" \
    && test -n "$SHORT" \
    && mkdir -p /pkg/usr/bin /pkg/usr/lib "/pkg/usr/include/ymir/${SHORT}" /pkg/DEBIAN \
    && for name in debug release tests; do \
         test -f "libgymidgard_${name}.a" || { echo "gyllir build produced no libgymidgard_${name}.a" >&2; exit 1; }; \
         install -m 644 "libgymidgard_${name}.a" "/pkg/usr/lib/libgymidgard-${name}_${SHORT}.a"; \
       done \
    && cp -r midgard/* "/pkg/usr/include/ymir/${SHORT}" \
    && install -m 0755 /brokkr/brokkr /pkg/usr/bin/brokkr

WORKDIR /brokkr
COPY packaging/control.in /pkg/DEBIAN/control
RUN sed -i -e "s/@BROKKR_VERSION_NUMBER@/${BROKKR_VERSION_NUMBER}/g" \
           -e "s/@GCC_MAJOR_VERSION@/${GCC_MAJOR_VERSION}/g" \
           -e "s/@LLVM_VERSION@/${LLVM_VERSION}/g" /pkg/DEBIAN/control \
    && dpkg-deb --build --root-owner-group /pkg "/brokkr_${BROKKR_VERSION_NUMBER}_amd64.deb"
