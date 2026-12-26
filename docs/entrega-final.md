# Botón y sensor → TCP → CAN → LED

## 1. Qué hace

Tres placas STM32F769I-DISCO conectadas a un switch. Dos clientes (uno con el botón USER y otro con un sensor HC-SR04) envían una petición TCP al servidor. Si la petición es válida, el servidor enciende su LED rojo LD1 durante 200 ms y manda por CAN una orden para alternar el LED de un nodo LM3S2110.

```mermaid
flowchart LR
    B["Cliente botón<br/>192.168.77.1"] -->|TCP :5000| S["Servidor<br/>192.168.77.2"]
    H["Cliente sensor<br/>192.168.77.3"] -->|TCP :5000| S
    S --> L["LD1 · 200 ms"]
    S -->|"CAN 250 kbit/s · ID 0x700"| N["LM3S2110 · LED remoto"]
```

## 2. Las tres placas

| Placa | Proyecto | IP | MAC | Conectado |
| --- | --- | --- | --- | --- |
| Servidor | `placa-servidor` | `192.168.77.2` | `02:00:00:00:77:02` | Switch + CAN Shield → LM3S2110 |
| Cliente botón | `placa-cliente` | `192.168.77.1` | `02:00:00:00:77:01` | Switch (usa el botón USER) |
| Cliente sensor | `cliente-sensor-migracion` | `192.168.77.3` | `02:00:00:00:77:03` | Switch + HC-SR04 |

IP estáticas `/24`, sin DHCP ni gateway.

## 3. Cómo correrlo

1. **Importar:** en STM32CubeIDE, *File → Open Projects from File System…* e importar las tres carpetas.
2. **Compilar y cargar:** en cada proyecto, *Project → Build Project* y *Run → Debug As → STM32 C/C++ Application* con el ST-LINK de su placa. Cada placa lleva **su** proyecto; no cargues el mismo cliente en las dos (tendrían la misma IP y MAC).
3. **Cablear:**
   - Las tres placas al mismo switch aislado.
   - Servidor: CAN Shield (CAN1, `PB8` RX / `PB9` TX) al bus con el LM3S2110.
   - Sensor: VCC → 5 V, GND → GND, Trig → D1 (`PC6`), Echo → D2 (`PJ1`) con divisor 1 kΩ / 2 kΩ (Echo da 5 V).
4. **Terminal serie** en el COM del ST-LINK de cada placa: 115200, 8N1.
5. **Encender el servidor primero.** Debe mostrar:
   ```text
   Servidor 192.168.77.2:5000 (MAC 02:00:00:00:77:02)
   CAN1: listo, Normal 250 kbit/s
   ```
6. **Probar el botón:** pulsar USER en el cliente del botón. Se ve `Cliente: secuencia N -> ACCEPTED`, LD1 destella y el LED remoto cambia.
7. **Probar el sensor:** acercar un objeto a unos 10 cm del HC-SR04. Mismo resultado en el terminal del cliente sensor. Para repetir, retirar el objeto medio segundo.

**Sin bus CAN:** poner `#define CAN_LOOPBACK 1` en `placa-servidor/Core/Inc/main.h` y recargar el servidor; recibe sus propias tramas (`CAN RX: ID 0x700 ...`).

## 4. Servidor

- Escucha en TCP `5000`, **una conexión a la vez**; cierra una conexión tras unos 5 s sin datos.
- Valida los dos primeros bytes y responde con la misma secuencia: `54 81` si es válida, `54 82` si no.
- Si es válida: LD1 200 ms y encola una orden CAN (máx. 4). Envía ID `0x700`, dato `01`/`00` alternando.
- No espera a CAN para responder por TCP.

## 5. Los dos clientes

### Un solo código para dos placas

Los dos clientes tienen **el mismo código de aplicación** (`Core/Src/main.c`). Primero se hizo el cliente del botón y después se añadió el sensor en el mismo archivo. Lo único que cambia entre proyectos es la IP y la MAC, que vienen del `.ioc`.

En `placa-cliente/Core/Src/main.c` cada bloque está marcado:

- **`[BOTÓN]`** · Parte 1: cliente TCP del botón (Nicolás).
- **`[SENSOR]`** · Parte 2: sensor HC-SR04 (Richie).

