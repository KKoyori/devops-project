FROM nginx:1.30-alpine-slim
# Applique les correctifs de sécurité parus depuis l'image de base, puis
# permet à Nginx de tourner sans root : seuls /tmp et conf.d sont écrits.
RUN apk upgrade --no-cache \
    && sed -i -e '/^user /d' -e 's#^pid .*#pid /tmp/nginx.pid;#' /etc/nginx/nginx.conf \
    && chown nginx:nginx /etc/nginx/conf.d /etc/nginx/conf.d/default.conf
USER 101:101
# Adresse de l'API, injectée dans la configuration au démarrage.
ENV BACKEND_URL=http://backend:8080
COPY nginx/default.conf.template /etc/nginx/templates/
COPY public/ /usr/share/nginx/html/
EXPOSE 8080
