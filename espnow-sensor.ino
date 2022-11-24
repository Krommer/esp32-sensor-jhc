#define SKETCH_NAME     "ESP-Now Sensor - v1.8 - ESP8266"
#define SKETCH_VERSION  "30-06-2022"
#define SKETCH_ABOUT    "Sensor ESP-NOW / Juan Hidalgo"


// CONEXION SENSOR - ESP8266

/*
D0 -> RST (puentear con un cable ambos pines)
D1 (pin 5) -> sensor
D1 -> resistencia 10k -> GND (conectar D1 a pata de resistencia 10k, y la otra pata de la resistencia a GND)
3v3 -> sensor
3v3 -> bateria +
gnd -> bateria -
*/

// ------------------------------------------------------------------------------------------
// CONFIGURACION USUARIO
// ------------------------------------------------------------------------------------------

constexpr char WIFI_SSID[] = "PR-NY";   // SSID usado en modulo gateway - no es necesaria la password
// mac de Gateway
uint8_t Gateway_Mac[] = {0x02, 0x10, 0x11, 0x12, 0x13, 0x14};  // MAC gateway 1

// uint8_t Gateway_Mac[] = {0x02, 0x10, 0x11, 0x12, 0x13, 0x10};  // MAC gateway 2
// uint8_t Gateway_Mac[] = {0x02, 0x10, 0x11, 0x12, 0x13, 0x11};  // MAC gateway 3

// SENSOR
const int sensorPin = 5;  // PIN en placa ESP8266 al que esta conectado el sensor. Pines 5 y GND van conectados al sensor/switch

#define UNIT  2       // ID de sensor. Puede ser del 1 al 20. Solo es para diferenciar en el debug, se pueden dejar todos iguales en produccion.

#define DEBUG_LOG         // Habilitar para generar logs. Comentar (//) para poner en produccion y ganar tiempo
#define SLEEP_SECS   900    // [sec] Segundos entre cada lectura del sensor. En la practica, hay un calculo random de segundos aproximados para que los sensores no choquen ente ellos

// ------------------------------------------------------------------------------------------
// FIN CONFIGURACION USUARIO
// No es necesario cambiar nada de aqui en adelante
// ------------------------------------------------------------------------------------------






// ------------------------------------------------------------------------------------------
// ESP CONFIGS
// ------------------------------------------------------------------------------------------
//

#include <ESP8266WiFi.h>
#include <espnow.h>
#include <ESP8266TrueRandom.h>
#include <EEPROM.h>

#define EEPROM_SIZE 10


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

// ALMACENA COUNTER Y WIFICHANNEL EN EEPROM 8266
struct { 
    int counter = 11;
    int channel = 13;
    int wifiok = 0;
  } settings;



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

  sleepSecs = SLEEP_SECS + ((uint8_t)RANDOM_REG32 / 16);  // add random time to avoid traffic jam collisions
  #ifdef DEBUG_LOG
  Serial.printf("Up for %i ms, going to deep sleep for %i secs ...\n", millis(), sleepSecs);
  #endif
  ESP.deepSleep(sleepSecs * 1000000, RF_NO_CAL);
  delay (10);                                             // good convention with delay after call to deep sleep.

  // Never return here - ESP will be reset after deep sleep
}


// -----------------------------------------------------------------------------------------
void OnDataSent(uint8_t *mac_addr, uint8_t status) {
// -----------------------------------------------------------------------------------------
// callback cuando dato es enviado via ESP-NOW
  Serial.print("\r\nOnDataSent - Status de envio de ultimo paquete:\t");
  Serial.println(status);
  if (status == 0)
  {
    Serial.println("Exito!");
    settings.wifiok = 1;
    messageSent = true;         // flag enviado - podemos desactivar ESP hasta proxima lectura
  }
  else
  {
    Serial.println("Fallo! Actualizando canal WiFi");
    settings.wifiok = 0;
    }
}





