# TrackKar

A low-cost 4G vehicle tracker built from off-the-shelf parts. A GNSS receiver and a cellular modem on an ESP32 send the vehicle's position to a self-hosted server every 5 minutes. Positions are stored in PostgreSQL.

I'm building it as an Information Engineering student. It's also the first stage of a larger project: reading live vehicle data over CAN bus (see [Roadmap](#roadmap)).

## How it works

```
 L76K GNSS ──UART──► ESP32 ──UART──► A7676E 4G modem ──HTTP POST──► Cloudflare Tunnel
                                                                          │
                                           PostgreSQL ◄── Flask API ◄─────┘
                                                      (self-hosted mini PC)
```

1. The L76K receiver outputs NMEA sentences. The ESP32 parses them with TinyGPS++.
2. Every 5 minutes, if there is a fresh fix, the ESP32 sends the position as JSON through the modem using AT commands.
3. The request goes to a domain served through a Cloudflare Tunnel, so the server needs no open ports or public IP.
4. A Flask API (run by gunicorn as a systemd service) checks the API key and stores the point in PostgreSQL.

An SMS containing `LOCATION` sent to the SIM triggers an immediate position update.

## Hardware

| Part | Purpose |
|---|---|
| ESP32 dev board | Controller |
| L76K GNSS module | Position (GPS, BeiDou, QZSS and others) |
| SIMCom A7676E-LBSE module | 4G LTE Cat-1 data and SMS |
| Prepaid SIM with data | Connectivity |
| LTE antenna and GNSS antenna | One for each module |
| Mini PC (Ubuntu) | Server, running 24/7 |

### Wiring

| Signal | ESP32 pin |
|---|---|
| GNSS TX → ESP32 RX | GPIO <pin> |
| GNSS RX ← ESP32 TX | GPIO <pin> |
| Modem TX (UTX) → ESP32 RX | GPIO <pin> |
| Modem RX (URX) ← ESP32 TX | GPIO <pin> |
| GND (all parts) | GND |

The modem uses UART2 at 115200 baud and the GNSS uses UART1 at 9600 baud. Connect the LTE antenna to the connector labelled `CAT1 A7676x`.

## Repository layout

```
firmware/tracker/
  tracker.ino            ESP32 firmware
  secrets.example.h      template for your own secrets.h
server/
  gps_api.py             Flask API
  schema.sql             database table
  requirements.txt       Python dependencies
  test_post.py           sends a test point and a wrong-key request
  gnss-api.service.example   systemd unit
  gnss-api.env.example       environment file template
docs/
```

## Setup

### 1. Database

```bash
sudo -u postgres createdb <DATABASE_NAME>
sudo -u postgres psql -d <DATABASE_NAME> -f server/schema.sql
```

### 2. API server

```bash
cd server
python3 -m venv venv
source venv/bin/activate
pip install -r requirements.txt
```

Create the secrets file from the template, restrict it, and fill in your own values:

```bash
sudo cp gnss-api.env.example /etc/gnss-api.env
sudo chmod 600 /etc/gnss-api.env
sudo nano /etc/gnss-api.env
```

Install the service. Edit the paths and user in the file first:

```bash
sudo cp gnss-api.service.example /etc/systemd/system/gnss-api.service
sudo systemctl daemon-reload
sudo systemctl enable --now gnss-api
curl http://127.0.0.1:5000/health        # {"status":"running"}
```

### 3. Cloudflare Tunnel

Create a named tunnel in the Cloudflare dashboard, point your hostname at `http://localhost:5000`, and install the connector as a service with the token Cloudflare gives you:

```bash
sudo cloudflared service install <YOUR_TOKEN>
```


### 4. Test the server

```bash
export TRACKKAR_HOST=your-hostname.example.com
export GNSS_API_KEY=your-key
python3 test_post.py       
```

### 5. Firmware

1. Install the Arduino IDE with ESP32 board support and the **TinyGPSPlus** library.
2. Copy `secrets.example.h` to `secrets.h` in the same folder as `tracker.ino` and fill in your values:
   ```cpp
   #define SECRET_API_KEY "<API_KEY>"
   #define SECRET_HOST    "<HOSTNAME>"
   #define SECRET_APN     "<CARRIER_APN>"
   ```
3. Upload to the ESP32 and open the serial monitor at 115200 baud.

`secrets.h` is in `.gitignore`. Never commit it.

After a restart, allow about 10 minutes for the modem to register on the network and the GNSS to get its first fix.

## API

| Method | Path | Description |
|---|---|---|
| `POST` | `/gps` | Store a position. Needs the API key in the JSON field `key` or the `X-API-Key` header |
| `GET` | `/health` | Returns `{"status":"running"}` |

Example body:

```json
{"key": "...", "latitude": 6.9271, "longitude": 79.8612,
 "altitude": 12.0, "speed": 0.0, "satellites": 22}
```

Responses: `200` stored, `400` invalid data, `401` wrong or missing key, `500` database error.

## Reliability

- The firmware retries after 30 seconds if a send fails, and restarts the modem after 3 failures in a row.
- The API and the tunnel both run as systemd services with automatic restart and start on boot, so the server recovers on its own after a power cut.
- With a 5-minute interval the tracker uses roughly 5–9 MB of mobile data per month.

## Limitations

- Positions are not buffered on the ESP32 while the network is down.
- The tracker needs a reasonable view of the sky for a GNSS fix.

## Roadmap

- [ ] Read endpoints (`/api/latest`, `/api/track`)
- [ ] Telegram bot: `/location`, `/status`, alert when no data arrives
- [ ] Web dashboard with Leaflet.js and OpenStreetMap
- [ ] HTTPS from the modem and separate read and write keys
- [ ] Store-and-forward of unsent positions
- [ ] CAN bus / OBD-II reader (SN65HVD230) for speed, RPM and other vehicle data

## Tech

ESP32 · Arduino C++ · AT commands · NMEA · Python · Flask · gunicorn · PostgreSQL · systemd · Cloudflare Tunnel
