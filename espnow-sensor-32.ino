#define SKETCH_NAME     "ESP-Now Sensor 32 - v1.8 - ESP32"
#define SKETCH_VERSION  "30-06-2022"
#define SKETCH_ABOUT    "Sensor ESP-NOW / MQTT - jUANhIDALGO"


// ------------------------------------------------------------------------------------------
// CONFIGURACION USUARIO
// ------------------------------------------------------------------------------------------

constexpr char WIFI_SSID[] = "PR-NY";   // SSID usado en modulo gateway - no es necesaria la password
// mac de Gateway
uint8_t Gateway_Mac[] = {0x02, 0x10, 0x11, 0x12, 0x13, 0x14};  // MAC gateway 1

// uint8_t Gateway_Mac[] = {0x02, 0x10, 0x11, 0x12, 0x13, 0x10};  // MAC gateway 2
// uint8_t Gateway_Mac[] = {0x02, 0x10, 0x11, 0x12, 0x13, 0x11};  // MAC gateway 3

// SENSOR
const int sensorPin = 16;  // PIN en placa ESP32 al que esta conectado el sensor. Pines D16(RX2) y GND van conectados al sensor/switch

#define UNIT  1       // ID de sensor. Puede ser del 1 al 20. Solo es para diferenciar en el debug, se pueden dejar todos iguales en produccion.

#define DEBUG_LOG         // Habilitar para generar logs. Comentar (//) para poner en produccion y ganar tiempo
#define SLEEP_SECS   900    // [sec] Segundos entre cada lectura del sensor. En la practica, hay un calculo random de segundos aproximados para que los sensores no choquen ente ellos

// ------------------------------------------------------------------------------------------
// FIN CONFIGURACION USUARIO
// No es necesario cambiar nada de aqui en adelante
// ------------------------------------------------------------------------------------------








// ------------------------------------------------------------------------------------------
// ESP CONFIGS
// ------------------------------------------------------------------------------------------
      
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>

Preferences preferences;

// ------------------------------------------------------------------------------------------
// ESP-NOW SYSTEM CONFIGS
// ------------------------------------------------------------------------------------------

typedef struct sensor_data_t {    // Estructura para armar el paquete enviado por ESPNOW hacia el gateway
  int           unit;             // 
  int           counter;
  float         temp;             // 
  float         humidity;         // 
  float         baro_pressure;    // 
  int           sensor;           // 
  float         Vbat;             // 
  char          ID[24];           // 
  char          MAC[24];
  int           wakeTimeMS;       // 
  unsigned long updated;          // 
} sensor_data_t;


// -----------------------------------------------------------------------------------------
// ESP SENSOR CONFIGS
// -----------------------------------------------------------------------------------------

#define MAX_WAKETIME_MS   1000      // [ms]  Timeout forzado en caso de que no se envie el dato


// -----------------------------------------------------------------------------------------
// GLOBALS
// -----------------------------------------------------------------------------------------
sensor_data_t sensorData;
volatile boolean messageSent;     // flag para señalizar cuando es factible poner el ESP a dormir
int sensorState = 0;


// -----------------------------------------------------------------------------------------
// Funcion para averiguar canal del SSID usado por Gateway

int32_t getWiFiChannel(const char *ssid) {

    if (int32_t n = WiFi.scanNetworks()) {
        for (uint8_t i=0; i<n; i++) {
            if (!strcmp(ssid, WiFi.SSID(i).c_str())) {
                return WiFi.channel(i);
            }
        }
    }

    return 0;
}
// Fin Funcion para averiguar canal del SSID usado por Gateway


// -----------------------------------------------------------------------------------------
void gotoSleep()
// -----------------------------------------------------------------------------------------
{
  int sleepSecs;
  sleepSecs = SLEEP_SECS + ((uint8_t)esp_random()/16);      // agregar tiempo random para evitar colisiones entre los sensores
  #ifdef DEBUG_LOG    
    Serial.printf("\ndespierto por %i ms, me voy a dormir por %i segundos...\n", millis(), sleepSecs); 
  #endif
  preferences.end();
  esp_sleep_enable_timer_wakeup(sleepSecs * 1000000);
  esp_deep_sleep_start(); 

  // Nunca deberia llegar a retorno aca - deberia estar ZZZ
}



// -----------------------------------------------------------------------------------------
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
// -----------------------------------------------------------------------------------------
// callback cuando dato es enviado via ESP-NOW
  Serial.print("\r\nStatus de envio de ultimo paquete:\t");
  if (status == ESP_NOW_SEND_SUCCESS)
  {
    Serial.println("Exito!");
    messageSent = true;         // flag enviado - podemos desactivar ESP hasta proxima lectura
  }
  else
  {
    Serial.println("Fallo! Actualizando canal WiFi");
    preferences.putUInt("wifiok",0);
    }
}


