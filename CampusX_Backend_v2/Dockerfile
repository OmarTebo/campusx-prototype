FROM node:18-alpine

WORKDIR /app

# Install Python build tools for native modules (if any)
RUN apk add --no-cache python3 make g++

# Copy package files first for layer caching
COPY package*.json ./

RUN npm ci --omit=dev

# Copy application source
COPY . .

# Expose HTTP port
EXPOSE 3000

# Start the backend
CMD ["node", "src/server.js"]
