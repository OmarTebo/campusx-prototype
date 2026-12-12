FROM python:3.11-slim

WORKDIR /app

# Minimal GLib runtime for headless OpenCV / Ultralytics (no libgl1 GUI libs needed)
RUN apt-get update && apt-get install -y --no-install-recommends \
    libglib2.0-0 \
    && rm -rf /var/lib/apt/lists/*

# Install CPU-only PyTorch first, then remaining pinned deps, ensuring headless OpenCV only
COPY requirements.txt .
RUN pip install --no-cache-dir --index-url https://download.pytorch.org/whl/cpu \
        torch==2.14.1+cpu torchvision==0.29.1+cpu \
    && pip install --no-cache-dir -r requirements.txt \
    && pip uninstall -y opencv-python \
    && pip install --no-cache-dir --force-reinstall --no-deps opencv-python-headless==4.14.0.94

# Build-time sanity check: CPU-only torch, headless cv2 only, ultralytics, and lap (ByteTrack)
RUN python -c "import torch, torchvision, cv2, ultralytics, lap, importlib.metadata as m; \
assert not torch.backends.cuda.is_built(), 'Expected CPU-only torch'; \
pkgs = {d.metadata['Name'].lower() for d in m.distributions()}; \
assert 'opencv-python-headless' in pkgs and 'opencv-python' not in pkgs, pkgs & {'opencv-python', 'opencv-python-headless'}; \
print('Sanity OK:', torch.__version__, torchvision.__version__, cv2.__version__, ultralytics.__version__, lap.__version__)"

# Copy application source and model
COPY web_count1.py .
COPY yolov8n.pt .

# Expose Flask port
EXPOSE 5000

# Run the headcounter
CMD ["python", "web_count1.py"]
