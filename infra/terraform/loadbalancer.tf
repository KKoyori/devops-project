# Point d'entrée unique : les nœuds n'ont pas d'adresse publique, et un nœud en
# panne ne reçoit plus de trafic.
locals {
  frontend_name = "public"
  # Port public => vérification de l'état des nœuds sur ce même port.
  public_ports = { http = 80, https = 443, kubernetes = 6443 }
}

resource "azurerm_public_ip" "main" {
  name                = "${var.project}-ip"
  location            = azurerm_resource_group.main.location
  resource_group_name = azurerm_resource_group.main.name
  allocation_method   = "Static"
  sku                 = "Standard"
  # L'adresse reste joignable si une zone tombe, même une zone sans nœud.
  zones             = ["1", "2", "3"]
  domain_name_label = "${var.project}-${random_string.dns.result}"
  tags              = local.tags
}

resource "azurerm_lb" "main" {
  name                = "${var.project}-lb"
  location            = azurerm_resource_group.main.location
  resource_group_name = azurerm_resource_group.main.name
  sku                 = "Standard"
  tags                = local.tags

  frontend_ip_configuration {
    name                 = local.frontend_name
    public_ip_address_id = azurerm_public_ip.main.id
  }
}

resource "azurerm_lb_backend_address_pool" "nodes" {
  name            = "nodes"
  loadbalancer_id = azurerm_lb.main.id
}

resource "azurerm_lb_probe" "public" {
  for_each = local.public_ports

  name                = each.key
  loadbalancer_id     = azurerm_lb.main.id
  protocol            = "Tcp"
  port                = each.value
  interval_in_seconds = 5
}

resource "azurerm_lb_rule" "public" {
  for_each = local.public_ports

  name                           = each.key
  loadbalancer_id                = azurerm_lb.main.id
  protocol                       = "Tcp"
  frontend_port                  = each.value
  backend_port                   = each.value
  frontend_ip_configuration_name = local.frontend_name
  backend_address_pool_ids       = [azurerm_lb_backend_address_pool.nodes.id]
  probe_id                       = azurerm_lb_probe.public[each.key].id
  disable_outbound_snat          = true
}

# Accès Internet sortant des nœuds.
resource "azurerm_lb_outbound_rule" "nodes" {
  name                     = "outbound"
  loadbalancer_id          = azurerm_lb.main.id
  protocol                 = "All"
  backend_address_pool_id  = azurerm_lb_backend_address_pool.nodes.id
  allocated_outbound_ports = 8000

  frontend_ip_configuration {
    name = local.frontend_name
  }
}

# SSH : port public 2201 pour le nœud 1, 2202 pour le nœud 2...
resource "azurerm_lb_nat_rule" "ssh" {
  for_each = local.nodes

  name                           = "ssh-${each.key}"
  resource_group_name            = azurerm_resource_group.main.name
  loadbalancer_id                = azurerm_lb.main.id
  protocol                       = "Tcp"
  frontend_port                  = 2201 + each.value
  backend_port                   = 22
  frontend_ip_configuration_name = local.frontend_name
}
