import os
import requests

HOST = os.environ["TRACKKAR_HOST"]
KEY = os.environ["<API_KEY>"]
body = {"latitude": 6.9271, "longitude": 79.8612, "altitude": 10.0,
        "speed": 0.0, "satellites": 8}

r = requests.post(f"http://{HOST}/gps", json={**body, "key": KEY}, timeout=15, allow_redirects=False)
print("good key:", r.status_code, r.text)

r = requests.post(f"http://{HOST}/gps", json={**body, "key": "wrong"}, timeout=15, allow_redirects=False)
print("bad key:", r.status_code, r.text)
