# Simule une machine Ubuntu d'Azure : systemd, SSH et l'utilisateur "ops".
# systemd a besoin de root. L'image ne sert qu'aux tests et n'est jamais publiée.
FROM ubuntu:24.04
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
      ca-certificates iproute2 iptables kmod openssh-server procps python3 sudo systemd systemd-sysv \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --create-home --shell /bin/bash ops \
    && echo 'ops ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/ops \
    && systemctl enable ssh
STOPSIGNAL SIGRTMIN+3
CMD ["/sbin/init"]
