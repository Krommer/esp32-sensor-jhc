#define SKETCH_NAME    "GATEWAY MQTT 32 v1.6"
#define SKETCH_VERSION  "06-06-2022"
#define SKETCH_ABOUT   "Gateway ESP-NOW / MQTT - JuanHidalgo"


// ------------------------------------------------------------------------------------------
// CONFIGURACION USUARIO
// ------------------------------------------------------------------------------------------

// Credenciales router WiFi
#define SOFTAP_SSID       "PR-NY"
#define SOFTAP_PASS       "prnymaclean@@"
#define UNITS             20          // Numero de sensores conectados a este gateway

// Configuracion ESP-NOW

// MAC virtual del gateway. Los sensores que tengan este gateway, seran escuchados aca
uint8_t GatewayMac[] =      {0x02, 0x10, 0x11, 0x12, 0x13, 0x14}; // gateway 1
// uint8_t GatewayMac[] =      {0x02, 0x10, 0x11, 0x12, 0x13, 0x10};  // gateway 2
// uint8_t GatewayMac[] =      {0x02, 0x10, 0x11, 0x12, 0x13, 0x11}; // gateway 3

// MQTT
// MQTT Broker
const char *mqtt_broker = "mcl.anw.cl";
const char *pubtopic = "esp/sensors/";
const char *subtopic = "esp/command/";
const char *outtopic = "esp/connect/";
const char *mqtt_username = "bridge1";
const char *mqtt_password = "D3DbMkT6Yn";
const int mqtt_port = 1883;

// ------------------------------------------------------------------------------------------
// FIN CONFIGURACION USUARIO
// No es necesario cambiar nada de aqui en adelante
// ------------------------------------------------------------------------------------------



// Wifi and ESP-Now implementations for ESP32
#include <esp_now.h>
#include <esp_wifi.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebServer.h>

#ifndef LED_BUILTIN 
#define LED_BUILTIN  2             // Set this to the built-in LED number of your ESP32 board
#endif


// NTP
#include <ezTime.h>


// MQTT LIB
#include <PubSubClient.h>

PubSubClient client;

// WiFi
WiFiMulti wifiMulti;

WiFiClient wifiClient;





// ------------------------------------------------------------------------------------------
// ESP-NOW SYSTEM CONFIGS
// ------------------------------------------------------------------------------------------




// formato mensaje ESP-Now
typedef struct sensor_data_t {    // Estructura para armar el paquete enviado por ESPNOW hacia el gateway
  int           unit;             // 
  int           counter;
  float         temp;             // 
  float         humidity;         // 
  float         baro_pressure;    // 
  int           sensor;           // 
  float         Vbat;             // 
  char          ID[24];           // 
  char          MAC[24];          //
  int           wakeTimeMS;       // 
  unsigned long updated;          //
} sensor_data_t;



// ------------------------------------------------------------------------------------------
// GLOBALS
// ------------------------------------------------------------------------------------------

sensor_data_t bufSensorData;          // buffer para los datos entrantes
sensor_data_t sensorData[UNITS+1];    // buffer para todos los datos de sensores

// ------------------------------------------------------------------------------------
// WEB server
// ------------------------------------------------------------------------------------
WebServer server(80);

// FUNCIONES

void callback(char *topic, byte *payload, unsigned int length) {
    Serial.print("Llego mensaje MQTT en topico: ");
    Serial.println(topic);
    Serial.print("Mensaje:");
    for (int i = 0; i < length; i++) {
        Serial.print((char) payload[i]);
    }
    Serial.println();
    Serial.println("-----------------------");
}

void handleRoot() {
  digitalWrite (LED_BUILTIN, HIGH);                    // Led ON
  String msg;
  msg = "ESP-Now Gateway \n";
  for (int i=1; i<=UNITS; i++) {
    String str2 = (i<10)?("0"+String(i)):(String(i)); 
    msg += String(
    "  Unidad: "  + str2+
    "  MAC: "     + String(sensorData[i].MAC)+
    "  Sensor: "  + String(sensorData[i].sensor)+
    "  Waketime: "+ String(sensorData[i].wakeTimeMS)+
    "  Updated: " + String(sensorData[i].updated)+
    "  Bat: "     + String(sensorData[i].Vbat)+
    "  Contador: "+ String(sensorData[i].counter)+
    "\n");
  }
  server.send(200, "text/plain", msg );
  Serial.println ("Acceso web server:" + msg);
  digitalWrite (LED_BUILTIN, LOW);                     // Led OFF}
}

