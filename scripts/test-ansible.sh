#!/usr/bin/env bash
# Installe le cluster sur trois machines simulées dans Docker, sans Azure.
#   up       crée les machines et lance Ansible
#   play     relance Ansible
#   replace  remplace la machine 1 par une machine vide
#   kubectl  lance kubectl sur le cluster
#   down     supprime tout
set -euo pipefail
cd "$(dirname "$0")/.."
export MSYS_NO_PATHCONV=1
repo=$(pwd -W 2>/dev/null || pwd)
net=wm-ansible

tools() {
  docker run --rm --network "$net" -v "$repo:/work:ro" -v "$net:/home/tools" \
    -e ANSIBLE_CONFIG=/work/infra/ansible/ansible.cfg -e KUBECONFIG=/home/tools/.kube/wikimaster \
    -w /work/infra/ansible --entrypoint "$1" wikimaster-tools "${@:2}"
}
node() {
  docker run -d --name "wm-node-$1" --hostname "wikimaster-node-$1" --network "$net" --ip "10.30.0.1$1" \
    --privileged --cgroupns private --tmpfs /run --tmpfs /tmp -v /var/lib/rancher -v /var/lib/kubelet \
    wm-ansible-node >/dev/null
  # Comme sur une vraie machine, où systemd partage les points de montage.
  docker exec "wm-node-$1" mount --make-rshared /
  docker exec "wm-node-$1" install -d -o ops -g ops -m 700 /home/ops/.ssh
  tools cat /home/tools/.ssh/id.pub |
    docker exec -i "wm-node-$1" install -o ops -g ops -m 600 /dev/stdin /home/ops/.ssh/authorized_keys
}
play() { tools ansible-playbook -i /home/tools/inventory.yaml site.yaml "$@"; }
down() {
  docker rm -fv wm-node-1 wm-node-2 wm-node-3 >/dev/null 2>&1 || true
  docker network rm "$net" >/dev/null 2>&1 || true
  docker volume rm "$net" >/dev/null 2>&1 || true
}

case "${1:-}" in
  up)
    down
    docker build -q -t wikimaster-tools tools &
    docker build -q -t wm-ansible-node infra/ansible/test &
    wait
    docker network create --subnet 10.30.0.0/24 "$net" >/dev/null
    tools bash -c '
      mkdir -p -m 700 ~/.ssh ~/.kube && ssh-keygen -q -t ed25519 -N "" -f ~/.ssh/id
      {
        echo "k3s:"
        echo "  vars: {ansible_user: ops, ansible_ssh_private_key_file: ~/.ssh/id, public_fqdn: wm-node-2}"
        echo "  hosts:"
        for i in 1 2 3; do
          echo "    wikimaster-node-$i: {ansible_host: 10.30.0.1$i, private_ip: 10.30.0.1$i}"
        done
      } > ~/inventory.yaml'
    for i in 1 2 3; do node "$i" & done
    wait
    play
    ;;
  play) play "${@:2}" ;;
  replace)
    docker rm -fv wm-node-1 >/dev/null
    tools kubectl delete node wikimaster-node-1
    tools ssh-keygen -R 10.30.0.11 >/dev/null 2>&1
    node 1
    play
    ;;
  kubectl) tools kubectl "${@:2}" ;;
  down) down ;;
  *)
    sed -n '2,7p' "$0"
    exit 2
    ;;
esac
