output "url" {
  description = "Adresse publique du jeu."
  value       = "http://${azurerm_public_ip.main.fqdn}"
}

# Transmet à Ansible l'adresse des machines et la clé SSH.
resource "local_sensitive_file" "ssh_key" {
  filename        = pathexpand("~/.ssh/${var.project}")
  content         = tls_private_key.ssh.private_key_openssh
  file_permission = "0600"
}

resource "local_file" "inventory" {
  filename = "${path.module}/../ansible/inventory/generated.yaml"
  content = yamlencode({
    k3s = {
      hosts = {
        for name, index in local.nodes : name => {
          ansible_host = azurerm_public_ip.main.ip_address
          ansible_port = azurerm_lb_nat_rule.ssh[name].frontend_port
          private_ip   = azurerm_network_interface.node[name].private_ip_address
        }
      }
      vars = {
        ansible_user                 = "ops"
        ansible_ssh_private_key_file = local_sensitive_file.ssh_key.filename
        public_fqdn                  = azurerm_public_ip.main.fqdn
      }
    }
  })
}
