#!/usr/bin/env bash
# Vérifie les NetworkPolicies sur un cluster où le chart est installé sous le
# nom "wm". Chaque connexion est tentée depuis un vrai pod.
set -uo pipefail

ns=wikimaster
pod() {
  kubectl -n "$ns" get pod -l "app.kubernetes.io/component=$1" \
    -o jsonpath='{.items[0].metadata.name}'
}
frontend=$(pod frontend)
backend=$(pod backend)
api=$(kubectl get service kubernetes -o jsonpath='{.spec.clusterIP}')

results=$(mktemp)
kubectl run intrus --image=alpine:3.23 --restart=Never -- sleep 600 >/dev/null
trap 'rm -f "$results"; kubectl delete pod intrus --now >/dev/null' EXIT
kubectl wait --for=condition=Ready pod/intrus --timeout=60s >/dev/null

# check <attendu> <libellé> <commande...>
check() {
  local expected=$1 label=$2 actual=bloqué
  shift 2
  if "$@" >/dev/null 2>&1; then actual=passe; fi
  if [ "$actual" = "$expected" ]; then
    echo "OK     $label : $actual"
  else
    echo "ECHEC  $label : $actual, attendu $expected"
  fi >>"$results"
}
from_frontend() { check "$1" "$2" kubectl -n "$ns" exec "$frontend" -- nc -z -w 3 "$3" "$4"; }
from_backend() {
  check "$1" "$2" kubectl -n "$ns" exec "$backend" -- timeout 4 bash -c ": >/dev/tcp/$3/$4"
}
from_outside() { check "$1" "$2" kubectl exec intrus -- nc -z -w 3 "$3" "$4"; }

from_frontend passe "frontend vers backend" wm-backend 8080 &
from_frontend bloqué "frontend vers métriques du backend" wm-backend 9090 &
from_frontend bloqué "frontend vers base" wm-db-rw 5432 &
from_frontend bloqué "frontend vers internet" 1.1.1.1 443 &
from_backend passe "backend vers base" wm-db-rw 5432 &
from_backend passe "backend vers Wikipédia" fr.wikipedia.org 443 &
from_backend bloqué "backend vers frontend" wm-frontend 80 &
from_backend bloqué "backend vers API Kubernetes" "$api" 443 &
from_outside passe "témoin : autre namespace vers API Kubernetes" "$api" 443 &
from_outside bloqué "autre namespace vers frontend" "wm-frontend.$ns" 80 &
from_outside bloqué "autre namespace vers backend" "wm-backend.$ns" 8080 &
from_outside bloqué "autre namespace vers base" "wm-db-rw.$ns" 5432 &
wait

sort "$results"
! grep -q ECHEC "$results"
