# syntax=docker/dockerfile:1

# brokkr is built in three stages, each one installing the .deb of the one before:
#   stage0  the compiler STAGE0_COMPILER, `<name> <version>` of a gyllir `[compiler]` table
#           (.github/scripts/stage0-version.sh), builds ymirc and brokkr: /deb/stage0, without a std
#   stage1  that brokkr builds midgard: /deb/stage1, brokkr and midgard
#   stage2  that one builds every target again, and ymirfmt: /deb/release, the .deb that is released
#   install the .deb of stage2 installed on a bare image, ymirfmt checking a file there
#   wasm    the brokkr of stage2 builds the midgard of wasm32-wasip1 with the clang of a wasi-sdk:
#           /wasm/release, the zip released beside the .deb
# `test` installs the stage1 .deb and builds the test executables of ymirc, brokkr, ymirfmt and midgard with
# it, which the CI runs: that brokkr is built from these sources already, so the tests do not wait
# for stage2, which the CI builds as a check of its own.
#
# The build-args have no default on purpose - YMIR_VERSION at the repo root is the single source of
# truth for the toolchain, and every CI workflow computes them from it. To build locally:
#   . ./YMIR_VERSION
#   docker build --build-arg GYLLIR_VERSION="$GYLLIR_VERSION" --build-arg LLVM_VERSION="$LLVM_VERSION" \
#                --build-arg STAGE0_COMPILER="$(.github/scripts/stage0-version.sh "$(.github/scripts/next-version.sh --patch-if-none)")" .
ARG GYLLIR_VERSION
ARG LLVM_VERSION
ARG STAGE0_COMPILER
ARG WASI_SDK_VERSION

FROM ubuntu:26.04 AS toolchain
ARG GYLLIR_VERSION
ARG LLVM_VERSION
ENV DEBIAN_FRONTEND=noninteractive

RUN test -n "$GYLLIR_VERSION" && test -n "$LLVM_VERSION" || \
    (echo "GYLLIR_VERSION and LLVM_VERSION build-args are required - see YMIR_VERSION" >&2 && exit 1)