Las dos partes se unen en una sola línea de `entrada_actualizar()`:

```c
uint8_t nivel = boton_pulsado() | sensor_actualizar(cerca, ahora);
```

A partir de ahí, botón y sensor siguen el mismo camino.

### Parte 1 · Cliente del botón `[BOTÓN]`

1. **Botón y antirrebote:** lee USER con el BSP y exige 50 ms estables. Cada flanco de subida en reposo genera una petición; si ya hay una en curso, se ignora.
2. **Máquina de estados** (patrón `3_C_M7`):

   | Estado | Qué hace |
   | --- | --- |
   | `st_REPOSO` | Espera una pulsación y abre la conexión. |
   | `st_CONECTANDO` | Espera la conexión (máx. 3 s). |
   | `st_ENVIANDO` | Envía los 6 bytes (`tcp_write` + `tcp_output`). |
   | `st_ESPERANDO` | Recibe y valida la respuesta (máx. 2 s). |
   | `st_CERRANDO` | Cierra la conexión (`tcp_close`). |
   | `st_PANIC` | Estado inválido: aborta y vuelve a reposo. |

3. **Callbacks de lwIP:** solo activan banderas (`evConectado`, `evError`…) o guardan bytes; la máquina de estados decide.
4. **Resultado** por UART: `Cliente: secuencia N -> ACCEPTED`.

### Parte 2 · Cliente del sensor `[SENSOR]`

1. **Medir:** cada 65 ms manda un pulso de 10 µs por Trig y mide el eco con TIM2 (1 µs por cuenta).
2. **Decidir:** un eco de 116–1160 µs (unos 2–20 cm) es "objeto cerca".
3. **Botón virtual:** al entrar un objeto genera una "pulsación" de 100 ms. No vuelve a disparar hasta que el objeto se aleja 300 ms.
4. **Entregar:** esa pulsación entra por el OR de arriba y usa el cliente TCP de la Parte 1.

## 6. Protocolo

Una conexión TCP por evento, trama de **6 bytes**:

| Mensaje | Bytes | Significado |
| --- | --- | --- |
| Petición | `54 01 SS SS SS SS` | `SS` = secuencia de 32 bits (big-endian) |
| Aceptada | `54 81 SS SS SS SS` | Trama válida |
| Inválida | `54 82 SS SS SS SS` | Trama no válida |

Resultados del cliente: `ACCEPTED`, `REJECTED`, `PROTOCOL_ERROR`, `TIMEOUT`, `TCP_ERROR`.

**`ACCEPTED` solo significa que la trama era válida**, no que el LED remoto haya cambiado.

## 7. Problemas comunes

| Síntoma | Qué hacer |
| --- | --- |
| `TIMEOUT` | Comprobar que el servidor está encendido y conectado al switch. |
| `TCP_ERROR` | Otro cliente estaba conectado; probar uno a la vez. |
| LD1 destella pero el LED remoto no | Revisar `CAN_LOOPBACK 0`, el shield y el bus. Si sigue sin responder, desconectar y reconectar el micro USB del servidor. |
| Red intermitente | Dos placas con la misma IP: recargar cada una con su proyecto. |

## 8. Declaración de uso de inteligencia artificial

Se utilizó IA generativa como apoyo para desarrollar y explicar la integración del sensor HC-SR04, revisar el código y preparar las instrucciones de prueba. El equipo compiló el proyecto y comprobó en las placas la activación del LED del servidor mediante el botón y el sensor.

## 9. Cómo usar la entrega reducida de eGela

Los seis ficheros entregados no son un proyecto autónomo. Descargue la base completa del equipo (https://github.com/Nick-2455/stm32-tcp-can-led/tree/e5de06c), extraiga el ZIP sobre la raíz de esa copia respetando las carpetas y siga el apartado 3. No hace falta regenerar código para compilar. Si CubeIDE se detiene en `main` al iniciar la depuración, pulse **Resume** en cada placa.

Para comprobar la demostración básica, observe **LD1 del servidor**: una pulsación de USER en el cliente `.1` y después un objeto a 10 cm en el cliente `.3` deben producir dos destellos separados. El nodo CAN no es necesario para esta comprobación.
