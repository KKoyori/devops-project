# ISIMA Wiki Master

Jeu de cartes à collectionner basé sur les articles de Wikipédia, déployé avec
une chaîne DevOps complète.

Projet DevOps ISIMA 2027, réalisé par Lucas Chanet et Marin Chauvet.

## Organisation du dépôt

| Dossier    | Contenu                                         |
|------------|-------------------------------------------------|
| `backend/` | API C++ : recherche de cartes et collections     |
| `frontend/`| Interface HTML/JS servie par Nginx              |
| `deploy/`  | Chart Helm et cluster local de test             |
| `infra/`   | Terraform (réseau et machines Azure) et Ansible (Kubernetes) |
| `tools/`   | Conteneur avec tous les outils de déploiement   |
| `scripts/` | Contrôles de qualité, communs à la CI et au poste |

## Lancer le jeu en local

Seul Docker est nécessaire. Copier `.env.example` vers `.env`, y choisir un mot
de passe, puis :

```sh
docker compose up --build
```

Le jeu est disponible sur <http://localhost:8080>. Les collections sont gardées
dans un volume Docker : elles survivent à `docker compose down`.

## Lancer les tests du backend

La compilation se fait dans l'image :

```sh
docker build --target test backend
```

Le test d'intégration avec PostgreSQL est ignoré si la variable
`TEST_DATABASE_URL` n'est pas définie.

## Intégration continue

GitHub Actions vérifie chaque pull request : format et qualité du code, recherche
de secrets et de mauvaises configurations, tests avec une vraie base PostgreSQL,
puis recherche de vulnérabilités dans les images. Seule la branche `main` publie
les images sur GHCR, avec l'empreinte du commit comme version.

Les mêmes contrôles se lancent en local, depuis un terminal Bash :

```sh
./scripts/lint.sh
```

## Tester Kubernetes en local