# What the brokkr .deb depends on, the LLVM and the gmp/mpfr it is built against, and what the
# gyllir installing the stage 0 brokkr needs (curl, dpkg-deb).
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl git binutils build-essential libgc-dev libdwarf-dev \
        libgmp-dev libmpfr-dev "llvm-${LLVM_VERSION}-dev" \
    && rm -rf /var/lib/apt/lists/*

RUN curl -fsSL -o /tmp/gyllir.deb \
        "https://github.com/GNU-Ymir/Gyllir/releases/download/${GYLLIR_VERSION}/gyllir_${GYLLIR_VERSION}_amd64.deb" \
    && apt-get update \
    && apt-get install -y --no-install-recommends /tmp/gyllir.deb \
    && rm -f /tmp/gyllir.deb \
    && rm -rf /var/lib/apt/lists/*

RUN gyllir --version

# The commit brokkr --version prints and its date, the context having no .git: written into
# gyllir.toml.override by tools/set-version.sh after each stage writes its [compiler] there.
FROM toolchain AS stage0
ARG STAGE0_COMPILER
ARG BROKKR_COMMIT
ARG BROKKR_COMMIT_DATE
ENV BROKKR_COMMIT=$BROKKR_COMMIT BROKKR_COMMIT_DATE=$BROKKR_COMMIT_DATE
RUN test -n "$STAGE0_COMPILER" || (echo "the STAGE0_COMPILER build-arg is required" >&2 && exit 1)
WORKDIR /bootstrap
COPY . .
RUN set -- $STAGE0_COMPILER \
    && printf '[compiler]\nname = "%s"\nversion = "%s"\n' "$1" "$2" > gyllir.toml.override \
    && sh tools/set-version.sh \
    && gyllir build brokkr --release \
    && tools/make-deb.sh /deb/stage0

# Every later stage builds with the brokkr the stage before installed. The release midgard is built
# --release, so that its modules are compiled together and may inline one another.
FROM stage0 AS stage1
RUN dpkg -i /deb/stage0/*.deb \
    && printf '[compiler]\nbin = "brokkr"\n' > gyllir.toml.override \
    && sh tools/set-version.sh \
    && gyllir build midgard.gymidgard_release --release \
    && for t in gymidgard_debug gymidgard_tests; do gyllir build "midgard.$t" || exit 1; done \
    && tools/make-deb.sh /deb/stage1 --with-midgard

FROM stage1 AS stage2
RUN dpkg -i /deb/stage1/*.deb \
    && rm -rf ymirc/.target brokkr/.target midgard/.target ymirfmt/.target \
    && gyllir build brokkr --release \
    && gyllir build midgard.gymidgard_release --release \
    && for t in gymidgard_debug gymidgard_tests; do gyllir build "midgard.$t" || exit 1; done \
    && gyllir build ymirfmt.cli --release \
    && tools/make-deb.sh /deb/release --with-midgard --with-ymirfmt

# Not built on the toolchain: what the .deb needs has to come from its own dependencies.
FROM ubuntu:26.04 AS install
COPY --from=stage2 /deb/release /deb
RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends /deb/*.deb \
    && rm -rf /var/lib/apt/lists/*
COPY ymirfmt/test_resources/format/alignment.yr ymirfmt/test_resources/format/alignment.fmt /check/
RUN test "$(ymirfmt --version)" = "ymirfmt $(dpkg-query -W -f '${Version}' brokkr)" \
    && ymirfmt --check /check/alignment.fmt \
    && { status=0; ymirfmt --check /check/alignment.yr || status=$?; test "$status" -eq 1; }

# gyllir archives with the `ar` of the PATH and merges the objects of a target with its `ld -r`: they
# are the llvm-ar and the wasm-ld of the sdk, `ld` a script since lld picks its flavor from its name.
# brokkr finds the sdk in /opt/wasi-sdk, its default WASI_SDK_PATH.
FROM stage2 AS wasm
ARG WASI_SDK_VERSION
RUN test -n "$WASI_SDK_VERSION" || (echo "the WASI_SDK_VERSION build-arg is required - see YMIR_VERSION" >&2 && exit 1)
RUN apt-get update && apt-get install -y --no-install-recommends zip && rm -rf /var/lib/apt/lists/* \
    && curl -fsSL -o /tmp/wasi-sdk.tar.gz \
        "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-${WASI_SDK_VERSION%%.*}/wasi-sdk-${WASI_SDK_VERSION}-x86_64-linux.tar.gz" \
    && mkdir -p /opt/wasi-sdk /opt/wasi-bin \
    && tar -xzf /tmp/wasi-sdk.tar.gz -C /opt/wasi-sdk --strip-components=1 \
    && rm -f /tmp/wasi-sdk.tar.gz \
    && ln -s /opt/wasi-sdk/bin/llvm-ar /opt/wasi-bin/ar \
    && printf '#!/bin/sh\nexec /opt/wasi-sdk/bin/wasm-ld "$@"\n' > /opt/wasi-bin/ld \
    && chmod 0755 /opt/wasi-bin/ld
RUN dpkg -i /deb/release/*.deb \
    && PATH="/opt/wasi-bin:$PATH" gyllir build midgard.gymidgard_wasm_release --release \
    && for t in gymidgard_wasm_debug gymidgard_wasm_tests; do \
           PATH="/opt/wasi-bin:$PATH" gyllir build "midgard.$t" || exit 1; done \
    && tools/make-wasm-zip.sh /wasm/release

# The compiler output is kept in the image rather than only in the build log: a warning is
# non-fatal in debug, which is how this stage compiles, so CI has to read them back afterwards -
# and it must still see them when this layer comes from the cache and prints nothing.
FROM stage1 AS test
RUN dpkg -i /deb/stage1/*.deb \
    && rm -rf ymirc/.target brokkr/.target \
    && bash -o pipefail -c '{ gyllir test ymirc --dry -cov && gyllir test brokkr --dry && gyllir test ymirfmt.ymirfmt --dry && gyllir test ymirfmt.cli --dry && gyllir build midgard.midgard_tests; } 2>&1 | tee build.log'