// -----------------------------------------------------------------------------------------
void setup()
// -----------------------------------------------------------------------------------------
{
  //  #ifdef DEBUG_LOG
  Serial.begin(115200);
  while (!Serial) {};
  Serial.println("\n\nStart");
//  #endif

  // inicializo EEPROM 8266
  EEPROM.begin(sizeof(settings));
  // leer valores desde EEPROM
  EEPROM.get(0,settings);
  if ( (settings.channel < 0) || (settings.channel > 12) || (settings.wifiok == 0) )
    {
    settings.channel = getWiFiChannel(WIFI_SSID);
    settings.counter = 0;
    Serial.println("Canal WiFi guardado en RAM");
    Serial.println("Contador inicializado en RAM");
    }

  if (settings.counter > 9)
    {
    settings.counter = 0;
    Serial.println("Contador inicializado en RAM");
    }


    
  
  // define pin de sensor como INPUT
  pinMode(sensorPin, INPUT);

  // Disable WiFi until we shall use it, to save energy
  WiFi.persistent( false );         // Dont save WiFi info to Flash - to save time
  WiFi.mode( WIFI_OFF );            // Wifi OFF - during sensor reading - to save current/power
  WiFi.forceSleepBegin();
  delay( 1 );                       // Necessary for the OFF to work. (!IMPORTANT)
  


// Bateria
//   batterylevel = ESP.getVcc();  
  int batterylevel = 3000;  

   sensorData.Vbat = batterylevel;
   sensorData.sensor = 0;
  sensorData.unit = UNIT;

  sensorData.temp = ESP8266TrueRandom.random(1,99);
  sensorData.humidity = ESP8266TrueRandom.random(1,99);

// leer status de sensor
  int sensorState = digitalRead(sensorPin);
  // revisa si el switch esta activado
  if (sensorState == 1) {
    // boton apretado (circuito cerrado - ALERTA ROJA)
         sensorData.sensor = 1;
  } else {
    // boton suelto (circuito abierto - STATUS VERDE OK)
         sensorData.sensor = 0;
  }


    
  // WiFi ON                 
  WiFi.forceSleepWake();
  delay( 1 );

  // Set up ESP-Now link ---------------------------
  WiFi.mode(WIFI_STA);          // Station mode for esp-now sensor node
  WiFi.disconnect();
  settings.counter++;
  sensorData.counter = settings.counter; 
  int32_t channel = settings.channel;
  
  WiFi.printDiag(Serial); // Uncomment to verify channel number before
  wifi_promiscuous_enable(1);
  wifi_set_channel(channel);
  wifi_promiscuous_enable(0);
  WiFi.printDiag(Serial); // Uncomment to verify channel change after

#ifdef DEBUG_LOG
  Serial.printf("Mi MAC de HW: %s", WiFi.macAddress().c_str());
  Serial.println("");
  Serial.printf("Enviando a Gateway MAC: %02x:%02x:%02x:%02x:%02x:%02x", Gateway_Mac[0], Gateway_Mac[1], Gateway_Mac[2], Gateway_Mac[3], Gateway_Mac[4], Gateway_Mac[5]);
  Serial.printf(", en el canal: %i", channel);
  Serial.printf(", con el SSID: %s\n", WIFI_SSID);
  Serial.printf("Contador: %i\n", sensorData.counter);
  #endif

 // sensorData.MAC = WiFi.macAddress().c_str();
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

  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
  esp_now_add_peer(Gateway_Mac, ESP_NOW_ROLE_SLAVE, channel, NULL, 0);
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
  uint8_t sendBuf[sizeof(sensorData)];          // create a send buffer for sending sensor data (safer)
  sensorData.wakeTimeMS = millis();             // set wake time until now
  memcpy(sendBuf, &sensorData, sizeof(sensorData));

  // envio mensaje via ESP_NOW
  uint16_t result = esp_now_send(NULL, sendBuf, sizeof(sensorData));
  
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

  EEPROM.put(0,settings);
  EEPROM.commit();
}

// -----------------------------------------------------------------------------------------
void loop()
// -----------------------------------------------------------------------------------------
{
  // Wait until ESP-Now message is sent, or timeout, then goto sleep
  if (messageSent || (millis() > MAX_WAKETIME_MS)) {
    gotoSleep();
  }
}


// end Loop
