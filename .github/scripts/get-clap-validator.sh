#!/usr/bin/env bash
# Downloads the newest prebuilt clap-validator (the project's nightly CI build, which is the only
# prebuilt one) instead of compiling it with cargo, and points CMake at it through CLAP_VALIDATOR_DIR.
# Usage: get-clap-validator.sh ubuntu|macos|windows   (needs GH_TOKEN)
set -euo pipefail
repo=free-audio/clap-validator
dir="${RUNNER_TEMP:-/tmp}/clap-validator"
id=$(gh api "repos/$repo/actions/artifacts?per_page=100" --jq \
  "[.artifacts[] | select(.expired == false and (.name | ascii_downcase | test(\"$1\")))] | sort_by(.created_at) | last | .id")
[ -n "$id" ] && [ "$id" != null ] || { echo "no unexpired $1 artifact of $repo found"; exit 1; }
mkdir -p "$dir"
gh api "repos/$repo/actions/artifacts/$id/zip" > "$dir/artifact.zip"
unzip -q -o "$dir/artifact.zip" -d "$dir"
for t in "$dir"/*.tar*; do [ -e "$t" ] && tar -xf "$t" -C "$dir"; done
bin=$(find "$dir" -type f -name 'clap-validator*' ! -name '*.zip' ! -name '*.tar*' | head -1)
[ -n "$bin" ] || { echo "no clap-validator binary in the artifact"; ls -R "$dir"; exit 1; }
chmod +x "$bin"
bindir=$(dirname "$bin")
if command -v cygpath >/dev/null; then bindir=$(cygpath -m "$bindir"); fi
echo "CLAP_VALIDATOR_DIR=$bindir" >> "$GITHUB_ENV"
"$bin" --version
