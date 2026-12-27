# ISIMA Wiki Master

Jeu de cartes à collectionner basé sur les articles de Wikipédia, déployé avec
une chaîne DevOps complète.

Projet DevOps ISIMA 2027, réalisé par Lucas Chanet et Marin Chauvet.

## Organisation du dépôt

| Dossier    | Contenu                                         |
|------------|-------------------------------------------------|
| `backend/` | API C++ : recherche de cartes et collections     |
| `frontend/`| Interface HTML/JS servie par Nginx              |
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
