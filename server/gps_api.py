import hmac
import os
from datetime import datetime, timezone
from flask import Flask, request, jsonify
import psycopg2

API_KEY = os.environ["<APIKEY>"]
DB = dict(
    host=os.environ.get("DB_HOST", "localhost"),
    port=int(os.environ.get("DB_PORT", "<PORT>")),
    dbname=os.environ.get("DB_NAME", "<DATABASE>"),
    user=os.environ.get("DB_USER", "<DBUSER>"),
    password=os.environ["<DATABASE_PASSWORD>"],
)

app = Flask(__name__)


def authorized(data):
    key = request.headers.get("X-API-Key") or data.get("key", "")
    return hmac.compare_digest(str(key), API_KEY)


@app.route("/gps", methods=["POST"])
def receive_gps():
    data = request.get_json(silent=True)
    if not isinstance(data, dict):
        return jsonify(status="error", message="invalid json"), 400
    if not authorized(data):
        return jsonify(status="unauthorized"), 401
    try:
        lat = float(data["latitude"])
        lon = float(data["longitude"])
        alt = float(data.get("altitude", 0.0))
        speed = float(data.get("speed", data.get("speed_kmh", 0.0)))
        sats = int(data.get("satellites", 0))
    except (KeyError, TypeError, ValueError):
        return jsonify(status="error", message="bad fields"), 400
    if not (-90 <= lat <= 90 and -180 <= lon <= 180):
        return jsonify(status="error", message="out of range"), 400

    conn = None
    try:
        conn = psycopg2.connect(**DB)
        with conn, conn.cursor() as cur:
            cur.execute(
                "INSERT INTO gnss_data (timestamp, latitude, longitude, altitude, speed, satellites) "
                "VALUES (%s, %s, %s, %s, %s, %s)",
                (datetime.now(timezone.utc), lat, lon, alt, speed, sats),
            )
        return jsonify(status="ok"), 200
    except Exception as e:
        print(f"DB error: {e}")
        return jsonify(status="error", message="db"), 500
    finally:
        if conn:
            conn.close()


@app.route("/health", methods=["GET"])
def health():
    return jsonify(status="running"), 200


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000, debug=False)
