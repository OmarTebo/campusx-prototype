FROM python:3.11-slim

WORKDIR /app

# Copy minimal bridge requirements first for Docker layer caching
COPY requirements-bridge.txt .
RUN pip install --no-cache-dir -r requirements-bridge.txt

# Copy only the MQTT bridge script
COPY mqtt_bridge.py .

# Expose no ports (bridge is a background worker)
CMD ["python", "mqtt_bridge.py"]
