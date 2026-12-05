# Estación meteorológica IoT — CSE6011 SEM4

ESP32 + DHT22 en Wokwi, Arduino Cloud y Firebase RTDB.

Simulación: https://wokwi.com/projects/482538117697425409

## Ejecución
1. Registrar ESP32 en Arduino Cloud y asociarlo a un Thing con variables Float `temperatura` y `humedad`, de solo lectura, cada 20 s. Vincular indicadores y gráficas.
2. Crear RTDB en modo bloqueado y usuario dedicado Email/Password. Sustituir el UID en `database.rules.json` y publicar las reglas.
3. Ejecutar `py -3 generar_token_firebase.py` e introducir las credenciales localmente. El token dura aproximadamente una hora.
4. Copiar `secrets.example.h` a `secrets.h` y completar los valores localmente. No publicar credenciales.
5. Copiar `sketch.ino`, `diagram.json`, `libraries.txt`, `firebase_ca.h` y `secrets.h` al proyecto Wokwi; instalar las bibliotecas indicadas.
6. Iniciar la simulación y modificar el DHT22. Comprobar el dashboard y al menos diez escrituras HTTP 200 en Firebase.

## Arquitectura y resultados
Adquisición nominal cada 10 s, publicación Arduino Cloud cada 20 s por MQTT/TLS, y tarea FreeRTOS para PATCH HTTPS verificado a Firebase. Se registran historial y última lectura con tiempo de servidor. La autenticación inicial se realiza desde el PC debido a fallos TLS del endpoint de autenticación en Wokwi. Renovación manual del token. El historial exportado contiene 22 registros; lectura final 69 °C y 92,5 %. Se observaron desconexiones MQTT con recuperación. No se verifica recepción individual de cada muestra en Arduino Cloud.

## Contribuciones
Kevin Andres Banguero Herrera: configuración, ejecución y evidencias; asistencia de IA en desarrollo, diagnóstico y documentación.
