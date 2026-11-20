FROM nginx:alpine

WORKDIR /usr/share/nginx/html

# Copy static frontend assets
COPY . .

# Expose port 5173 (Vite default, mapped to nginx 80 internally)
EXPOSE 5173

# Use nginx to serve static files
CMD ["nginx", "-g", "daemon off;"]
