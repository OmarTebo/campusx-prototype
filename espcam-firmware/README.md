# Eye firmware — dumb streamer (Hiwonder ESP32-S3 CAM + GC2145)

PC does all AI. This firmware only serves JPEG over WiFi.

## Board truth (verified 2026-10-16)
* ESP32-S3 rev v0.2 (MAC `d8:3b:da:a9:9c:d8`), 8MB flash, **no working PSRAM** (`psram=0`
  — ID probe fails quad+octal; framebuffers live in DRAM, frame capped at 240x240).
* Module: Hiwonder ESP32 S3-Cam DIP-16 on carrier v1.0 (CH340, USB-C, **COM17**).
* Sensor: GC2145 `TY-G2145-21MM` (no HW JPEG) → RGB565 capture + `frame2jpg_cb()` soft-JPEG.
* Pins: `CAMERA_MODEL_HIWONDER_S3` (XCLK 15MHz) — `include/camera_pins.h`.
* PlatformIO env: `hiwonder-s3` (default). `ai-thinker` env parked for classic boards.

## Flash (USB-C, no TTL wiring)

```bat
cd head_counter\firmware
pio run -e hiwonder-s3 -t upload
pio device monitor -b 115200
```

Carrier auto-handles BOOT/RST. Expect boot banner:
`psram=0 flash=8388608` → `sensor PID=0x2145` → `jpg scratch 65536B` →
`WiFi OK ip=... rssi=...` → `READY poll http://.../jpg`.

## Endpoints (port 80, full contract in docs/03-api-reference.md)

| Path | Purpose |
|---|---|
| `/` | status page + inline photo |
| `/jpg` | single JPEG — Brain polls this @1Hz |
| `/stream` | MJPEG browser debug (~5FPS, 5min auto-break; NOT the counted path) |
| `/tune` | live sensor tune: `?b=..&c=..&s=..&ae=..&agc=..&aecv=..&wb=..&vf=..&hm=` |
| `/health` | JSON: ip, rssi, uptime_s, free_heap, psram |

## WiFi secrets

Real file `include/wifi_secrets.h` is gitignored. Copy from
`wifi_secrets.example.h` and fill. Never commit the real one.

## Play here

See `docs/06-playbook.md` — flash → serial → curl → /tune → viewer rites and
deliberate-break experiments. Low-level audit: `docs/04-deep-dive.md`.
