#!/usr/bin/env bash
# -----------------------------------------------------------------------------
# CenterControl build script
#
# Default flow:
#   1. Configure offline build (WOLIF_OFFLINE=ON) if needed
#   2. Build libCenterControl.a + CenterControlInterface
#   3. Run unit tests (ctest)
#   4. Refresh doxygen HTML docs
#
# Usage:
#   ./build.sh                 # configure (if needed) + build + test + docs
#   ./build.sh clean           # wipe build dirs and reconfigure from scratch
#   ./build.sh online          # real-hardware build (WOLIF_OFFLINE=OFF)
#   ./build.sh test            # build only, then run ctest
#   ./build.sh no-docs         # skip doxygen
#   ./build.sh help
# -----------------------------------------------------------------------------
set -euo pipefail

# Resolve project root relative to this script (control/build.sh -> project root)
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
CONTROL_DIR="${SCRIPT_DIR}"
BUILD_DIR="${PROJECT_ROOT}/build_offline"
UT_BUILD_DIR="/tmp/cc_ut_offline"
DOXYGEN_BIN="${HOME}/.local/bin/doxygen"

# Colors
if [[ -t 1 ]]; then
    C_RESET=$'\033[0m'; C_RED=$'\033[31m'; C_GREEN=$'\033[32m'
    C_YELLOW=$'\033[33m'; C_BLUE=$'\033[34m'
else
    C_RESET=""; C_RED=""; C_GREEN=""; C_YELLOW=""; C_BLUE=""
fi

log()  { echo "${C_BLUE}[build]${C_RESET} $*"; }
ok()   { echo "${C_GREEN}[ ok ]${C_RESET} $*"; }
warn() { echo "${C_YELLOW}[warn]${C_RESET} $*"; }
die()  { echo "${C_RED}[fail]${C_RESET} $*" >&2; exit 1; }

# ---------- flags ----------
DO_CLEAN=0
DO_ONLINE=0
DO_TEST=1
DO_DOCS=1

for arg in "$@"; do
    case "$arg" in
        clean)    DO_CLEAN=1 ;;
        online)   DO_ONLINE=1 ;;
        test)     DO_TEST=1 ;;
        no-docs)  DO_DOCS=0 ;;
        help|-h|--help)
            grep -E '^#( |$)' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *) die "unknown argument: $arg (try: clean | online | no-docs | help)" ;;
    esac
done

# ---------- step 0: clean ----------
if [[ "${DO_CLEAN}" -eq 1 ]]; then
    log "Cleaning build dirs..."
    rm -rf "${BUILD_DIR}" "${UT_BUILD_DIR}"
fi

# ---------- step 1: configure offline/online ----------
WOLIF_OFFLINE_FLAG="ON"
[[ "${DO_ONLINE}" -eq 1 ]] && WOLIF_OFFLINE_FLAG="OFF"

if [[ ! -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
    log "Configuring (WOLIF_OFFLINE=${WOLIF_OFFLINE_FLAG})..."
    cmake -S "${CONTROL_DIR}" -B "${BUILD_DIR}" -DWOLIF_OFFLINE="${WOLIF_OFFLINE_FLAG}"
else
    log "Build dir already configured, reusing: ${BUILD_DIR}"
fi

# ---------- step 2: build ----------
log "Building..."
cmake --build "${BUILD_DIR}" -j"$(nproc)"
ok "Build complete: ${BUILD_DIR}/libCenterControl.a"

# ---------- step 3: unit tests ----------
if [[ "${DO_TEST}" -eq 1 ]]; then
    log "Configuring unit tests (offline)..."
    cmake -S "${CONTROL_DIR}/test" -B "${UT_BUILD_DIR}" -DWOLIF_OFFLINE=ON >/dev/null
    log "Building unit tests..."
    cmake --build "${UT_BUILD_DIR}" -j"$(nproc)" >/dev/null
    log "Running ctest..."
    ( cd "${UT_BUILD_DIR}" && ctest --output-on-failure )
    ok "All unit tests passed"
else
    warn "Skipping unit tests"
fi

# ---------- step 4: doxygen docs ----------
if [[ "${DO_DOCS}" -eq 1 ]]; then
    if [[ ! -x "${DOXYGEN_BIN}" ]]; then
        warn "doxygen not found at ${DOXYGEN_BIN}; skipping docs"
    else
        log "Refreshing doxygen HTML docs..."
        ( cd "${CONTROL_DIR}" && "${DOXYGEN_BIN}" Doxyfile )
        DOC_INDEX="${CONTROL_DIR}/docs/doxygen/html/index.html"
        if [[ -f "${DOC_INDEX}" ]]; then
            ok "Docs generated: ${DOC_INDEX}"
        else
            warn "doxygen finished but index.html not found"
        fi
    fi
else
    warn "Skipping doxygen"
fi

log "Done."
