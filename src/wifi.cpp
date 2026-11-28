#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "setup.h"
#include "wifi_web.h"
#include "mqtt.h"

ESP8266WebServer server(80);

// ---------------------------------------------------------------------------
// WiFi
// ---------------------------------------------------------------------------
void setup_wifi(){
  delay(10);
  if(config.useStatic){
    WiFi.config(IPAddress(config.ip), IPAddress(config.gateway),
                IPAddress(config.subnet), IPAddress(config.dns));
  }
  WiFi.begin(config.wifiSsid, config.wifiPass);
  WiFi.setOutputPower(20.5);
  while (WiFi.status() != WL_CONNECTED){
    handleSerial();              // keep the console usable while waiting
    delay(500);
  }
}

// ---------------------------------------------------------------------------
// Web UI
// ---------------------------------------------------------------------------
String htmlEscape(const String& in){
  String out;
  out.reserve(in.length() + 8);
  for(size_t i = 0; i < in.length(); i++){
    char c = in[i];
    switch(c){
      case '&':  out += F("&amp;");  break;
      case '<':  out += F("&lt;");   break;
      case '>':  out += F("&gt;");   break;
      case '"':  out += F("&quot;"); break;
      case '\'': out += F("&#39;");  break;
      default:   out += c;
    }
  }
  return out;
}


bool checkAuth(){
  if(!server.authenticate(config.webUser, config.webPass)){
    server.requestAuthentication(BASIC_AUTH, "HA NFC Reader");
    return false;
  }
  return true;
}

