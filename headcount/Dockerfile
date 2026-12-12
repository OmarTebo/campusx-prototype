FROM python:3.11-slim

WORKDIR /app

# Install OpenCV system dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    libgl1 \
    libglib2.0-0 \
    && rm -rf /var/lib/apt/lists/*

# Copy requirements and install Python deps
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# Copy application source and model
COPY web_count1.py .
COPY yolov8n.pt .

# Expose Flask port
EXPOSE 5000

# Run the headcounter
CMD ["python", "web_count1.py"]
