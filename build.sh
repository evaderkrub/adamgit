#!/usr/bin/env bash
# Configure, build and test the native Linux/macOS application.
set -euo pipefail

configuration=release
skip_tests=false
for arg in "$@"; do
    case "$arg" in
        release|debug) configuration="$arg" ;;
        --skip-tests) skip_tests=true ;;
        -h|--help)
            echo "Usage: $0 [release|debug] [--skip-tests]"
            exit 0
            ;;
        *) echo "Unknown argument: $arg" >&2; exit 2 ;;
    esac
done

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
# Homebrew's rustup is keg-only; rustup's own installer uses ~/.cargo/bin.
if ! command -v cargo >/dev/null 2>&1; then
    if [[ -x "${CARGO_HOME:-$HOME/.cargo}/bin/cargo" ]]; then
        export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
    elif command -v brew >/dev/null 2>&1; then
        rustup_prefix="$(brew --prefix rustup 2>/dev/null || true)"
        if [[ -n "$rustup_prefix" && -x "$rustup_prefix/bin/cargo" ]]; then
            export PATH="$rustup_prefix/bin:$PATH"
        fi
    fi
fi

for tool in cmake ninja cargo rustc; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing build prerequisite: $tool. See README.md for setup." >&2
        exit 1
    fi
done

preset="$configuration-unix"
cmake --preset "$preset"
cmake --build --preset "$preset" --parallel
if [[ "$skip_tests" == false ]]; then
    ctest --preset "$preset"
fi