void handleNotFound() {
  String message = "Pagina no encontrada\n\n";
  message += "URI: ";
  message += server.uri();
  message += "\nMethod: ";
  message += (server.method() == HTTP_GET) ? "GET" : "POST";
  message += "\nArguments: ";
  message += server.args();
  message += "\n";
  for (uint8_t i = 0; i < server.args(); i++) {
    message += " " + server.argName(i) + ": " + server.arg(i) + "\n";
  }
  server.send(404, "text/plain", message);
}

void reconnectmqtt() {
  String mac_id = String(WiFi.macAddress());
  char outtopic_full[100];

  strcpy(outtopic_full,outtopic);
  strcat(outtopic_full,mac_id.c_str());

  String updated = String(UTC.now());

  char localip[16];
  sprintf(localip, "%u.%u.%u.%u", WiFi.localIP()[0], WiFi.localIP()[1], WiFi.localIP()[2], WiFi.localIP()[3]);

  /*
  char pubmsg[200] = "{ \"Conectado\": ";
  strcat(pubmsg,updated.c_str());
  strcat(pubmsg,", \"IP\":\"");
  strcat(pubmsg,localip);
  strcat(pubmsg,"\" }");
  */
  char pubmsg[200] = "{ \"DirIP\":\"";
  strcat(pubmsg,localip);
  strcat(pubmsg,"\"}");
  
  // loop hasta que reconectemos con el servidor MQTT
  while (!client.connected()) {
    Serial.printf("El gateway %s se esta conectando al broker MQTT\n", mac_id.c_str());
    if (client.connect(mac_id.c_str(), mqtt_username, mqtt_password, NULL , 1, true, NULL)) {
        client.publish(outtopic_full,pubmsg);
        Serial.printf("Gateway %s conectado al broker MQTT!\n", mac_id.c_str());
        Serial.printf("Mensaje MQTT: %s\n",pubmsg);
    } else {
        Serial.print("Fallo de conexion. Status: ");
        Serial.print(client.state());
        delay(2000);
    }
  } // end while

} // end reconnectmqtt()