const char PAGE_HEAD[] PROGMEM = R"rawliteral(<!DOCTYPE html><html><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>HA NFC Reader</title><style>
body{font-family:sans-serif;max-width:480px;margin:0 auto;padding:16px;background:#777777;color:#222}
h1{font-size:1.4em}fieldset{background:#fff;border:1px solid #ccc;border-radius:6px;margin-bottom:16px}
legend{font-weight:bold;float:left;width:100%;padding:0;margin:6px 0 4px}legend+*{clear:both}label{display:block;margin-top:10px;font-size:.9em}
input[type=text],input[type=password]{width:100%;box-sizing:border-box;padding:6px;margin-top:2px}
.hint{font-size:.8em;color:#666}.err{background:#fdd;border:1px solid #c00;padding:8px;border-radius:6px}
.ok{background:#dfd;border:1px solid #0a0;padding:8px;border-radius:6px}
button{padding:10px 20px;font-size:1em}table{font-size:.9em}td{padding:2px 8px 2px 0}
#log{max-height:300px;overflow:auto;background:#111;color:#0f0;padding:8px;font-size:.75em;white-space:pre-wrap;word-break:break-all;margin:6px 0}
</style></head><body><h1>HA NFC Reader</h1>
)rawliteral";

void sendPage(const String& body){
  String page = FPSTR(PAGE_HEAD);
  page += body;
  page += F("</body></html>");
  server.send(200, "text/html", page);
}

String textField(const char* label, const char* name, const String& value, const char* hint = nullptr){
  String s = F("<label>");
  s += label;
  s += F("<input type=\"text\" name=\"");
  s += name;
  s += F("\" value=\"");
  s += htmlEscape(value);
  s += F("\"></label>");
  if(hint){ s += F("<div class=\"hint\">"); s += hint; s += F("</div>"); }
  return s;
}

String passField(const char* label, const char* name, const char* hint){
  String s = F("<label>");
  s += label;
  s += F("<input type=\"password\" name=\"");
  s += name;
  s += F("\" autocomplete=\"new-password\"></label><div class=\"hint\">");
  s += hint;
  s += F("</div>");
  return s;
}

void handleRoot(){
  if(!checkAuth()) return;

  String b;
  b.reserve(3000);

  b += F("<fieldset><legend>Status</legend><table>");
  b += F("<tr><td>IP address</td><td>");
  b += WiFi.localIP().toString();
  b += F("</td></tr><tr><td>MQTT</td><td>");
  b += client.connected() ? F("Connected") : F("Disconnected");
  b += F("</td></tr><tr><td>Signal</td><td>");
  b += String(WiFi.RSSI()) + " dBm";
  b += F("</td></tr><tr><td>Uptime</td><td>");
  b += String(millis() / 1000);
  b += F(" s</td></tr></table></fieldset>");

  b += F("<fieldset><legend>Status log</legend><pre id=\"log\">Loading...</pre>"
         "<div class=\"hint\">MQTT messages sent (TX) and received (RX). Updates every 2 seconds; cleared on reboot.</div></fieldset>"
         "<script>function u(){fetch('/log').then(function(r){return r.text()}).then(function(t){"
         "var p=document.getElementById('log');var end=p.scrollTop+p.clientHeight>=p.scrollHeight-5;"
         "p.textContent=t||'(no MQTT messages yet)';if(end)p.scrollTop=p.scrollHeight;}).catch(function(){})}"
         "u();setInterval(u,2000);</script>");

  b += F("<form method=\"POST\" action=\"/save\">");

  b += F("<fieldset><legend>WiFi</legend>");
  b += textField("SSID", "ssid", config.wifiSsid);
  b += passField("Password", "wifipass", "Leave blank to keep the current password.");
  b += F("</fieldset>");

  b += F("<fieldset><legend>IP address</legend>");
  b += F("<label><input type=\"radio\" name=\"ipmode\" value=\"dhcp\"");
  if(!config.useStatic) b += F(" checked");
  b += F("> DHCP (automatic)</label>");
  b += F("<label><input type=\"radio\" name=\"ipmode\" value=\"static\"");
  if(config.useStatic) b += F(" checked");
  b += F("> Static</label>");
  b += textField("IP address", "ip", ipToString(config.ip));
  b += textField("Gateway", "gw", ipToString(config.gateway));
  b += textField("Subnet mask", "mask", ipToString(config.subnet));
  b += textField("DNS server", "dns", ipToString(config.dns), "Static fields are ignored when DHCP is selected.");
  b += F("</fieldset>");

  b += F("<fieldset><legend>MQTT</legend>");
  b += textField("Server", "mqttserver", config.mqttServer, "Hostname or IP address of the broker.");
  b += textField("Port", "mqttport", String(config.mqttPort));
  b += textField("Username", "mqttuser", config.mqttUser);
  b += passField("Password", "mqttpass", "Leave blank to keep the current password.");
  b += textField("TX topic", "mqtttx", config.mqttTopicTx, "Card IDs and status messages are published here.");
  b += textField("RX topic", "mqttrx", config.mqttTopicRx, "Alarm commands are received here.");
  b += F("</fieldset>");

  b += F("<fieldset><legend>Web UI login</legend>");
  b += textField("Username", "webuser", config.webUser);
  b += passField("New password", "webpass", "Leave blank to keep the current password.");
  b += passField("Confirm new password", "webpass2", "");
  b += F("</fieldset>");

  b += F("<button type=\"submit\">Save &amp; Reboot</button></form>");

  sendPage(b);
}

bool parseIpArg(const char* name, uint8_t* out){
  IPAddress ip;
  if(!ip.fromString(server.arg(name))) return false;
  for(int i = 0; i < 4; i++) out[i] = ip[i];
  return true;
}

void handleSave(){
  if(!checkAuth()) return;

  DeviceConfig next = config;
  String errors;

  // WiFi
  String ssid = server.arg("ssid");
  ssid.trim();
  if(ssid.length() == 0 || ssid.length() > 32){
    errors += F("<li>SSID must be 1-32 characters.</li>");
  }
  else{
    copyStr(next.wifiSsid, ssid.c_str(), sizeof(next.wifiSsid));
  }

  String wifiPass = server.arg("wifipass");
  if(wifiPass.length() > 0){
    if(wifiPass.length() < 8 || wifiPass.length() > 63){
      errors += F("<li>WiFi password must be 8-63 characters.</li>");
    }
    else{
      copyStr(next.wifiPass, wifiPass.c_str(), sizeof(next.wifiPass));
    }
  }

  // IP
  next.useStatic = server.arg("ipmode") == "static" ? 1 : 0;
  if(next.useStatic){
    if(!parseIpArg("ip", next.ip))        errors += F("<li>Invalid IP address.</li>");
    if(!parseIpArg("gw", next.gateway))   errors += F("<li>Invalid gateway.</li>");
    if(!parseIpArg("mask", next.subnet))  errors += F("<li>Invalid subnet mask.</li>");
    if(!parseIpArg("dns", next.dns))      errors += F("<li>Invalid DNS server.</li>");
  }

  // MQTT
  String mqttServer = server.arg("mqttserver");
  mqttServer.trim();
  if(mqttServer.length() == 0 || mqttServer.length() > 64){
    errors += F("<li>MQTT server must be 1-64 characters.</li>");
  }
  else{
    copyStr(next.mqttServer, mqttServer.c_str(), sizeof(next.mqttServer));
  }

  String mqttPortStr = server.arg("mqttport");
  mqttPortStr.trim();
  long mqttPort = mqttPortStr.toInt();
  if(mqttPortStr != String(mqttPort) || mqttPort < 1 || mqttPort > 65535){
    errors += F("<li>MQTT port must be a number from 1 to 65535.</li>");
  }
  else{
    next.mqttPort = (uint16_t)mqttPort;
  }

  String mqttUser = server.arg("mqttuser");
  mqttUser.trim();
  if(mqttUser.length() > 64){
    errors += F("<li>MQTT username must be at most 64 characters.</li>");
  }
  else{
    copyStr(next.mqttUser, mqttUser.c_str(), sizeof(next.mqttUser));
  }

  String mqttPass = server.arg("mqttpass");
  if(mqttPass.length() > 0){
    if(mqttPass.length() > 64){
      errors += F("<li>MQTT password must be at most 64 characters.</li>");
    }
    else{
      copyStr(next.mqttPass, mqttPass.c_str(), sizeof(next.mqttPass));
    }
  }

  String mqttTx = server.arg("mqtttx");
  mqttTx.trim();
  if(mqttTx.length() == 0 || mqttTx.length() > 128){
    errors += F("<li>TX topic must be 1-128 characters.</li>");
  }
  else{
    copyStr(next.mqttTopicTx, mqttTx.c_str(), sizeof(next.mqttTopicTx));
  }

  String mqttRx = server.arg("mqttrx");
  mqttRx.trim();
  if(mqttRx.length() == 0 || mqttRx.length() > 128){
    errors += F("<li>RX topic must be 1-128 characters.</li>");
  }
  else{
    copyStr(next.mqttTopicRx, mqttRx.c_str(), sizeof(next.mqttTopicRx));
  }

  // Web login
  String webUser = server.arg("webuser");
  webUser.trim();
  if(webUser.length() == 0 || webUser.length() > 32){
    errors += F("<li>Username must be 1-32 characters.</li>");
  }
  else{
    copyStr(next.webUser, webUser.c_str(), sizeof(next.webUser));
  }

  String webPass = server.arg("webpass");
  if(webPass.length() > 0){
    if(webPass != server.arg("webpass2")){
      errors += F("<li>Web UI passwords do not match.</li>");
    }
    else if(webPass.length() < 4 || webPass.length() > 64){
      errors += F("<li>Web UI password must be 4-64 characters.</li>");
    }
    else{
      copyStr(next.webPass, webPass.c_str(), sizeof(next.webPass));
    }
  }

  if(errors.length()){
    sendPage(String(F("<div class=\"err\"><b>Settings not saved:</b><ul>")) + errors +
             F("</ul></div><p><a href=\"/\">Back</a></p>"));
    return;
  }

  config = next;
  saveConfig();

  String b = F("<div class=\"ok\">Settings saved. The device is rebooting...</div><p>");
  if(config.useStatic){
    b += F("Reconnect at <a href=\"http://");
    b += ipToString(config.ip);
    b += F("/\">http://");
    b += ipToString(config.ip);
    b += F("/</a>");
  }
  else{
    b += F("The device will get a new address from DHCP. Check your router for it.");
  }
  b += F("</p>");
  sendPage(b);

  restartAt = millis() + 1500;   // give the response time to reach the browser
}

void handleLog(){
  if(!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", mqttLogText());
}

void setup_webserver(){
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/log", HTTP_GET, handleLog);
  server.begin();
}