Outils nécessaires : Docker, [Kind](https://kind.sigs.k8s.io),
[Helm](https://helm.sh) et kubectl.

```sh
# Cluster : un control plane et trois workers
kind create cluster --config deploy/kind/cluster.yaml

# Opérateur qui gère PostgreSQL
helm repo add cnpg https://cloudnative-pg.github.io/charts
helm upgrade --install cnpg cnpg/cloudnative-pg --version 0.30.0 \
  --namespace cnpg-system --create-namespace --set replicaCount=2 --wait

# Le jeu
kubectl apply -f deploy/namespace.yaml
helm upgrade --install wm deploy/helm/wikimaster --namespace wikimaster
kubectl -n wikimaster wait --for=condition=Ready cluster/wm-db --timeout=5m

# Accès sur http://localhost:8080
kubectl -n wikimaster port-forward service/wm-frontend 8080:80
```

`kind delete cluster --name wikimaster` supprime tout, y compris les données.

### Ajouter la supervision

```sh
kubectl create namespace monitoring
kubectl apply -f deploy/monitoring/networkpolicy.yaml
helm upgrade --install monitoring \
  oci://ghcr.io/prometheus-community/charts/kube-prometheus-stack --version 97.3.1 \
  --namespace monitoring -f deploy/monitoring/values.yaml --wait
helm upgrade wm deploy/helm/wikimaster --namespace wikimaster --set monitoring.enabled=true

# Tableau de bord « Wiki Master » sur http://localhost:3000/grafana/
kubectl -n monitoring port-forward service/monitoring-grafana 3000:80
```

## Choix d'architecture : Kubernetes

- **Helm** : un seul paquet décrit toute l'application, et `values.yaml` regroupe
  ce qui change d'un environnement à l'autre.
- **Pods répartis** : les copies d'un même service sont placées sur des nœuds
  différents, donc la perte d'un nœud laisse toujours une copie disponible.
- **Mises à jour sans coupure** : un nouveau pod doit être prêt avant qu'un ancien
  soit arrêté.
- **CloudNativePG** : PostgreSQL a un primaire et deux copies. L'opérateur promeut
  une copie si le primaire tombe. Un simple StatefulSet redémarrerait la base mais
  ne saurait pas faire cette bascule.
- **Réplication synchrone** : une carte collectée est confirmée une fois écrite sur
  deux nœuds. Si aucune copie n'est disponible, le jeu continue sur le primaire.
- **Moindre privilège** : pas de root, système de fichiers en lecture seule, aucune
  capacité Linux et pas d'accès à l'API Kubernetes pour nos pods.

### Test : perte du nœud qui porte la base principale

Nœud arrêté brutalement (`docker kill`) sur le cluster local, avec le jeu
interrogé en continu :

| Temps  | Événement                                                     |
|--------|---------------------------------------------------------------|
| 0 s    | arrêt du nœud, la page reste servie, collections indisponibles |
| 54 s   | Kubernetes déclare le nœud perdu                              |
| 59 s   | CloudNativePG lance la bascule                                |
| 76 s   | une copie devient la base principale                          |
| < 97 s | collections de nouveau accessibles, sans perte de carte       |

L'essentiel du délai vient de la détection du nœud perdu par Kubernetes.

## Choix d'architecture : sécurité

- **Réseau fermé par défaut** : les NetworkPolicies n'ouvrent que le chemin
  ingress, frontend, backend, base de données. Un frontend compromis ne peut pas
  joindre la base. Le backend peut sortir vers Internet pour lire Wikipédia, mais
  pas vers le réseau interne ni les métadonnées du cloud.
- **Pods restreints** : le namespace applique le niveau `restricted` de Kubernetes,
  qui refuse tout pod demandant root ou des privilèges.
- **Aucun secret dans Git** : CloudNativePG génère le mot de passe de la base dans
  le cluster. Sealed Secrets a été écarté : il sert à stocker un secret chiffré
  dans Git, or nous n'en avons aucun à y mettre.
- **Chaîne d'approvisionnement** : la CI cherche les secrets oubliés et les
  vulnérabilités, et ses actions tierces sont figées par empreinte.

Les règles réseau se vérifient depuis de vrais pods, une fois le jeu installé :

```sh
./scripts/test-network.sh
```

## Choix d'architecture : supervision

- **Prometheus et Grafana** : Prometheus relève les mesures toutes les 15 à 30 s,
  Grafana les affiche. Le backend publie ses propres mesures (trafic, erreurs, temps de
  réponse, cartes collectées) sur un port séparé, invisible pour les joueurs.
- **Tout est dans Git** : le tableau de bord, les alertes et les réglages. Rien n'est
  configuré à la main dans Grafana, où personne ne peut se connecter ni écrire.
- **Alertes testées** : jeu indisponible, trop d'erreurs, réponses lentes, base sans
  primaire, copie de la base manquante, nœud perdu. La CI rejoue des scénarios avec
  `promtool`.
- **Historique non conservé** : les mesures restent dans le pod de Prometheus. S'il
  change de nœud, il repart aussitôt mais sans le passé.
- **Pas de notification** : les alertes se lisent dans Grafana. Les envoyer par message
  demanderait un destinataire et un secret.

Essai sur les trois machines simulées, un nœud éteint brutalement : les alertes « nœud
perdu » et « copie de la base manquante » se déclenchent en moins de 2 min 30.

## Déployer sur Azure

Tout se lance depuis GitHub Actions : Terraform crée les machines, puis Ansible y
installe Kubernetes. Aucun mot de passe Azure n'est stocké sur GitHub.

### Préparation, une seule fois

1. Dans GitHub, **Settings > Environments**, créer l'environnement `azure` **avant
   tout lancement**. Y activer **Required reviewers** avec le propriétaire de
   l'abonnement, et limiter **Deployment branches** à `main`.
2. Dans [Azure Cloud Shell](https://shell.azure.com), avec le compte propriétaire de
   l'abonnement :

   ```sh
   git clone https://github.com/KKoyori/devops-project.git
   ./devops-project/scripts/azure-bootstrap.sh
   ```

3. Copier les quatre valeurs affichées dans les secrets de l'environnement `azure`.

Pour un autre dépôt, adapter d'abord la variable `subject` du script.

### Lancement

Dans **Actions > Infrastructure > Run workflow**, choisir :

| Action        | Effet                                                       |
| ------------- | ----------------------------------------------------------- |
| Prévisualiser | affiche ce qui serait créé, sans rien modifier              |
| Créer         | crée ou met à jour les machines, puis installe Kubernetes   |
| Supprimer     | supprime les machines et arrête leur facturation            |

Le déploiement attend ensuite l'approbation du propriétaire de l'abonnement.

Les machines s'éteignent chaque soir à 23 h et ne se rallument pas seules. Cocher
**Garder les machines allumées la nuit** pour laisser le jeu en ligne. L'ensemble
coûte alors environ 4,50 $ par jour, hors taxes, aux tarifs de décembre 2026.

## Installer Kubernetes sur les machines

Terraform écrit l'inventaire d'Ansible, puis le workflow lance le playbook
`infra/ansible/site.yaml`. Il peut être relancé sans risque : il ne change que ce
qui doit l'être. Pour mettre à jour K3s, modifier la version et l'empreinte dans
`roles/k3s/defaults/main.yaml`, puis relancer **Créer** : les nœuds passent un par un.

Le même code se teste sans Azure, sur trois machines simulées dans Docker :

```sh
./scripts/test-ansible.sh up
./scripts/test-ansible.sh kubectl get nodes
./scripts/test-ansible.sh down
```

### Remplacer un nœud perdu

1. Retirer l'ancien nœud du cluster : `kubectl delete node wikimaster-node-1`.
2. Supprimer sa machine virtuelle et son disque dans Azure.
3. Relancer **Créer** : Terraform recrée la machine et Ansible la fait entrer dans le
   cluster, sans redémarrer les autres.
4. La copie de la base que portait ce nœud est perdue avec son disque. Supprimer son
   volume et son pod (ici `wm-db-3`) pour que l'opérateur en recrée une :

   ```sh
   kubectl -n wikimaster delete pvc/wm-db-3 pod/wm-db-3
   ```

## Choix d'architecture : infrastructure

- **Trois nœuds, tous identiques** : chacun peut porter le control plane et le
  jeu. Il faut trois membres à etcd pour garder une majorité quand un nœud tombe.
- **Région Spain Central** : la seule région autorisée par l'abonnement étudiant qui
  donne accès à deux zones de disponibilité pour cette taille de machine (x86).
- **Deux zones pour trois nœuds** : la perte d'un nœud, ou de la zone qui en a un
  seul, laisse une majorité à etcd. La perte de l'autre zone arrête le cluster :
  il faudrait une troisième zone, bloquée par l'abonnement.
- **Un seul point d'entrée** : le load balancer Azure porte l'unique adresse
  publique et n'envoie du trafic qu'aux nœuds qui répondent.
- **Accès d'administration filtré** : SSH et l'API Kubernetes ne sont ouverts qu'à
  l'adresse IP de la machine qui déploie, et SSH n'accepte que des clés.
- **Pas d'AKS** : le Kubernetes géré par Azure rendrait Ansible inutile, alors que
  la configuration des serveurs fait partie du projet.
- **K3s** : un Kubernetes complet en un seul programme, assez léger pour des
  machines de 4 Go. Ses fichiers sont vérifiés par empreinte avant l'installation.
- **Secrets** : chiffrés dans etcd. Le jeton du cluster est généré par K3s sur le
  premier nœud et n'est jamais écrit dans le dépôt.
- **Composants du cluster doublés** : un Traefik par nœud et deux CoreDNS. K3s n'en
  lance qu'un de chaque, dont la panne couperait tout le site.
- **Pannes détectées plus vite** : un nœud muet est déclaré perdu après 20 s au lieu
  de 50, et ses pods sont déplacés 30 s plus tard au lieu de 300.
- **Déploiement sans mot de passe** : GitHub prouve son identité à Azure avec un jeton
  temporaire (OIDC). Azure ne l'accepte que pour l'environnement `azure` de ce dépôt,
  et l'identité utilisée n'a de droits que dans le groupe de ressources du projet.
- **Approbation manuelle** : la création a un coût, une personne la valide à chaque fois.
- **État Terraform dans Azure** : chaque déploiement repart du même état, verrouillé
  pendant son usage. Il contient la clé SSH : le stockage est privé et n'accepte que
  les identités Azure, pas de clé d'accès partagée.

Essai sur les trois machines simulées : extinction brutale du nœud qui porte la base
principale, pendant que les deux autres sont interrogés sans arrêt.

| Mesure                                  | 1 opérateur PostgreSQL | 2 opérateurs |
| --------------------------------------- | ---------------------- | ------------ |
| Nœud déclaré perdu                      | 18 s                   | 42 s         |
| Dernier échec sur la page               | 19 s                   | 43 s         |
| Collections de nouveau accessibles      | 87 s                   | 70 s         |

Aucune carte n'a été perdue. Le délai de détection varie, sans doute selon que le
nœud éteint dirigeait ou non le cluster. Un second opérateur évite d'attendre son
redémarrage quand il se trouve sur le nœud perdu.
