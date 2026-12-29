resource "tls_private_key" "ssh" {
  algorithm = "RSA"
  rsa_bits  = 4096
}

resource "azurerm_network_interface" "node" {
  for_each = local.nodes

  name                = "${each.key}-nic"
  location            = azurerm_resource_group.main.location
  resource_group_name = azurerm_resource_group.main.name
  tags                = local.tags

  ip_configuration {
    name                          = "internal"
    subnet_id                     = azurerm_subnet.nodes.id
    private_ip_address_allocation = "Static"
    private_ip_address            = cidrhost(azurerm_subnet.nodes.address_prefixes[0], 10 + each.value)
  }
}

resource "azurerm_network_interface_backend_address_pool_association" "node" {
  for_each = local.nodes

  network_interface_id    = azurerm_network_interface.node[each.key].id
  ip_configuration_name   = "internal"
  backend_address_pool_id = azurerm_lb_backend_address_pool.nodes.id
}

resource "azurerm_network_interface_nat_rule_association" "ssh" {
  for_each = local.nodes

  network_interface_id  = azurerm_network_interface.node[each.key].id
  ip_configuration_name = "internal"
  nat_rule_id           = azurerm_lb_nat_rule.ssh[each.key].id
}

resource "azurerm_linux_virtual_machine" "node" {
  for_each = local.nodes

  name                  = each.key
  location              = azurerm_resource_group.main.location
  resource_group_name   = azurerm_resource_group.main.name
  size                  = var.vm_size
  zone                  = length(var.zones) > 0 ? var.zones[each.value % length(var.zones)] : null
  network_interface_ids = [azurerm_network_interface.node[each.key].id]
  admin_username        = "ops"
  tags                  = local.tags

  # Connexion par clé uniquement.
  disable_password_authentication = true
  admin_ssh_key {
    username   = "ops"
    public_key = tls_private_key.ssh.public_key_openssh
  }

  os_disk {
    caching              = "ReadWrite"
    storage_account_type = "StandardSSD_LRS"
    disk_size_gb         = 32
  }

  source_image_reference {
    publisher = "Canonical"
    offer     = "ubuntu-24_04-lts"
    sku       = "server"
    version   = "latest"
  }
}

resource "azurerm_dev_test_global_vm_shutdown_schedule" "node" {
  for_each = var.shutdown_time == null ? {} : local.nodes

  virtual_machine_id    = azurerm_linux_virtual_machine.node[each.key].id
  location              = azurerm_resource_group.main.location
  daily_recurrence_time = var.shutdown_time
  timezone              = "Romance Standard Time"
  tags                  = local.tags

  notification_settings {
    enabled = false
  }
}
