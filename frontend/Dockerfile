# Nginx sans root, à l'écoute sur le port 8080.
FROM nginxinc/nginx-unprivileged:1.29-alpine
# Adresse de l'API, injectée dans la configuration au démarrage.
ENV BACKEND_URL=http://backend:8080
COPY nginx/default.conf.template /etc/nginx/templates/
COPY public/ /usr/share/nginx/html/
EXPOSE 8080
