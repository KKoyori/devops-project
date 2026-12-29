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
  --namespace cnpg-system --create-namespace --wait

# Le jeu
kubectl apply -f deploy/namespace.yaml
helm upgrade --install wm deploy/helm/wikimaster --namespace wikimaster
kubectl -n wikimaster wait --for=condition=Ready cluster/wm-db --timeout=5m

# Accès sur http://localhost:8080
kubectl -n wikimaster port-forward service/wm-frontend 8080:80
```

`kind delete cluster --name wikimaster` supprime tout, y compris les données.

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
