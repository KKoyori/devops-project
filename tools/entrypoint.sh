#!/bin/sh
# Donne à Terraform l'abonnement Azure du compte connecté avec "az login".
if [ -z "${ARM_SUBSCRIPTION_ID:-}" ]; then
  ARM_SUBSCRIPTION_ID=$(az account show --query id --output tsv 2>/dev/null || true)
  export ARM_SUBSCRIPTION_ID
fi
exec "$@"
