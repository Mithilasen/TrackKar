#include <TinyGPS++.h>
#include "secrets.h"

#define GNSS_RX <pin_number>
#define GNSS_TX <pin_number>
#define MODEM_RX <pin_number>
#define MODEM_TX <pin_number>

const char* APN = SECRET_APN;
const char* HOST = SECRET_HOST;
const char* API_KEY = SECRET_API_KEY;
const uint32_t INTERVAL_MS = 300000;
const uint32_t FIX_MAX_AGE_MS = 10000;

HardwareSerial gnssSerial(1);
HardwareSerial modem(2);
TinyGPSPlus gps;

uint32_t nextSend = 0;
uint32_t lastRx = 0;
int failCount = 0;
String idleBuf;

void feedGnss() {
  while (gnssSerial.available()) gps.encode(gnssSerial.read());
}

void scanSMS(const String& s) {
  int i = s.indexOf("+CMT:");
  if (i < 0) return;
  int eol = s.indexOf('\n', i);
  if (eol < 0) return;
  String text = s.substring(eol + 1);
  text.trim();
  text.toUpperCase();
  Serial.println("SMS: " + text);
  if (text.indexOf("LOCATION") >= 0) nextSend = millis();
}

void drain() {
  String s;
  while (modem.available()) s += (char)modem.read();
  if (s.length()) scanSMS(s);
}

String readUntil(const char* k1, const char* k2, uint32_t timeout) {
  String r;
  uint32_t t = millis();
  while (millis() - t < timeout) {
    feedGnss();
    while (modem.available()) r += (char)modem.read();
    int p;
    if (k1 && (p = r.indexOf(k1)) >= 0 && r.indexOf('\n', p) >= 0) break;
    if (k2 && (p = r.indexOf(k2)) >= 0 && r.indexOf('\n', p) >= 0) break;
  }
  delay(50);
  while (modem.available()) r += (char)modem.read();
  return r;
}

String sendAT(const String& cmd, uint32_t timeout = 3000, const char* waitKey = nullptr) {
  drain();
  modem.println(cmd);
  String r = waitKey ? readUntil(waitKey, "ERROR", timeout) : readUntil("OK", "ERROR", timeout);
  Serial.println(">> " + cmd);
  Serial.println(r);
  scanSMS(r);
  return r;
}

int regStat(const String& r) {
  int p = r.indexOf(':');
  int c = r.indexOf(',', p);
  if (p < 0 || c < 0) return -1;
  return r.substring(c + 1).toInt();
}

int actionCode(const String& r) {
  int p = r.indexOf("+HTTPACTION:");
  if (p < 0) return -1;
  int c = r.indexOf(',', p);
  if (c < 0) return -1;
  return r.substring(c + 1).toInt();
}

bool waitRegistered(uint32_t timeout) {
  uint32_t t = millis();
  while (millis() - t < timeout) {
    int a = regStat(sendAT("AT+CEREG?"));
    int b = regStat(sendAT("AT+CREG?"));
    if (a == 1 || a == 5 || b == 1 || b == 5) return true;
    delay(3000);
  }
  return false;
}

bool ensureData() {
  String r = sendAT("AT+CGPADDR=1");
  if (r.indexOf("+CGPADDR: 1,") >= 0 && r.indexOf("0.0.0.0") < 0) return true;
  sendAT(String("AT+CGDCONT=1,\"IP\",\"") + APN + "\"");
  sendAT("AT+CGACT=1,1", 15000);
  r = sendAT("AT+CGPADDR=1");
  return r.indexOf("+CGPADDR: 1,") >= 0 && r.indexOf("0.0.0.0") < 0;
}

void initModem() {
  for (int i = 0; i < 10 && sendAT("AT", 1000).indexOf("OK") < 0; i++) delay(1000);
  sendAT("ATE0");
  sendAT("AT+CMGF=1");
  sendAT("AT+CSCS=\"GSM\"");
  sendAT("AT+CNMI=1,2,0,0,0");
  waitRegistered(120000);
  ensureData();
}

bool postFix(double lat, double lon, double alt, double speed, int sats) {
  if (!ensureData()) {
    Serial.println("No data session");
    return false;
  }
  String json = "{\"key\":\"" + String(API_KEY) + "\"" +
                ",\"latitude\":" + String(lat, 6) +
                ",\"longitude\":" + String(lon, 6) +
                ",\"altitude\":" + String(alt, 1) +
                ",\"speed\":" + String(speed, 1) +
                ",\"satellites\":" + String(sats) + "}";

  sendAT("AT+HTTPTERM");
  if (sendAT("AT+HTTPINIT").indexOf("OK") < 0) return false;
  sendAT(String("AT+HTTPPARA=\"URL\",\"http://") + HOST + "/gps\"");
  sendAT("AT+HTTPPARA=\"CONTENT\",\"application/json\"");

  bool ok = false;
  String r = sendAT("AT+HTTPDATA=" + String(json.length()) + ",10000", 5000, "DOWNLOAD");
  if (r.indexOf("DOWNLOAD") >= 0) {
    modem.print(json);
    readUntil("OK", "ERROR", 5000);
    r = sendAT("AT+HTTPACTION=1", 40000, "+HTTPACTION:");
    ok = (actionCode(r) == 200);
  }
  sendAT("AT+HTTPTERM");
  return ok;
}

void setup() {
  Serial.begin(115200);
  gnssSerial.setRxBufferSize(2048);
  gnssSerial.begin(9600, SERIAL_8N1, GNSS_RX, GNSS_TX);
  modem.begin(115200, SERIAL_8N1, MODEM_RX, MODEM_TX);
  delay(3000);
  initModem();
  nextSend = millis();
  Serial.println("Tracker ready");
}

void loop() {
  feedGnss();

  while (modem.available()) {
    idleBuf += (char)modem.read();
    lastRx = millis();
  }
  if (idleBuf.length() && millis() - lastRx > 400) {
    scanSMS(idleBuf);
    idleBuf = "";
  }

  if ((int32_t)(millis() - nextSend) < 0) return;

  if (!(gps.location.isValid() && gps.location.age() < FIX_MAX_AGE_MS)) {
    Serial.println("Waiting for GNSS fix");
    nextSend = millis() + 10000;
    return;
  }

  Serial.printf("Fix: %.6f, %.6f, sats=%d\n", gps.location.lat(), gps.location.lng(),
                (int)gps.satellites.value());

  bool ok = postFix(gps.location.lat(), gps.location.lng(), gps.altitude.meters(),
                    gps.speed.kmph(), (int)gps.satellites.value());

  if (ok) {
    Serial.println("Sent OK");
    failCount = 0;
    nextSend = millis() + INTERVAL_MS;
  } else {
    failCount++;
    Serial.printf("Send failed (%d)\n", failCount);
    nextSend = millis() + 30000;
    if (failCount >= 3) {
      sendAT("AT+CFUN=1,1", 5000);
      delay(15000);
      initModem();
      failCount = 0;
    }
  }
}
