# TrackKar
Low-cost 4G GPS vehicle tracker: ESP32 + GNSS + SIMCom A7676E modem logging positions to a Flask/PostgreSQL server over a Cloudflare Tunnel.


TrackKar is a low-cost vehicle tracker. An ESP32 reads a GNSS receiver and sends the position every 5 minutes over the 4G network, through a SIMCom A7676E modem, to a Flask API that stores it in PostgreSQL on a Linux mini PC. A Cloudflare Tunnel makes the server reachable without a public IP address, and an API key keeps strangers from writing data. Planned: Telegram alerts, a live map, and vehicle data over CAN bus.
