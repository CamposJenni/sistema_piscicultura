#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_BMP085.h> 
#include "GravityTDS.h"
#include "DFRobot_PH.h"

// --- DEFINICIÓN DE PINES LED ---
#define LED_VERDE 4
#define LED_AMARILLO 5
#define LED_ROJO 6

// --- CONFIGURACIÓN SENSORES ---
LiquidCrystal_I2C lcd(0x27, 20, 4);

#define DHTPIN 2
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define ONEWIRE_BUS 3
OneWire oneWire(ONEWIRE_BUS);
DallasTemperature sensors(&oneWire);

Adafruit_BMP085 bmp;

#define TDSPIN A0
GravityTDS gravityTds;

#define PH_PIN A1
DFRobot_PH ph;

// Variables globales
float tempAmb, hum, tempAgua, presion, tdsValue, phValue;
int vistaActual = 0; 

// Variables para control de tiempo (LCD y Envío)
unsigned long tiempoAnteriorLCD = 0;
unsigned long tiempoAnteriorSerial = 0;

// --- FUNCIÓN SETUP (INICIALIZACIÓN) ---
void setup() {
  Serial.begin(9600); 

  // Configurar Pines LED
  pinMode(LED_VERDE, OUTPUT);
  pinMode(LED_AMARILLO, OUTPUT);
  pinMode(LED_ROJO, OUTPUT);

  // Iniciar LCD y Sensores
  lcd.init(); lcd.backlight(); lcd.clear();
  dht.begin();
  sensors.begin();
  if (!bmp.begin()) { lcd.print("Error BMP180"); }
  
  gravityTds.setPin(TDSPIN);
  gravityTds.setAref(5.0);  
  gravityTds.setAdcRange(1024); 
  gravityTds.begin();
  
  ph.begin();
  
  // Test de LEDs al inicio (Secuencia de encendido)
  digitalWrite(LED_VERDE, HIGH); delay(500); digitalWrite(LED_VERDE, LOW);
  digitalWrite(LED_AMARILLO, HIGH); delay(500); digitalWrite(LED_AMARILLO, LOW);
  digitalWrite(LED_ROJO, HIGH); delay(500); digitalWrite(LED_ROJO, LOW);

  lcd.setCursor(0, 0); lcd.print("Sistema Piscigranja");
  delay(2000); lcd.clear();
}

// --- FUNCIÓN LOOP (BUCLE PRINCIPAL) ---
void loop() {
  // 1. LEER TODOS LOS DATOS
  lecturaSensores();

  // 2. GESTIONAR ALERTAS Y LEDS (El corazón del sistema)
  int estadoGeneral = gestionarAlertasEnLCD();

  // 3. MOSTRAR DATOS NORMALES (Solo si NO hay alertas graves)
  if (estadoGeneral == 0) {
     rotarPantallasNormales();
  }

  // 4. ENVIAR A PC (Para Excel/Ubidots) cada 2 seg
  if (millis() - tiempoAnteriorSerial > 2000) {
    enviarDatosSerial();
    tiempoAnteriorSerial = millis();
  }
}

// --- FUNCIONES AUXILIARES ---

void lecturaSensores() {
  hum = dht.readHumidity();
  tempAmb = dht.readTemperature();
  
  sensors.requestTemperatures();
  tempAgua = sensors.getTempCByIndex(0);
  if(tempAgua == -127.00) tempAgua = 25.0; // Corrección básica

  presion = bmp.readPressure() / 100.0F;

  gravityTds.setTemperature(tempAgua); 
  gravityTds.update(); 
  tdsValue = gravityTds.getTdsValue();

  float voltaje_mV = analogRead(PH_PIN) / 1024.0 * 5000.0;
  phValue = ph.readPH(voltaje_mV, tempAgua);
}

