locals {
  # wikimaster-node-1 = 0, wikimaster-node-2 = 1...
  nodes      = { for i in range(var.node_count) : "${var.project}-node-${i + 1}" => i }
  admin_cidr = coalesce(var.admin_cidr, "${chomp(data.http.my_ip.response_body)}/32")
  tags       = { project = var.project, managed_by = "terraform" }
}

data "http" "my_ip" {
  url = "https://api.ipify.org"
}

# Créé par scripts/azure-bootstrap.sh : GitHub n'a de droits que dans ce groupe.
data "azurerm_resource_group" "main" {
  name = "${var.project}-rg"
}

# Nom DNS public unique, sans avoir à acheter un domaine.
resource "random_string" "dns" {
  length  = 6
  special = false
  upper   = false
}
