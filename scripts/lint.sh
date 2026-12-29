#!/usr/bin/env bash
# Contrôles de qualité et de sécurité du dépôt. Seul Docker est nécessaire.
set -uo pipefail
cd "$(dirname "$0")/.."

# Git Bash sous Windows : garde les chemins des conteneurs intacts.
export MSYS_NO_PATHCONV=1
repo=$(pwd -W 2>/dev/null || pwd)
logs=$(mktemp -d)
trap 'rm -rf "$logs"' EXIT

in_docker() { docker run --rm --quiet -v "$repo:/repo:ro" -w /repo "$@"; }

clang_format() {
  in_docker debian:trixie-slim sh -c '
    apt-get update -qq && apt-get install -y -qq --no-install-recommends clang-format >/dev/null 2>&1
    clang-format --dry-run --Werror backend/src/* backend/tests/*'
}
dockerfiles() { in_docker hadolint/hadolint:v2.17.0 hadolint backend/Dockerfile frontend/Dockerfile; }
workflows() { in_docker rhysd/actionlint:1.7.12 -color; }
yaml() { in_docker cytopia/yamllint:1 --strict .; }
secrets() {
  in_docker -e GIT_CONFIG_COUNT=1 -e GIT_CONFIG_KEY_0=safe.directory -e GIT_CONFIG_VALUE_0='*' \
    ghcr.io/gitleaks/gitleaks:v8.30.1 git --no-banner --redact .
}
misconfigurations() {
  in_docker ghcr.io/aquasecurity/trivy:0.77.0 config --quiet --exit-code 1 --severity HIGH,CRITICAL .
}
chart() {
  in_docker alpine/helm:4.3.3 lint --strict deploy/helm/wikimaster &&
    in_docker alpine/helm:4.3.3 template wm deploy/helm/wikimaster |
    docker run --rm --quiet -i ghcr.io/yannh/kubeconform:v0.7.0 -strict -summary -ignore-missing-schemas
}

checks=(clang_format dockerfiles workflows yaml secrets misconfigurations chart)
pids=()
for check in "${checks[@]}"; do
  "$check" >"$logs/$check" 2>&1 &
  pids+=($!)
done

failed=0
for i in "${!checks[@]}"; do
  if wait "${pids[$i]}"; then
    echo "OK     ${checks[$i]}"
  else
    echo "ECHEC  ${checks[$i]}"
    cat "$logs/${checks[$i]}"
    failed=1
  fi
done
exit "$failed"
