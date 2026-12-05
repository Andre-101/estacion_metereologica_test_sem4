"""Obtener un ID token de laboratorio y verificar acceso de solo lectura a RTDB."""
import getpass
import json
import ssl
import sys
import urllib.error
import urllib.parse
import urllib.request

DB = 'https://estacion-meteorologica-i-68576-default-rtdb.firebaseio.com'
STATION = 'ESP32-DHT22-01'
CTX = ssl.create_default_context()

def call(url, payload=None):
    data = None if payload is None else json.dumps(payload).encode('utf-8')
    req = urllib.request.Request(url, data=data, headers={'Content-Type': 'application/json'})
    try:
        with urllib.request.urlopen(req, context=CTX, timeout=30) as response:
            return response.status, json.load(response)
    except urllib.error.HTTPError as exc:
        try:
            err = json.load(exc).get('error', {})
            if isinstance(err, dict):
                err = err.get('message', 'Error HTTP')
            # No imprimir URL ni respuesta completa.
            return exc.code, str(err)[:160]
        except (ValueError, AttributeError):
            return exc.code, 'Error HTTP'
    except (urllib.error.URLError, TimeoutError, OSError):
        return 0, 'Fallo de red o TLS local'

def main():
    api_key = getpass.getpass('Web API Key de Firebase: ').strip()
    email = input('Correo del usuario de laboratorio: ').strip()
    password = getpass.getpass('Contrasena de Firebase: ')
    if not all((api_key, email, password)):
        print('ERROR: faltan datos.'); return 1
    url = 'https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?' + urllib.parse.urlencode({'key': api_key})
    status, obj = call(url, {'email': email, 'password': password, 'returnSecureToken': True})
    if status != 200 or not isinstance(obj, dict) or not obj.get('idToken'):
        print(f'Firebase Auth ERROR | HTTP {status} | {obj if isinstance(obj, str) else "respuesta inesperada"}'); return 1
    token = obj['idToken']
    print(f'Firebase Auth OK | HTTP 200 | vigencia={obj.get("expiresIn", "?")} s')
    base = f'{DB}/estaciones/{STATION}/ultima_lectura.json'
    denied, _ = call(base)
    print(f'Lectura sin autenticar | HTTP {denied} (esperado 401 o 403)')
    allowed, _ = call(base + '?' + urllib.parse.urlencode({'auth': token}))
    print(f'Lectura autenticada | HTTP {allowed} (esperado 200)')
    if denied not in (401, 403) or allowed != 200:
        print('ERROR: revisa conectividad o reglas. No se muestra el token.'); return 1
    print('\nCopia esta linea a secrets.h. Es una credencial temporal; no compartir ni capturar:')
    print('#define FB_ID_TOKEN ' + json.dumps(token))
    return 0

if __name__ == '__main__':
    sys.exit(main())