// ------------------------------------------------------------------------------------
void setup()
// ------------------------------------------------------------------------------------
{
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite (LED_BUILTIN, HIGH);              // Led ON

  // Init Serial
  Serial.begin(115200);
  while (!Serial) {};
  delay(100);                                  
  Serial.println("\n\n");
  
  // Print sketch intro ---------------------------
  Serial.println();
  Serial.println("===========================================");
  Serial.println(SKETCH_NAME);
  Serial.println(SKETCH_VERSION);
  Serial.println(SKETCH_ABOUT);
  Serial.println("===========================================");

  
  WiFi.mode(WIFI_MODE_APSTA);
  esp_wifi_set_mac(WIFI_IF_AP, &GatewayMac[0]);
  
  // Connect to WiFi ------------------------------
  Serial.print("Conectando a red WiFi ");

  wifiMulti.addAP(SOFTAP_SSID, SOFTAP_PASS);  
  while (wifiMulti.run() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  // Come here - we are connected
  Serial.println(" Listo");
 
  // Print WiFi data
  Serial.println("Configurando estacion AP_STA.");
  Serial.print  ("SSID: "); Serial.println(WiFi.SSID());
  Serial.print  ("Canal: "); Serial.println(WiFi.channel());
  Serial.print  ("Direccion IP: "); Serial.println(WiFi.localIP());
  delay(1000);


  // Inicializando ESP-Now ---------------------------

  // Configurando gateway 
  int channel = WiFi.channel();
  if (WiFi.softAP(SOFTAP_SSID, SOFTAP_PASS, channel, 1)) {
    Serial.println("Configuracion de AP ESP-NOW exitosa. AP SSID: " + String(SOFTAP_SSID));
  } else {
    Serial.println("Fallo configuracion de AP.");
  }
  
  // Print MAC addresses
  Serial.print("AP -Gateway ESPNOW- MAC: "); Serial.println(WiFi.softAPmacAddress());
  Serial.print("STA MAC: "); Serial.println(WiFi.macAddress());

  // Init ESP-Now 
  #define ESPNOW_SUCCESS ESP_OK

  if (esp_now_init() == ESPNOW_SUCCESS) {
    Serial.println("ESP - Inicializacion exitosa");
  } else {
    Serial.println("ESP - Fallo en la inicializacion");
    ESP.restart();                                // just restart
  }
  
  // ESP-Now is now initialized. Register a callback fcn for when data is received
  esp_now_register_recv_cb(OnDataRecv);

// sincronizar hora
  Serial.println("Sincronizando hora...");
  setServer("ntp.shoa.cl");
  waitForSync();
  setInterval(43200); //sincroniza cada medio dia la hora
  Serial.println();
  Serial.println("UTC: " + UTC.dateTime());

  // define funciones de webserver
  server.on("/", handleRoot);
  server.onNotFound(handleNotFound);

  // inicia web server
  server.begin();
  Serial.print("WEB server iniciado en SSID: "); Serial.print (WiFi.SSID()); Serial.print (" con direccion IP: "); Serial.println(WiFi.localIP());

  // conectar a server MQTT
  client.setClient(wifiClient);
  client.setServer(mqtt_broker, mqtt_port);
  client.setKeepAlive( 90 );
  client.setCallback(callback);
  reconnectmqtt();
  // conectados a MQTT

  // subscribe al topic de control ("subtopic"). Publica en topic de publicacion ("pubtopic")
  client.subscribe(subtopic);
  digitalWrite (LED_BUILTIN, LOW);               // Led OFF
}


// funcion que recibe datos de ESP-NOW
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *data, int data_len)
{
  digitalWrite (LED_BUILTIN, HIGH);                // Led ON
  String bridgeid;
  String time_stamp;
  char macStr[24];
  char pubString[255];
  snprintf(macStr, sizeof(macStr), " %02x:%02x:%02x:%02x:%02x:%02x",mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
  Serial.print("\nDatos recibidos desde: "); Serial.println(macStr);
  memcpy(&bufSensorData, data, sizeof(bufSensorData));

  bridgeid = String(WiFi.macAddress());
  time_stamp = String(UTC.dateTime("d-M-y H:i:s.v T"));
  bufSensorData.updated = UTC.now();

  // Print data
  Serial.print ("ID: ");
  Serial.println (bufSensorData.ID);
  Serial.print ("Unit: ");
  Serial.print (bufSensorData.unit);
  Serial.print ("   MAC: ");
  Serial.println (bufSensorData.MAC);
  Serial.print ("Temp: ");
  Serial.print (bufSensorData.temp);
  Serial.print ("   Humidity: ");
  Serial.print (bufSensorData.humidity);
  Serial.print ("   Baro: ");
  Serial.println (bufSensorData.baro_pressure);
  Serial.print ("Status Sensor: ");
  Serial.print (bufSensorData.sensor);   
  Serial.print ("   Vbat: ");
  Serial.print (bufSensorData.Vbat);
  Serial.print ("   Wake: ");
  Serial.println (bufSensorData.wakeTimeMS);
  Serial.print ("Updated: ");
  Serial.println (bufSensorData.updated);
  Serial.print ("Contador: ");
  Serial.println (bufSensorData.counter);

  // Store data
  int i = bufSensorData.unit;
  if ( (i >= 1) && (i <= UNITS) ) {
    memcpy(&sensorData[i], data, sizeof(bufSensorData));
  };


  // publica datos en MQTT topic ("pubtopic")

  snprintf(pubString, sizeof(pubString), 
  "{ \"switch1\":%d, \"waketime\":%d, \"volt\":%.2f, \"updated\":%d, \"counter\":%d }",
  bufSensorData.sensor,bufSensorData.wakeTimeMS,bufSensorData.Vbat,bufSensorData.updated,bufSensorData.counter);

  char pubtopic_full[250];
  strcpy(pubtopic_full,pubtopic);
  strcat(pubtopic_full,bridgeid.c_str());
  strcat(pubtopic_full,"/");
  strcat(pubtopic_full,bufSensorData.MAC);

  if (client.publish(pubtopic_full, pubString))
  {
    Serial.print("MQTT:");
    Serial.println(pubString);
  }
  digitalWrite (LED_BUILTIN, LOW);                 // Led OFF}
}



// ------------------------------------------------------------------------------------
void loop()
// ------------------------------------------------------------------------------------
{
  server.handleClient();
  events();
    if (!client.connected()) {
    reconnectmqtt();
  }
  client.loop();
}
// Fin loop main
