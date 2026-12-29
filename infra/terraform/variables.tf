variable "project" {
  description = "Préfixe du nom des ressources."
  type        = string
  default     = "wikimaster"
}

variable "location" {
  description = "Région Azure, parmi celles autorisées par l'abonnement étudiant."
  type        = string
  default     = "germanywestcentral"
}

variable "zones" {
  description = "Zones de disponibilité où répartir les nœuds. Vide si la région n'en propose pas."
  type        = list(string)
  default     = ["1", "2", "3"]
}

variable "node_count" {
  description = "Nombre de nœuds. Un nombre impair, pour qu'etcd garde une majorité."
  type        = number
  default     = 3

  validation {
    condition     = var.node_count % 2 == 1
    error_message = "Le nombre de nœuds doit être impair."
  }
}

variable "vm_size" {
  description = "Taille des machines virtuelles."
  type        = string
  default     = "Standard_B2als_v2"
}

variable "admin_cidr" {
  description = "Adresses autorisées en SSH et sur l'API Kubernetes. Par défaut, l'adresse publique actuelle."
  type        = string
  default     = null
}

variable "shutdown_time" {
  description = "Heure d'arrêt quotidien des machines (HHMM), pour économiser le crédit. null pour désactiver."
  type        = string
  default     = "2300"
}
