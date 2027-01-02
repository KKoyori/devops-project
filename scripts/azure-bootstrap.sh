#!/usr/bin/env bash
# À lancer une seule fois dans Azure Cloud Shell, par le propriétaire de
# l'abonnement. Autorise GitHub Actions à déployer, sans mot de passe :
#   - un groupe de ressources pour le projet, seul endroit où GitHub a des droits
#   - un stockage privé pour l'état de Terraform
#   - une identité Azure que seul l'environnement "azure" du dépôt peut utiliser
# Peut être relancé sans risque.
set -euo pipefail

location=spaincentral
project_rg=wikimaster-rg
admin_rg=wikimaster-admin-rg
identity=wikimaster-github
# Identifiant du dépôt dans les jetons GitHub. Les numéros empêchent un dépôt
# recréé sous le même nom d'hériter des droits.
subject="repo:KKoyori@123016686/devops-project@1496369143:environment:azure"

subscription=$(az account show --query id --output tsv)
tenant=$(az account show --query tenantId --output tsv)
# Le nom d'un stockage est unique au monde : il dérive de l'abonnement.
storage="wmstate$(printf %s "$subscription" | sha256sum | cut -c1-12)"

echo "1/4 Services Azure"
for service in Compute Network DevTestLab Storage ManagedIdentity; do
  az provider register --namespace "Microsoft.$service" --wait
done

echo "2/4 Groupes de ressources"
for group in "$project_rg" "$admin_rg"; do
  az group create --name "$group" --location "$location" --output none
done

echo "3/4 Stockage de l'état Terraform"
az storage account create --name "$storage" --resource-group "$admin_rg" --location "$location" \
  --sku Standard_LRS --min-tls-version TLS1_2 --allow-blob-public-access false \
  --allow-shared-key-access false --output none
# Garde les anciennes versions de l'état, pour revenir en arrière.
az storage account blob-service-properties update --account-name "$storage" \
  --resource-group "$admin_rg" --enable-versioning true --output none
az storage container-rm create --name tfstate --storage-account "$storage" \
  --resource-group "$admin_rg" --output none

echo "4/4 Identité de GitHub Actions"
az identity create --name "$identity" --resource-group "$admin_rg" --location "$location" --output none
az identity federated-credential create --name github --identity-name "$identity" \
  --resource-group "$admin_rg" --issuer https://token.actions.githubusercontent.com \
  --subject "$subject" --audiences api://AzureADTokenExchange --output none
client=$(az identity show --name "$identity" --resource-group "$admin_rg" --query clientId --output tsv)
principal=$(az identity show --name "$identity" --resource-group "$admin_rg" --query principalId --output tsv)

grant() {
  az role assignment create --role "$1" --scope "/subscriptions/$subscription/resourceGroups/$2" \
    --assignee-object-id "$principal" --assignee-principal-type ServicePrincipal --output none
}
grant "Contributor" "$project_rg"
grant "Storage Blob Data Contributor" \
  "$admin_rg/providers/Microsoft.Storage/storageAccounts/$storage/blobServices/default/containers/tfstate"

cat <<EOF

Terminé. À copier dans GitHub : Settings > Environments > azure > Environment secrets

AZURE_CLIENT_ID        $client
AZURE_TENANT_ID        $tenant
AZURE_SUBSCRIPTION_ID  $subscription
AZURE_STATE_ACCOUNT    $storage
EOF
