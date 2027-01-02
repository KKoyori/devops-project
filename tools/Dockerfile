# Tous les outils de déploiement, dans la même version pour tout le monde.
FROM hashicorp/terraform:1.17.3 AS terraform
FROM alpine/helm:4.3.3 AS helm
FROM registry.k8s.io/kubectl:v1.37.0 AS kubectl

FROM python:3.13-slim-trixie
RUN apt-get update \
    && apt-get install -y --no-install-recommends curl git jq openssh-client \
    && rm -rf /var/lib/apt/lists/*
RUN pip install --no-cache-dir ansible-core==2.22.1 azure-cli==2.94.1
COPY --from=terraform /bin/terraform /usr/local/bin/
COPY --from=helm /usr/bin/helm /usr/local/bin/
COPY --from=kubectl /bin/kubectl /usr/local/bin/
COPY entrypoint.sh /usr/local/bin/
# Les dossiers existent avant le montage des volumes pour en garder le
# propriétaire.
RUN useradd --create-home --uid 1000 tools \
    && install -d -o tools -g tools -m 700 /home/tools/.azure /home/tools/.ssh /home/tools/.kube
USER 1000:1000
ENV ANSIBLE_CONFIG=/work/infra/ansible/ansible.cfg KUBECONFIG=/home/tools/.kube/wikimaster
WORKDIR /work
ENTRYPOINT ["entrypoint.sh"]
CMD ["bash"]
