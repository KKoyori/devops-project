#!/usr/bin/env bash
# Contrôles de qualité et de sécurité du dépôt. Seul Docker est nécessaire.
set -uo pipefail
cd "$(dirname "$0")/.." || exit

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
dockerfiles() {
  in_docker hadolint/hadolint:v2.17.0 hadolint \
    backend/Dockerfile frontend/Dockerfile tools/Dockerfile infra/ansible/test/Dockerfile
}
workflows() { in_docker rhysd/actionlint:1.7.12 -color; }
yaml() { in_docker cytopia/yamllint:1 --strict .; }
secrets() {
  in_docker -e GIT_CONFIG_COUNT=1 -e GIT_CONFIG_KEY_0=safe.directory -e GIT_CONFIG_VALUE_0='*' \
    ghcr.io/gitleaks/gitleaks:v8.30.1 git --no-banner --redact .
}
misconfigurations() {
  in_docker ghcr.io/aquasecurity/trivy:0.77.0 config --quiet --exit-code 1 --severity HIGH,CRITICAL \
    --ignorefile .trivyignore.yaml .
}
chart() {
  in_docker alpine/helm:4.3.3 lint --strict --set monitoring.enabled=true deploy/helm/wikimaster &&
    in_docker alpine/helm:4.3.3 template wm deploy/helm/wikimaster --set monitoring.enabled=true |
    docker run --rm --quiet -i ghcr.io/yannh/kubeconform:v0.7.0 -strict -summary -ignore-missing-schemas
}
terraform_code() {
  # Le volume garde les providers d'une exécution à l'autre.
  docker run --rm --quiet -v "$repo:/repo:ro" -w /repo/infra/terraform \
    -v wikimaster-terraform:/data -e TF_DATA_DIR=/data --entrypoint sh hashicorp/terraform:1.17.3 -c '
      terraform fmt -check -diff &&
      terraform init -backend=false -input=false -lockfile=readonly >/dev/null &&
      terraform validate'
}
ansible_code() {
  in_docker -w /repo/infra/ansible -e HOME=/tmp python:3.13-slim-trixie sh -c '
    pip install --quiet --root-user-action=ignore ansible-core==2.22.1 ansible-lint==26.11.1 &&
    ansible-lint --offline --profile production site.yaml'
}
alerts() {
  in_docker -w /repo/deploy/helm/wikimaster/files --entrypoint promtool prom/prometheus:v3.17.0 \
    test rules alerts-test.yaml
}
scripts() { in_docker koalaman/shellcheck:v0.11.0 --severity=warning scripts/*.sh; }

checks=(clang_format dockerfiles workflows yaml secrets misconfigurations chart terraform_code ansible_code alerts scripts)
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
