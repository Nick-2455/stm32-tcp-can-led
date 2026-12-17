# Cómo conectar un cliente adicional al servidor

Guía para el segundo cliente (Richie). El servidor ya puede responderle, pero no lo distingue del cliente original. Ver "Pendiente".

## Red

| Dato | Valor |
| --- | --- |
| Servidor | `192.168.77.2`, puerto TCP `5000` |
| Tu dirección (propuesta) | `192.168.77.3/24`, sin gateway |
| MAC (si usas otra STM32) | `02:00:00:00:77:03` (debe ser única en la red) |
| Medio | switch aislado o cable al servidor; sin DHCP |

Si tu cliente es otra STM32F769I-DISCO, copia `placa-cliente/`, cambia en el `.ioc` *LWIP → IP_ADDRESS* y *ETH → MAC Address* y regenera con CubeMX.

## Mensaje

Una conexión TCP por evento. Envía exactamente 6 bytes y espera 6 bytes de vuelta.

```text
petición:  54 01 SS SS SS SS     SS = tu secuencia, 32 bits big-endian
respuesta: 54 81 SS SS SS SS     aceptado (misma secuencia)
           54 82 SS SS SS SS     petición inválida
```

Pasos de tu cliente:

1. Conectar con un tiempo límite de 3 s.
2. Enviar la petición y esperar la respuesta 2 s como máximo.
3. Comprobar que el byte 0 vale `0x54`, que el byte 1 vale `0x81`/`0x82` y que la secuencia coincide.
4. Cerrar la conexión.

`0x81` solo significa "trama válida". No implica que se haya ejecutado ninguna acción.

## Limitaciones que debes manejar

- El servidor atiende **una conexión a la vez**. Si el otro cliente está conectado, tu conexión se rechaza. Reintenta tras unos cientos de milisegundos.
- El servidor aborta una conexión que pasa 5 s sin enviar datos.

## Prueba desde un PC (sin placa)

Con el PC configurado en `192.168.77.3/24`, usa Hercules (*TCP Client*, `192.168.77.2:5000`, envío HEX `54 01 00 00 00 01`) o:

```sh
printf '\x54\x01\x00\x00\x00\x01' | nc -w 3 192.168.77.2 5000 | xxd
# esperado: 5481 0000 0001
```

El terminal serie del servidor (115200) muestra cada petición recibida.

## Pendiente (no decidido)

- **Identidad:** propuesta, que el servidor distinga a cada cliente por la IP de origen de la conexión. Así se mantiene el formato de 6 bytes. Hoy el servidor no lo usa.
- **Acción:** qué hace el sistema con tu evento frente al del botón (p. ej. apagar en lugar de alternar el LED).
