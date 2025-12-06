import serial
import requests
import time
import csv
import os
from datetime import datetime

# --- CONFIGURACIÓN ---
# Pega aquí tu TOKEN de Ubidots STEM
UBIDOTS_TOKEN = "BBUS-TcKzKmAiG5vikI0XNyTRqvMxxcwPHP" 

# Nombre de tu dispositivo en la nube (puede ser cualquiera, sin espacios)
DEVICE_LABEL = "arduino-piscigranja" 

PORT_ARDUINO = "COM5"  # ¡Verifica tu puerto!
NOMBRE_ARCHIVO = "registros_piscigranja.csv"

# URL de la API de Ubidots
UBIDOTS_URL = f"http://industrial.api.ubidots.com/api/v1.6/devices/{DEVICE_LABEL}"

def conectar_arduino(port):
    try:
        arduino = serial.Serial(port=port, baudrate=9600, timeout=2)
        time.sleep(2) 
        print(f"Conectado a {port}")
        return arduino
    except:
        print(f"No se pudo conectar a {port}")
        return None

def guardar_localmente(datos_lista):
    """Guarda en Excel/CSV (separado por punto y coma para Excel en español)"""
    existe = os.path.isfile(NOMBRE_ARCHIVO)
    with open(NOMBRE_ARCHIVO, mode='a', newline='') as file:
        # Usamos delimiter=';' para que Excel lo abra directo en columnas
        writer = csv.writer(file, delimiter=';')
        
        if not existe:
            writer.writerow(["Fecha", "Hora", "T.Ambiente", "Humedad", "T.Agua", "Presion", "TDS", "pH"])
        
        ahora = datetime.now()
        fecha = ahora.strftime("%Y-%m-%d")
        hora = ahora.strftime("%H:%M:%S")
        fila = [fecha, hora] + datos_lista
        writer.writerow(fila)

def enviar_a_ubidots(datos_lista):
    try:
        # Construimos el JSON para Ubidots
        # Los nombres (keys) serán las variables en la nube
        payload = {
            "temperatura-ambiente": float(datos_lista[0]),
            "humedad": float(datos_lista[1]),
            "temperatura-agua": float(datos_lista[2]),
            "presion": float(datos_lista[3]),
            "tds": float(datos_lista[4]),
            "ph": float(datos_lista[5])
        }
        
        headers = {"X-Auth-Token": UBIDOTS_TOKEN, "Content-Type": "application/json"}
        
        r = requests.post(UBIDOTS_URL, headers=headers, json=payload)
        
        if r.status_code >= 200 and r.status_code <= 299:
            print("-> Datos enviados a Ubidots correctamente.")
        else:
            print(f"-> Error enviando a Ubidots: {r.status_code} - {r.text}")
            
    except Exception as e:
        print(f"-> Error de conexión: {e}")

def main():
    arduino = conectar_arduino(PORT_ARDUINO)
    if not arduino: return

    print("Sistema iniciado. Guardando localmente y enviando a Ubidots cada 60s...")
    
    ultimo_envio_nube = 0
    INTERVALO_NUBE = 60 # Segundos entre envíos a la nube

    while True:
        try:
            if arduino.in_waiting > 0:
                linea = arduino.readline().decode('utf-8').strip()
                
                if linea and "Error" not in linea:
                    datos = linea.split(',')
                    
                    if len(datos) == 6:
                        # 1. SIEMPRE Guardar localmente (Cada vez que Arduino mande)
                        guardar_localmente(datos)
                        print(f"Dato recibido y guardado localmente: {datos[2]}°C Agua")
                        
                        # 2. ENVIAR A LA NUBE (Solo si pasó el tiempo)
                        tiempo_actual = time.time()
                        if tiempo_actual - ultimo_envio_nube > INTERVALO_NUBE:
                            print("Subiendo a la nube...")
                            enviar_a_ubidots(datos)
                            ultimo_envio_nube = tiempo_actual
                    
        except KeyboardInterrupt:
            print("\nSaliendo...")
            arduino.close()
            break
        except Exception as e:
            print(f"Error: {e}")
            arduino.close()
            break

if __name__ == "__main__":
    main()