// -----------------------------------------------------------------------------------------
void setup()
// -----------------------------------------------------------------------------------------
{

  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  preferences.begin("sensor32", false);  
  
  while (!Serial) {};
  #ifdef DEBUG_LOG  
  // Print sketch intro ---------------------------
  Serial.println();
  Serial.println("===========================================");
  Serial.println(SKETCH_NAME);
  Serial.println(SKETCH_VERSION);
  Serial.println(SKETCH_ABOUT);
  Serial.println("===========================================");
  Serial.println("\n\nStart");
  #endif
  // define pin de sensor como INPUT
  pinMode(sensorPin, INPUT_PULLUP);

  // Deshabilita wifi hasta que sea necesario
  WiFi.persistent( false );       
  
  sensorData.Vbat = 3000; // Vbat no funcional en placa ESP32, todavia
  sensorData.sensor = 0;
  sensorData.unit = UNIT;
  sensorData.temp = 0;
  sensorData.humidity = 0;

// leer status de sensor
  int sensorState = digitalRead(sensorPin);
  // revisa si el switch esta activado
  if (sensorState == 1) {
    // boton levantado (PULLUP - 3v desde la placa - circuito abierto)
         sensorData.sensor = 0;
  } else {
    // boton apretado (circuito cerrado)
         sensorData.sensor = 1;
  }

  // Configura link ESP-Now ---------------------------
  WiFi.mode(WIFI_STA);          
  WiFi.disconnect();
  unsigned int counter = preferences.getUInt("counter", 0);  // despues de que el contador llegue a 10, forzar deteccion de canal
  unsigned int channel = preferences.getUInt("channel", 0);  // si no existe la variable, la define en 0
  unsigned int wifiok = preferences.getUInt("wifiok", 0);  // si no existe la variable, la define en 0
    sensorData.counter = counter;
    
  if ((channel < 1) || (channel > 12) || (wifiok == 0)) //valor canal fuera de rango o no inicializado
    {
    channel = getWiFiChannel(WIFI_SSID);
    counter = 0;
    preferences.putUInt("channel", channel);
    preferences.putUInt("counter", counter);
    preferences.putUInt("wifiok",1);
    Serial.println("Canal WiFi guardado en flash");
    Serial.println("Contador inicializado en flash");
    }
  if (counter > 9) //valor counter fuera de rango o no inicializado
    {
    counter = 0;
    preferences.putUInt("counter", counter);
    Serial.println("Contador inicializado en flash");
    }

    
//  WiFi.printDiag(Serial);
  counter++; preferences.putUInt("counter", counter); // guarda contador
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  
  #ifdef DEBUG_LOG
  Serial.printf("Mi MAC de HW: %s", WiFi.macAddress().c_str());
  Serial.println("");
  Serial.printf("Enviando a Gateway MAC: %02x:%02x:%02x:%02x:%02x:%02x", Gateway_Mac[0], Gateway_Mac[1], Gateway_Mac[2], Gateway_Mac[3], Gateway_Mac[4], Gateway_Mac[5]);
  Serial.printf(", en el canal: %i", channel);
  Serial.printf(", con el SSID: %s\n", WIFI_SSID);
  Serial.printf("Contador: %i\n", sensorData.counter);
  #endif

  snprintf(sensorData.MAC, sizeof(sensorData.MAC), "%s",WiFi.macAddress().c_str());
  strcpy(sensorData.ID,sensorData.MAC);
  
  // Inicializando ESP-now ----------------------------
  if (esp_now_init() != 0) {
    #ifdef DEBUG_LOG
    Serial.println("*** Inicializacion de ESP_Now fallo. A dormir!");
    #endif
    delay(100);
    gotoSleep();
  }

  esp_now_peer_info_t gateway ={};
  memcpy(gateway.peer_addr, Gateway_Mac, 6);
  gateway.channel = channel;
  gateway.encrypt = false;
  esp_now_add_peer(&gateway);  
  esp_now_register_send_cb(OnDataSent);
  messageSent = false;

  // Send message -----------------------------------
  #ifdef DEBUG_LOG
  Serial.println("Datos del mensaje: ID: " + \
                  String(sensorData.ID) + ", Unit:" + \
                  String(sensorData.unit) + ", MAC:" + \
                  String(sensorData.MAC) + ", Temp:" + \
                  String(sensorData.temp) + "C, Hum: " + \
                  String(sensorData.humidity) + "%, Button: " + \
                  String(sensorData.sensor) + ", Vbat:" + \
                  String(sensorData.Vbat) + ", Contador:" + \
                  String(sensorData.counter) \
                );
  #endif
  uint8_t sendBuf[sizeof(sensorData)];          // crear un buffer para el envio de los datos
  sensorData.wakeTimeMS = millis();             // tiempo "despierto" hasta ahora
  memcpy(sendBuf, &sensorData, sizeof(sensorData));

  // envio mensaje via ESP_NOW
  const uint8_t *peer_addr = gateway.peer_addr;
  esp_err_t result=esp_now_send(peer_addr, (uint8_t *) &sensorData, sizeof(sensorData)); 
  
  #ifdef DEBUG_LOG
  Serial.print("Tiempo despierto: "); Serial.print(sensorData.wakeTimeMS); Serial.println(" ms");
  Serial.print("Resultado del envio: "); 
  if (result == 0)
  {
    Serial.println("Exito!");
  }
  else
  {
    Serial.print("Error "); Serial.println(result);
  }
  #endif
} // end Setup()

// -----------------------------------------------------------------------------------------
void loop()
// -----------------------------------------------------------------------------------------
{
  // Espero hasta que el mensaje se envie, o hasta el timeout, y de ahi a dormir de nuevo
  if (messageSent || (millis() > MAX_WAKETIME_MS)) {
    gotoSleep();
  }
}
// end Loop principal