int gestionarAlertasEnLCD() {
  // Reiniciamos LEDs
  digitalWrite(LED_VERDE, LOW);
  digitalWrite(LED_AMARILLO, LOW);
  digitalWrite(LED_ROJO, LOW);

  String sensorError = "";
  float valorError = 0;
  int nivelPeligro = 0; // 0=Verde, 1=Amarillo, 2=Rojo

  // 1. Revisar Temperatura Agua (DS18B20)
  if (tempAgua > 20 || tempAgua < 4) {
    nivelPeligro = 2; // ROJO
    sensorError = "T.Agua PELIGRO"; valorError = tempAgua;
  } else if ((tempAgua >= 17 && tempAgua <= 19.9) || (tempAgua >= 5 && tempAgua <= 11.9)) {
    if(nivelPeligro < 1) { nivelPeligro = 1; sensorError = "T.Agua ALERTA"; valorError = tempAgua; }
  }

  // 2. Revisar pH
  if (phValue > 9.0 || phValue < 5.5) {
    nivelPeligro = 2; 
    sensorError = "pH PELIGRO"; valorError = phValue;
  } else if ((phValue >= 8.1 && phValue <= 8.9) || (phValue >= 5.5 && phValue <= 6.4)) {
    if(nivelPeligro < 1 && nivelPeligro != 2) { nivelPeligro = 1; sensorError = "pH ALERTA"; valorError = phValue; } 
  }

  // 3. Revisar TDS
  if (tdsValue > 1500) {
    nivelPeligro = 2;
    sensorError = "TDS PELIGRO"; valorError = tdsValue;
  } else if ((tdsValue >= 801 && tdsValue <= 1499) || tdsValue < 200) {
    if(nivelPeligro < 1 && nivelPeligro != 2) { nivelPeligro = 1; sensorError = "TDS ALERTA"; valorError = tdsValue; }
  }

  // --- ACCIONES SEGÚN NIVEL ---
  if (nivelPeligro == 2) {
    digitalWrite(LED_ROJO, HIGH);
    mostrarAlertaLCD(sensorError, valorError, "CRITICO");
    return 2;
  } 
  else if (nivelPeligro == 1) {
    digitalWrite(LED_AMARILLO, HIGH);
    mostrarAlertaLCD(sensorError, valorError, "PRECAUCION");
    return 1;
  } 
  else {
    digitalWrite(LED_VERDE, HIGH);
    return 0; // Todo OK
  }
}

void mostrarAlertaLCD(String sensor, float valor, String tipo) {
  lcd.clear();
  lcd.setCursor(0, 0); 
  lcd.print("!! "); lcd.print(tipo); lcd.print(" !!");
  lcd.setCursor(0, 1); lcd.print("Revisar: ");
  lcd.setCursor(0, 2); lcd.print(sensor); 
  lcd.setCursor(0, 3); lcd.print("Valor: "); lcd.print(valor);
  delay(300);
}

void rotarPantallasNormales() {
  if (millis() - tiempoAnteriorLCD > 3000) {
    vistaActual++;
    if (vistaActual > 2) vistaActual = 0;
    
    lcd.clear();
    if (vistaActual == 0) { 
        lcd.setCursor(0,0); lcd.print("ESTADO: OPTIMO");
        lcd.setCursor(0,1); lcd.print("T.Amb: "); lcd.print(tempAmb,1); lcd.print("C");
        lcd.setCursor(0,2); lcd.print("Hum: "); lcd.print(hum,0); lcd.print("%");
        lcd.setCursor(0,3); lcd.print("T.Agua: "); lcd.print(tempAgua,1); lcd.print("C");
    } 
    else if (vistaActual == 1) { 
        lcd.setCursor(0,0); lcd.print("ESTADO: OPTIMO");
        lcd.setCursor(0,1); lcd.print("Presion Atm:");
        lcd.setCursor(0,2); lcd.print(presion,1); lcd.print(" hPa");
        lcd.setCursor(0,3); lcd.print("T.BMP: "); lcd.print(bmp.readTemperature(),1);
    }
    else if (vistaActual == 2) { 
        lcd.setCursor(0,0); lcd.print("ESTADO: OPTIMO");
        lcd.setCursor(0,1); lcd.print("TDS: "); lcd.print(tdsValue,0); lcd.print(" ppm");
        lcd.setCursor(0,2); lcd.print("pH: "); lcd.print(phValue,2);
    }
    tiempoAnteriorLCD = millis();
  }
}

void enviarDatosSerial() {
  if (!isnan(tempAmb)) {
    Serial.print(tempAmb); Serial.print(",");
    Serial.print(hum); Serial.print(",");
    Serial.print(tempAgua); Serial.print(",");
    Serial.print(presion); Serial.print(",");
    Serial.print(tdsValue); Serial.print(",");
    Serial.println(phValue);
  } else {
    Serial.println("Error,Sensores");
  }
}