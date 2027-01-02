terraform {
  required_version = "~> 1.17"

  # L'état est partagé et verrouillé pendant un déploiement. Le nom du stockage
  # est donné à "terraform init" par GitHub Actions.
  backend "azurerm" {
    container_name   = "tfstate"
    key              = "wikimaster.tfstate"
    use_azuread_auth = true
  }

  required_providers {
    azurerm = {
      source  = "hashicorp/azurerm"
      version = "~> 5.16"
    }
    http = {
      source  = "hashicorp/http"
      version = "~> 3.6"
    }
    local = {
      source  = "hashicorp/local"
      version = "~> 2.9"
    }
    random = {
      source  = "hashicorp/random"
      version = "~> 3.7"
    }
    tls = {
      source  = "hashicorp/tls"
      version = "~> 4.4"
    }
  }
}

# L'abonnement et l'identité viennent des variables d'environnement ARM_*.
provider "azurerm" {
  features {}
}
