FROM nginx:alpine

WORKDIR /usr/share/nginx/html

# Static dashboard assets
COPY . .

# Reverse-proxy config (serves static files + proxies /api to the backend)
COPY nginx.conf /etc/nginx/conf.d/default.conf

EXPOSE 80
