<div align="center">

[![English](https://img.shields.io/badge/lang-English-2b2f38?style=for-the-badge)](README.md)
[![Español](https://img.shields.io/badge/idioma-Espa%C3%B1ol-e11d2e?style=for-the-badge)](README.es.md)

<img src="docs/images/banner.jpg" alt="NFS Most Wanted 2012 (versión Android) para Nintendo Switch, un port homebrew no oficial" width="100%">

# NFS Most Wanted 2012 (Android) para Nintendo Switch

**Un port homebrew no oficial de la versión Android de *Need for Speed™ Most Wanted* (2012, versión 1.3.128) para Nintendo Switch.**<br>
El juego original de Android, cargado por un programa nativo de Switch. Trae tu propia copia, ponla
en una carpeta y corre por Fairhaven, en modo portátil o en el dock.

[![Última versión](https://img.shields.io/github/v/release/SantiBros/NFSMostWanted2012-Android-Switch?include_prereleases&style=for-the-badge&label=descargar&color=e11d2e&logo=github&logoColor=white)](../../releases)
[![Descargas](https://img.shields.io/github/downloads/SantiBros/NFSMostWanted2012-Android-Switch/total?style=for-the-badge&label=descargas&color=2b2f38)](../../releases)
![Nintendo Switch homebrew](https://img.shields.io/badge/Nintendo%20Switch-homebrew-2b2f38?style=for-the-badge)
![Versión Android 1.3.128](https://img.shields.io/badge/versi%C3%B3n%20Android-1.3.128-2b2f38?style=for-the-badge)
![Atmosphère](https://img.shields.io/badge/CFW-Atmosph%C3%A8re-2b2f38?style=for-the-badge)
[![Licencia: MIT](https://img.shields.io/badge/licencia-MIT-2b2f38?style=for-the-badge)](LICENSE)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-apoya%20el%20port-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/S4I32A0WMU)

[Instalar](#cómo-instalar) · [Controles](#controles) · [Preguntas frecuentes](#preguntas-frecuentes) · [Solución de problemas](docs/INSTALL.es.md#solución-de-problemas) · [Cambios](CHANGELOG.md)

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/S4I32A0WMU)

<img src="docs/images/thanks-2000.es.jpg" width="100%" alt="Un logro de la comunidad: más de 2000 descargas y contando. ¡Gracias! A todos los que jugaron el port, lo probaron en su consola, reportaron un error con su log.txt o lo compartieron: este logro es de ustedes.">

**¡Gracias, pilotos! 🏁**<br>
El port ya superó las **2000 descargas**, el doble de las 1000 que celebramos hace apenas unas
versiones. Cada log, cada prueba en otra consola, cada foto de un error y cada vez que lo
compartieron hicieron mejor la siguiente versión, y la 0.4.0 está hecha sobre todo eso.

Si estás disfrutando el port, una ⭐ en este repositorio ayuda a que más jugadores lo encuentren. Y si
algo falla, abre un [issue](../../issues) con tus logs (`logs/log.txt`): así empieza la siguiente corrección.<br>
**¡Nos vemos en las calles de Fairhaven!**

</div>

> [!IMPORTANT]
> **No se incluye ningún archivo del juego, ni en este repositorio ni en las versiones publicadas.**
> Necesitas tu propia copia del juego para Android: el APK y el OBB de la versión 1.3.128 (o un solo
> archivo `.xapk` que traiga los dos). Por favor, no los pidas en los issues y nunca los subas a
> ningún sitio.
>
> Este port funciona **solo con la versión Android**. Los archivos de las versiones de PC,
> PlayStation 3, Xbox 360, PS Vita, Wii U o iOS de Most Wanted (2012) no sirven.

> [!TIP]
> **Novedades de la 0.4.0**
> - **Logros**: 37 propios del port, cada uno con su ícono, en **Opciones → LOGROS**, con barras de
>   progreso y un aviso cuando desbloqueas uno.
> - **Estados guardados**: en una carrera, **pausa → ESTADOS**. Seis casillas con una imagen: guarda
>   la carrera en cualquier momento y vuelve a cargarla. Tu partida nunca se toca.
> - **Tus propias canciones**: los archivos MP3 o FLAC de una carpeta `music` suenan en las carreras
>   junto con las canciones del juego (o en su lugar) y aparecen en el recuadro de canción del menú de
>   pausa.
> - **El mapa en el dock, corregido de verdad**: se encontró y se corrigió la causa real del mapa que
>   dejaba de cargar después de unos eventos en el dock ([#1](../../issues/1)).
> - **deko3d**: el juego se dibuja con la API gráfica propia de la Switch en lugar del driver OpenGL
>   de Mesa, con menos trabajo para la CPU en cada cuadro. OpenGL queda como respaldo automático (y
>   mantener **ZL** al abrir el port lo elige para esa vez).
> - **Reloj de CPU Auto**: los 1020 MHz propios de la consola mientras alcancen para 30 FPS, un paso
>   más solo mientras el juego lo necesite, así que ya no hace falta un overclock fijo por si acaso.
> - **GAME SETTINGS** (*AJUSTES DEL JUEGO* con el juego en español), un menú de ajustes con el estilo
>   del propio juego: **Options → GAME SETTINGS**, o **X** en la página SETTINGS del juego (también
>   desde el menú de pausa, en plena carrera). Cuatro categorías que cambias con **L / R**: GRAPHICS,
>   PERFORMANCE, CONTROLS & SOUND y UPDATES. Ya no hace falta el menú de depuración para ellas.
> - **Actualizaciones desde el juego**: GAME SETTINGS → **UPDATES**. Busca la versión más nueva
>   aquí en GitHub, muestra las novedades, la descarga con su progreso, la verifica y la instala. Tus
>   partidas y ajustes se conservan; si algo falla, no se cambia nada.
> - **Una carpeta más ordenada**, como la de los ports de Spider-Man 2 y Pepperland: un solo
>   `NFSMostWanted2012.nro` para todas las versiones (los forwarders siguen funcionando después de
>   actualizar), todo lo que hay que respaldar en `save/` y los logs en `logs/`. La primera vez el
>   port ordena tu carpeta solo.
>
> La 0.3.2 trajo la vibración, los 11 idiomas y el ícono de tu juego. Todos los detalles están en el
> [registro de cambios](CHANGELOG.md) (en inglés).

## Capturas

<p align="center">
  <img src="docs/images/race.gif" alt="Unos segundos de una carrera: adelantando rumbo al primer lugar" width="720">
</p>
<p align="center"><sub>Unos segundos de una carrera, grabados cuadro por cuadro con la versión de prueba para PC
del port, a la resolución portátil de la Switch. Muestra cómo se ve el juego, no los FPS de la
consola.</sub></p>

<table>
  <tr>
    <td width="50%"><img src="docs/images/screenshots/race-intro.jpg" alt="La presentación de una carrera"></td>
    <td width="50%"><img src="docs/images/screenshots/race-city.jpg" alt="Corriendo por la ciudad, con el tutorial de dirección del juego que nombra la Switch"></td>
  </tr>
  <tr>
    <td align="center"><sub>La presentación de la carrera, en tiempo real</sub></td>
    <td align="center"><sub>Corriendo por Fairhaven con el control</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/race-docked-1080p.jpg" alt="Una carrera a 1920x1080, en el dock"></td>
    <td><img src="docs/images/screenshots/map.jpg" alt="El mapa con el resaltado del control sobre un evento y + para EasyDrive"></td>
  </tr>
  <tr>
    <td align="center"><sub>En el dock: la carrera a 1920×1080</sub></td>
    <td align="center"><sub>El mapa: todos los menús funcionan con la cruceta, y + empieza el siguiente evento</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/garage.jpg" alt="El garaje"></td>
    <td><img src="docs/images/screenshots/showroom.jpg" alt="Un auto en la sala de exhibición 3D"></td>
  </tr>
  <tr>
    <td align="center"><sub>El garaje, con los botones indicados en pantalla</sub></td>
    <td align="center"><sub>La sala de exhibición de autos en 3D</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/pause-menu.jpg" alt="El menú de pausa durante una carrera"></td>
    <td><img src="docs/images/screenshots/phone-effects.jpg" alt="Una carrera en nivel de detalle Medio con los efectos de celulares: neblina sobre la ciudad, la calle mojada y brillante"></td>
  </tr>
  <tr>
    <td align="center"><sub>El menú de pausa, en plena carrera (ESTADOS es nuevo en la 0.4.0)</sub></td>
    <td align="center"><sub>Nuevo en la 0.3.1: los efectos de los celulares de gama alta (neblina, calle mojada) en el nivel de detalle recomendado</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/achievements.jpg" alt="La página de logros: logros desbloqueados y bloqueados con sus íconos y su progreso"></td>
    <td><img src="docs/images/screenshots/save-states.jpg" alt="La página de estados guardados: seis casillas, una con una imagen de la carrera"></td>
  </tr>
  <tr>
    <td align="center"><sub>Nuevo en la 0.4.0: logros (Opciones → LOGROS; la captura está en inglés)</sub></td>
    <td align="center"><sub>Nuevo en la 0.4.0: estados guardados (pausa → ESTADOS)</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/game-settings.jpg" alt="GAME SETTINGS, página GRAPHICS: nivel de detalle, efectos de celulares, resolución 3D, antialiasing, filtrado anisotrópico"></td>
    <td><img src="docs/images/screenshots/debug-menu-info.jpg" alt="El menú de depuración del port, página INFORMATION"></td>
  </tr>
  <tr>
    <td align="center"><sub>Nuevo en la 0.4.0: GAME SETTINGS (Options → GAME SETTINGS), página GRAPHICS</sub></td>
    <td align="center"><sub>El menú de depuración (ZL + ZR + Menos), página INFORMATION: FPS, relojes, temperaturas, batería, tiempos de carga (algunos solo en la consola)</sub></td>
  </tr>
</table>

<sub>Capturadas con la versión de prueba para PC del port, que ejecuta el mismo código del juego a
las resoluciones de la Switch (1280×720 en modo portátil, 1920×1080 en el dock). El panel de las
capturas de carrera es el tutorial del propio juego para manejar con control. Más imágenes: las
[páginas de controles](#controles).</sub>

## Características

- **El juego real de Android, sin un teléfono ni un sistema Android debajo.** El port carga las
  propias librerías del juego, y todo lo que el juego le pide a Android (archivos, gráficos, sonido,
  controles) lo responde el propio código del port para la Switch. Una parte sí funciona como un
  emulador: el código ARM de 32 bits del juego pasa por un recompilador de CPU
  ([Dynarmic](https://github.com/azahar-emu/dynarmic)), porque el homebrew de Switch solo puede
  ejecutar código de 64 bits ([por qué](#preguntas-frecuentes)).
- **720p en modo portátil, 1080p en el dock, y puedes conectar o sacar la consola del dock mientras
  juegas.**
- **Dibujado con deko3d**, la API gráfica propia de la Switch: las llamadas OpenGL ES del juego van
  a la GPU sin el driver de Mesa en medio, con menos trabajo para la CPU en cada cuadro. Sus shaders
  se compilan una vez en la consola y se guardan. OpenGL es el respaldo automático si deko3d llegara
  a fallar en alguna consola.
- **Reloj de CPU Auto.** El port busca mientras juegas el reloj de CPU más bajo que mantiene los
  30 FPS: los 1020 MHz propios de la consola cuando alcanzan, un paso más solo mientras el juego lo
  necesita.
- **Actualizaciones desde el juego**, desde las versiones publicadas en este repositorio, con las
  novedades de la nueva versión, una barra de progreso y la verificación del archivo descargado; tu
  progreso y tus ajustes nunca se tocan.
- **Los efectos de un celular de gama alta, al costo de uno de gama media.** El juego les da a los
  celulares rápidos neblina a lo lejos, calles mojadas y brillantes, reflejos en los autos, humo y el
  eco del motor en los túneles; el port los activa en su nivel de detalle recomendado, sin los objetos
  de más que hacen lento al nivel Alto del juego. Además, **antialiasing** y **filtrado anisotrópico**
  opcionales, que ningún celular tuvo en este juego.
- **Los botones de la Switch en el juego.** Las páginas de controles y los tutoriales nombran los
  botones de la Switch en vez del control MOGA para el que se hizo el juego, en los 11 idiomas. Las
  páginas de controles muestran dibujos propios del port con la distribución de botones de la
  Switch: una consola portátil en modo portátil y un control cuando está en el dock.
- **Soporte completo de control.** Maneja con las palancas y los botones, y usa todos los menús con
  un resaltado que mueves con la cruceta, dibujado al estilo del juego. La pantalla táctil sigue
  funcionando.
- **Dirección con giroscopio (opcional).** Inclina la consola o el control como un volante.
- **Vibración.** Un golpe en cada choque, más fuerte si es fuerte, y una vibración mientras usas el
  nitro.
- **Logros.** 37 logros hechos para el port, con sus propios íconos pixelados, en el menú Opciones del
  propio juego: medallas de oro, la lista Most Wanted, derrapes y saltos, derribos, autos y más. El
  progreso que ya tiene tu partida cuenta.
- **Estados guardados.** Pausa una carrera, guárdala en una de seis casillas (con una imagen) y
  vuelve a cargarla cuando quieras, incluso después de cerrar el juego. Nunca tocan tu partida.
- **Tus propias canciones.** Pon archivos MP3 o FLAC en la carpeta `music`: se suman a la lista de
  canciones de las carreras con su artista y título. Los archivos dañados o no compatibles se
  saltan, nunca cierran el juego.
- **Todos los idiomas se leen.** El ruso, el japonés, el coreano y el chino usan las fuentes de la
  propia Switch para las letras que la fuente del juego no tiene.
- **El ícono de tu juego en tu copia.** La primera vez, el port saca el ícono de tu APK y lo pone,
  con el título "NFS Most Wanted 2012", en el `.nro` (y en un forwarder creado después). El `.nro`
  publicado tiene el ícono propio del port: no trae imágenes de EA.
- **Instalación fácil, sin PC.** Copia tu APK y tu OBB (o un solo `.xapk`) en una carpeta: el port
  se prepara solo la primera vez que lo abres, con una pantalla de progreso.
- **A prueba de errores.** Si las librerías quedaron dentro de `lib/armeabi-v7a/`, la carpeta de
  assets en el lugar equivocado o el OBB con otro nombre, el port los mueve a su sitio solo.
- **Más rápido cada vez que lo abres.** El port recuerda qué partes del código del juego ya tradujo
  (la caché JIT, que se conserva al actualizar) y desde entonces las traduce por adelantado: pantallas
  de carga más cortas y menos tirones. Mientras el juego carga, la CPU funciona a 1785 MHz, como hacen
  los juegos oficiales de Switch.
- **Totalmente sin conexión.** Todos los servicios en línea del juego están bloqueados; la carrera,
  los autos y las partidas guardadas funcionan sin internet. El port solo se conecta cuando le pides
  que busque una actualización.
- **Tu partida en un solo archivo** (`save/progress/nfstr_save.sb`): fácil de respaldar, y se
  conserva al actualizar.
- **GAME SETTINGS**, en los menús del propio juego (Options → GAME SETTINGS, o X en la página
  SETTINGS del juego, también en el menú de pausa), cuatro categorías que cambias con L / R: gráficos
  (nivel de detalle, efectos de celulares, resolución 3D, antialiasing, filtrado anisotrópico),
  rendimiento (límite de FPS, VSync, relojes de CPU / GPU / memoria, el impulso al cargar, contador de
  FPS), controles y sonido (inclinación para girar, vibración, volumen, tus canciones, avisos de
  logros) y actualizaciones. Los cambios se guardan al momento y la mayoría se aplica mientras juegas.
- **Menú de depuración** (ZL + ZR + Menos) para la parte técnica: la API gráfica, GL en su propio
  núcleo, el acceso directo a la memoria e información en vivo (relojes, temperaturas, batería, tiempos
  de carga).
- **Tres cierres inesperados del juego original, corregidos** en el port.

## Qué necesitas

| | Qué |
|---|---|
| **Consola** | Una Nintendo Switch, Switch OLED o Switch Lite con [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) y el Homebrew Menu. Usa emuMMC y guarda un respaldo de tu tarjeta SD. |
| **Juego** | Tu propio *Need for Speed Most Wanted* para Android, versión **1.3.128**: el APK con la versión de 32 bits (`lib/armeabi-v7a`) y el OBB `main.1003128.com.ea.games.nfs13_row.obb` (unos 650 MB). También sirve un solo archivo `.xapk` con los dos. |
| **Tarjeta SD** | Alrededor de 1 GB libre. |
| **PC** | No hace falta. |

## Cómo instalar

> [!TIP]
> **¿Es tu primera vez con homebrew en la Switch?** Primero prepara tu consola con firmware
> modificado (Atmosphère) y el Homebrew Menu: la guía de la comunidad
> [switch.hacks.guide](https://switch.hacks.guide/) (en inglés) lo explica paso a paso. ¿No sabes qué
> es un APK, un OBB o el emuMMC? Mira el [glosario](docs/INSTALL.es.md#glosario).

<img src="docs/images/install-steps.es.png" alt="Instalar en 4 pasos: descarga el zip, copia la carpeta switch a la SD, agrega tu APK y tu OBB a la carpeta game, abre con R + cualquier juego" width="100%">

1. **Descarga.** En la página de [Releases](../../releases), en la sección **Assets**,
   descarga `NFSMostWanted2012-0.4.0.zip` (no los archivos `.nro` ni `-symbols.elf`, ni "Source
   code", que es solo para desarrolladores) y descomprímelo en tu computadora.
2. **Copia a la SD.** Copia la carpeta `switch` del zip a la raíz de tu tarjeta SD.
3. **Agrega tu juego.** Copia tu APK y tu OBB en `switch/NFSMostWanted2012/game/`. No los
   descomprimas ni les cambies el nombre. Si tu copia es un solo archivo `.xapk`, copia solo ese.
   ¿Todavía no los tienes como archivos? Aquí está
   [cómo sacarlos de tu propio teléfono](docs/INSTALL.es.md#sacar-los-archivos-de-tu-propio-teléfono).
4. **Juega.** Mantén presionado **R** mientras abres cualquier juego para entrar al Homebrew Menu y
   elige **NFS Most Wanted 2012 Loader**. La primera vez, el port prepara el juego a partir de tu APK
   (unos segundos, o cerca de un minuto con un `.xapk`). Presiona **A** y a correr.

> [!WARNING]
> Abre siempre el Homebrew Menu con **R + un juego** (modo title takeover). Desde el Álbum, el
> homebrew solo recibe unos 440 MB de memoria, y no le alcanza al juego.

<details>
<summary><b>Así queda la carpeta después de la primera vez</b></summary>

```
sd:/switch/NFSMostWanted2012/
├── NFSMostWanted2012.nro         el port (el mismo nombre en todas las versiones)
├── README.txt                    la guía del jugador (en inglés)
├── LICENSES.txt                  componentes de código abierto y sus licencias
├── game/                         TUS archivos del juego (nunca los compartas)
│   ├── main.1003128.com.ea.games.nfs13_row.obb   el OBB, sin cambios
│   ├── <tu APK>.apk              se puede borrar después de la primera vez
│   ├── lib/                      las 5 librerías del juego, sacadas del APK
│   └── assets/                   los assets del APK, sacados del APK
├── save/                         TU progreso: respalda esta carpeta
│   ├── progress/                 tu carrera: dinero, reputación, autos, eventos
│   ├── settings/                 los ajustes del propio juego (idioma, ...)
│   ├── states/                   tus estados guardados
│   └── achievements.txt          tus logros
├── music/                        TUS canciones para las carreras (MP3, FLAC), si agregas alguna
├── cache/                        código traducido y shaders compilados: cargas más rápidas (se puede borrar)
├── logs/                         log.txt y los de las dos veces anteriores: adjúntalos al reportar un error
└── settings.ini                  los ajustes del port (también se cambian en GAME SETTINGS)
```

</details>

La [guía de instalación completa](docs/INSTALL.es.md) explica cómo actualizar, cómo hacer respaldos,
el script opcional para PC y la [solución de problemas](docs/INSTALL.es.md#solución-de-problemas).

### Actualizar

**Desde la 0.4.0, dentro del juego:** abre **Options → GAME SETTINGS**, ve a **UPDATES** con
**L / R** y presiona **A** en *Check for updates* (*Buscar actualizaciones* con el juego en español). Si hay una versión más nueva, muestra sus
novedades; **A** la descarga y la instala (con una barra de progreso, y verifica que el archivo sea el
de la versión publicada) y **A** otra vez reinicia el port con ella. Solo se reemplaza el `.nro`, el
anterior se guarda como `NFSMostWanted2012.nro.old`, y tus partidas y ajustes se conservan. La consola
tiene que estar conectada a internet.

**A mano** (y para llegar a la 0.4.0, porque la 0.3.2 y anteriores no tienen actualizador): copia la
carpeta `switch` de la nueva versión encima de la anterior. `game/`, `save/` y tus ajustes se
conservan. La primera vez, la 0.4.0 ordena sola una carpeta anterior (mueve el log a `logs/`, y borra
el `.nro` viejo con número de versión y la copia `source/`). Un forwarder hecho para la 0.3.2 o
anteriores hay que hacerlo una vez más; desde la 0.4.0 el `.nro` conserva su nombre, así que los
forwarders siguen funcionando después de actualizar.

## Controles

**Manejo**: el port le presenta al juego un control MOGA Pro, que soporta de forma nativa. Desde la
0.3.0 las páginas de controles y los tutoriales del juego muestran los botones de la Switch (+ y − en
vez de Start y Select).

En el juego, **CONTROLS** en el menú de pausa los muestra, con un dibujo que corresponde a cómo
juegas: una consola portátil en modo portátil y un control en el dock (cambia al poner o sacar la
consola del dock).

<table>
  <tr>
    <td width="50%"><img src="docs/images/screenshots/controls-handheld-game.jpg" alt="Página de controles del juego en modo portátil, con el dibujo de una consola portátil"></td>
    <td width="50%"><img src="docs/images/screenshots/controls-docked-game.jpg" alt="Página de controles del juego en el dock, con el dibujo de un control"></td>
  </tr>
  <tr>
    <td align="center"><sub>Controles del juego, modo portátil</sub></td>
    <td align="center"><sub>Controles del juego, en el dock</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/controls-handheld-menu.jpg" alt="Página de controles de los menús en modo portátil"></td>
    <td><img src="docs/images/screenshots/controls-docked-menu.jpg" alt="Página de controles de los menús en el dock"></td>
  </tr>
  <tr>
    <td align="center"><sub>Controles de los menús, modo portátil</sub></td>
    <td align="center"><sub>Controles de los menús, en el dock</sub></td>
  </tr>
</table>

<sub>Los dibujos son propios del port, con la distribución de botones de la Switch: parecidos a una
Switch, pero no iguales, a propósito ([por qué](#preguntas-frecuentes)).</sub>

| Switch | Juego |
|---|---|
| Palanca izquierda | Girar |
| A | Derrapar |
| L, o palanca derecha hacia abajo | Frenar / reversa |
| R, o palanca derecha hacia arriba | Nitro |
| + | Pausa |

**Menús**

| Switch | Juego |
|---|---|
| Cruceta / palanca izquierda | Mover el resaltado (en el borde de una lista: desplazarla) |
| A | Presionar el botón resaltado |
| B | Atrás |
| L / R, luego A | Elegir una página en la barra de menú inferior |
| Palanca derecha | Arrastrar como con el dedo: desplazar listas, mover el mapa |
| + | EasyDrive (empezar el siguiente evento) en el mapa |
| Pantalla táctil | Funciona como en un teléfono |

**Giroscopio**: en el juego, *Options > Controls > TILT TO STEER*. Con la consola derecha vas en línea
recta; unos 30° de inclinación es el giro máximo. Todos los botones siguen funcionando.<br>
**GAME SETTINGS**: *Options > GAME SETTINGS*, o **X** en la página SETTINGS del juego (en una carrera:
pausa > SETTINGS > **X**); **L / R** cambian de categoría. Los cambios se guardan al momento en
`settings.ini`.<br>
**Menú de depuración** (ajustes técnicos e información en vivo): mantén **ZL + ZR** y presiona **Menos**.

## Estado

> [!NOTE]
> **Experimental.** Todo el juego funciona en la Switch, pero esta es una versión temprana. Respalda
> tu tarjeta SD y usa emuMMC.

| Parte | Estado |
|---|---|
| Carrera, competencias, garaje y autos | ✅ Funciona |
| Todos los menús con el control, pantalla táctil | ✅ Funciona |
| Música y efectos de sonido | ✅ Funciona |
| Partidas guardadas (se conservan al actualizar) | ✅ Funciona |
| 720p portátil / 1080p en el dock | ✅ Funciona |
| Conectar o sacar del dock mientras juegas | 🧪 Nuevo en la 0.3.0: la resolución cambia al momento. Se agradecen comentarios |
| FPS | ⚠️ Todavía en ajuste en consola real: el juego apunta a 30 FPS, y en carreras con mucha acción puede bajar de eso con los relojes de fábrica. deko3d (0.4.0) le quita a la CPU el trabajo del driver gráfico, y el reloj de CPU Auto lo sube solo mientras el juego lo necesita. La 0.2.6 y la 0.2.7 quitan las causas principales de los tirones cortos encontradas hasta ahora. |
| Cargas | ✅ Más rápidas desde la 0.2.7, sobre todo desde la segunda vez que lo abres (la caché JIT). 🧪 La 0.3.1 agrega el impulso de CPU al cargar: aún sin medir en una consola |
| Efectos de celulares, antialiasing, filtrado anisotrópico | 🧪 Nuevo en la 0.3.1: funciona en la versión de prueba para PC, aún sin probar en una consola |
| Vibración | 🧪 Nuevo en la 0.3.2: los choques, comprobados en la versión de prueba para PC; falta confirmar cómo se siente en cada control |
| Los 11 idiomas (también ruso, japonés, coreano y chino) | ✅ Se leen desde la 0.3.2, confirmado en una Switch Lite |
| El ícono y el título del juego en tu copia | ✅ Nuevo en la 0.3.2, confirmado en una Switch Lite |
| Jugar en el dock durante muchos eventos | 🧪 La 0.4.0 corrige la causa real del mapa que dejaba de cargar después de unos eventos ([#1](../../issues/1)), medida en la PC reproduciendo una sesión en el dock con el mismo asignador de memoria de la Switch: falta confirmarlo en una consola en el dock |
| Logros | 🧪 Nuevo en la 0.4.0: funciona en la versión de prueba para PC |
| Estados guardados | 🧪 Nuevo en la 0.4.0: funciona en la versión de prueba para PC, también después de cerrar y volver a abrir el juego |
| Tus propias canciones (MP3, FLAC) | 🧪 Nuevo en la 0.4.0: funciona en la versión de prueba para PC |
| Gráficos con deko3d | 🧪 Nuevo en la 0.4.0: todos los shaders del juego que vio la versión de prueba para PC compilan para deko3d, pero deko3d solo funciona en una consola y todavía no está confirmado en una. Si falla, el port vuelve solo a OpenGL (o mantén **ZL** al abrirlo) |
| Actualizaciones desde el juego | 🧪 Nuevo en la 0.4.0: probado de punta a punta en la PC contra un servidor local (buscar, descargar, SHA-256, instalar, reiniciar; un archivo incorrecto no cambia nada). La parte de red de la Switch es la del port de Spider-Man 2 |
| Reloj de CPU Auto | 🧪 Nuevo en la 0.4.0: comprobado con escenas simuladas en la PC; falta confirmar en consola qué relojes elige (cada cambio queda en el log) |
| Menú GAME SETTINGS | 🧪 Nuevo en la 0.4.0: cada ajuste comprobado en la versión de prueba para PC (desde Options y desde el menú de pausa en una carrera); los relojes de la Switch solo cambian en una consola |
| Giroscopio, relojes personalizados | 🧪 Nuevo, aún sin confirmar en muchas consolas: se agradecen comentarios |
| Funciones en línea (Autolog, clasificaciones, cuenta EA, tienda) | ❌ No disponibles: el port no usa internet a propósito |

**Problemas conocidos**
- La primerísima versión de prueba congeló una consola una vez (no se sabe la causa; las versiones
  siguientes no lo han hecho en las pruebas hasta ahora).

En el [registro de cambios](CHANGELOG.md) (en inglés) está lo que cambió en cada versión.

## Se buscan testers

El port se prueba en una versión para PC que ejecuta el mismo código del juego, y en algunas
consolas. Los reportes de más consolas son los que más ayudan, en español o en inglés, con el
los logs de la carpeta `logs/` del port:

| Qué | Cómo ayudar |
|---|---|
| 🔌 **Poner y sacar del dock mientras juegas** (nuevo en la 0.3.0) | En una Switch o Switch OLED, pon la consola en el dock y sácala durante una carrera y en los menús. ¿La imagen se ve bien? |
| ⏱️ **Tiempos de carga** (nuevo en la 0.3.1) | La CPU ahora funciona a 1785 MHz mientras el juego carga. `logs/log.txt` tiene una línea `loading screen: ... s` por cada pantalla de carga: ¿cuánto duran las tuyas? |
| ✨ **Antialiasing y efectos de celulares** (nuevo en la 0.3.1) | Activa el antialiasing (GAME SETTINGS → GRAPHICS) y juega un poco, en portátil y en el dock si puedes: ¿los FPS se mantienen en 30? |
| 🗺️ **En el dock, varios eventos** (corregido en la 0.4.0) | En el dock, juega cuatro o cinco eventos seguidos y vuelve al mapa entre ellos: ¿el mapa sigue cargando? Cada línea `perf:` de `logs/log.txt` ahora muestra la memoria propia del port (`host heap ...`). |
| 💾 **Estados guardados** (nuevo en la 0.4.0) | En una carrera, guarda en una casilla, sigue manejando y luego cárgala: ¿todo vuelve a estar donde estaba? ¿Se sigue cargando después de cerrar y volver a abrir el juego? |
| 🎵 **Tus propias canciones** (nuevo en la 0.4.0) | Pon algunos archivos MP3 o FLAC en la carpeta `music`: ¿suenan en las carreras, con el artista y el título correctos? |
| 🏆 **Logros** (nuevo en la 0.4.0) | Juega algunos eventos y abre Opciones → LOGROS: ¿se desbloquean los que ganaste? |
| 📳 **Vibración** (nuevo en la 0.3.2) | Choca contra una pared y luego usa el nitro: ¿el control vibra, y se siente bien (portátil, Joy-Con, Pro Controller)? |
| 🎨 **deko3d** (nuevo en la 0.4.0) | ¿El juego se ve bien y funciona con deko3d (menú de depuración → INFORMATION → Graphics)? Si una vez falla, la siguiente usa OpenGL sola: manda `logs/previous-log.txt` de la vez que falló. |
| ⬆️ **Actualizaciones** (nuevo en la 0.4.0) | Cuando salga una versión más nueva: ¿GAME SETTINGS → UPDATES la encuentra, la descarga y reinicia con ella? |
| ⚙️ **GAME SETTINGS** (nuevo en la 0.4.0) | Ábrelo desde Options y desde el menú de pausa (SETTINGS y luego X): ¿cada ajuste cambia lo que dice, y se mantiene al reiniciar? |
| 🏎️ **FPS** | Activa el contador de FPS (GAME SETTINGS → PERFORMANCE) y juega algunas carreras con el reloj de CPU en Auto. Las líneas `perf:` de `logs/log.txt` dicen qué limita los FPS, y las líneas `CPU clock auto` qué reloj necesitó. |
| 🪟 **Reflejos** | Si las ventanas de los edificios se ven mal en tu consola, una foto ayuda. |
| 🌍 **Idiomas** | Si un texto todavía dice MOGA, o el + y el − se ven mal en tu idioma, una captura ayuda. |

Abre un [issue](../../issues/new/choose): el formulario pide todo lo necesario.

## Preguntas frecuentes

<details>
<summary><b>¿Es un emulador?</b></summary>

**De la CPU, sí; de todo lo demás, no.**

El juego es un programa ARM de 32 bits (`armeabi-v7a`). El procesador de la Switch puede ejecutar
código ARM de 32 bits, pero solo en un programa que sea de 32 bits de principio a fin, y el homebrew
de Switch es solo de 64 bits: el Homebrew Menu, libnx y el driver gráfico Mesa sobre los que está
hecho el port no existen en 32 bits. Por eso el port ejecuta el código del juego con
[Dynarmic](https://github.com/azahar-emu/dynarmic), el recompilador de CPU de los emuladores de 3DS.
Cada parte del código del juego se traduce una vez al código ARM de 64 bits de la Switch, la primera
vez que se ejecuta, y después la Switch ejecuta esa traducción directamente. Es la misma técnica que
usa un emulador para su CPU, y es la única parte del port que funciona como uno. La caché JIT
recuerda lo que ya se tradujo, así que las siguientes veces se hace por adelantado.

Nada más se emula. No hay un teléfono ni un sistema Android debajo, ni una GPU emulada: el port carga
él mismo las librerías del juego, y lo que el juego le pide a Android (archivos, OpenGL ES, sonido,
controles, su parte de Java) lo responde el propio código del port para la Switch. Las llamadas
gráficas del juego van directo al driver de la GPU de la Switch. Más detalles en
[cómo funciona](docs/TECHNICAL.md) (en inglés).
</details>

<details>
<summary><b>¿Es el port de Need for Speed: Most Wanted (2005)?</b></summary>

No. Ese es otro juego y otro proyecto: [nfsmw-nx](https://github.com/StevensND/nfsmw-nx). Este es el
juego de 2012 (su versión Android). Puedes tener los dos instalados a la vez.
</details>

<details>
<summary><b>¿Funciona con la versión de PC, PS3, Xbox 360 o Wii U de Most Wanted (2012)?</b></summary>

No. Esos son otros programas: la versión de Criterion para PC, PlayStation 3, Xbox 360 y PS Vita, y
*Most Wanted U* para Wii U. Este port ejecuta la versión **Android**, el juego para móviles hecho por
Firemonkeys, y solo funciona con su APK y su OBB (versión 1.3.128).
</details>

<details>
<summary><b>¿De dónde saco los archivos del juego?</b></summary>

De tu propia copia del juego. Este proyecto no puede ayudarte con eso, y los issues que pidan
archivos del juego se cerrarán.
</details>

<details>
<summary><b>¿Qué versión del juego funciona?</b></summary>

La versión **1.3.128** (paquete `com.ea.games.nfs13_row`), con las librerías de 32 bits
(`lib/armeabi-v7a`) dentro del APK. Los APK que solo traen la versión de 64 bits (`arm64-v8a`) no
funcionan: el port te lo dice la primera vez que lo abres.
</details>

<details>
<summary><b>¿El port se conecta a internet? ¿Me pueden banear?</b></summary>

El port nunca se conecta a internet: todas las funciones en línea del juego están bloqueadas, y ni
siquiera inicia el servicio de red de la consola. Para usar cualquier homebrew hace falta un
firmware modificado, lo que va contra las condiciones de Nintendo y puede hacer que una consola
quede baneada de los servicios en línea de Nintendo. Lo habitual es usar el homebrew en un emuMMC y
mantener un respaldo de tu tarjeta SD.
</details>

<details>
<summary><b>¿Dónde está mi partida y cómo la respaldo?</b></summary>

Toda tu carrera (dinero, reputación y rango Most Wanted, autos, eventos) es un solo archivo:
`switch/NFSMostWanted2012/save/progress/nfstr_save.sb`. Cópialo a un lugar seguro de vez en cuando.
</details>

<details>
<summary><b>¿Por qué los dibujos del control se parecen a una Switch, pero no son iguales?</b></summary>

Porque la forma y el aspecto de la Switch y de sus controles son un diseño propio de Nintendo, y
este proyecto no copia imágenes ni diseños de Nintendo (ni de EA). El port solo incluye lo que hizo
él mismo, y unos dibujos que copiaran la consola pondrían el proyecto en riesgo.

Por eso los dibujos de las páginas de controles son originales, al estilo del juego. Lo que importa
para jugar es igual que en tu Switch: cada botón está donde está en la consola (X arriba, Y a la
izquierda, A a la derecha, B abajo, − y + arriba, L y R en el borde superior), y las líneas del juego
apuntan al botón correcto. El dibujo también sigue cómo juegas: una consola portátil en modo
portátil y un control cuando está en el dock.
</details>

<details>
<summary><b>¿El Homebrew Menu puede mostrar el ícono real del juego?</b></summary>

Sí, en tu propia copia, solo desde la 0.3.2: la primera vez, el port saca el ícono de tu APK y lo
pone, con el título "NFS Most Wanted 2012", en el `.nro`. Si usas un forwarder, créalo después de esa
primera vez, y otra vez después de cada actualización (cada versión tiene su propio `.nro`). El `.nro`
publicado nunca trae imágenes de EA. El script opcional `prepare_sd.py` hace lo mismo en una PC con
`--nro` (está en la [guía de instalación](docs/INSTALL.es.md#opcional-el-script-para-pc)).
</details>

<details>
<summary><b>¿Puedo agregar mi propia música?</b></summary>

Sí, desde la 0.4.0. Crea una carpeta llamada `music` en la carpeta del port
(`switch/NFSMostWanted2012/music/`) y copia ahí archivos MP3 o FLAC; también pueden ir en
subcarpetas. La próxima vez que abras el juego se suman a la lista de canciones de las carreras y
aparecen en el recuadro de canción del menú de pausa con su artista y título, sacados de las
etiquetas del archivo o de un nombre como `Artista - Título.mp3`. En GAME SETTINGS (Options → GAME SETTINGS),
CONTROLS & SOUND, *Your songs* elige si suenan **junto con** las del juego (lo
predeterminado), **en su lugar** o nunca. Los archivos que en realidad no son MP3 ni FLAC, o que
están dañados o cortados, se saltan, y el log dice por qué. Usa solo música que tengas derecho a
usar.
</details>

<details>
<summary><b>¿Cómo funcionan los estados guardados? ¿Reemplazan mi partida?</b></summary>

No: nunca tocan tu partida. En una carrera, pausa y elige **ESTADOS**: **X** guarda la carrera tal
como está en la casilla elegida (con una imagen), **A** la carga y **Y** la borra (pulsa dos veces).
Un estado devuelve los autos de los corredores, tu nitro y el reloj de la carrera, y solo se carga en
el evento en el que se guardó. Las seis casillas son archivos en `states/`, que se conservan al
cerrar el juego o al actualizar el port.
</details>

<details>
<summary><b>El juego va lento. ¿Qué puedo hacer?</b></summary>

Abre GAME SETTINGS (Options → GAME SETTINGS), PERFORMANCE, y activa el contador de FPS. Subir el reloj de la CPU es
lo que más ayuda; además, el log dice cada 10 segundos qué está frenando los FPS. Compartir esas
líneas `perf:` en un issue ayuda a mejorar el port.
</details>

<details>
<summary><b>El sonido cruje. ¿Qué puedo hacer?</b></summary>

El juego mezcla su sonido tan fuerte que los momentos fuertes se cortan, y eso suena como un
crujido. Desde la 0.2.6 el port baja la mezcla al 70% por defecto; puedes cambiarlo en *Sound volume*
(volumen del sonido) en GAME SETTINGS, CONTROLS & SOUND. Sube el volumen de la consola en su
lugar. Si el sonido se entrecorta o se detiene un momento, repórtalo con el log (`logs/log.txt`): ahí se cuentan
esos cortes ("dropouts").
</details>

<details>
<summary><b>El juego se cierra justo después de abrirlo. ¿Qué puedo hacer?</b></summary>

Primero actualiza a la 0.2.8 o posterior: corrige un cierre al abrirlo que pasaba en algunas
consolas. Si sigue cerrándose, mira el final de `logs/log.txt` en la carpeta del port. Desde la 0.2.8 dice qué pasó: una sección
`CRASH` cuando el port se cerró por un error, o una línea marcada `E/` cuando algo anda mal con
tus archivos. Si el port dice *"A game file is damaged"* (un archivo del juego está dañado), ya
borró ese archivo: vuelve a poner tu APK en `game/` y ábrelo otra vez, y saca una copia nueva de
ahí. Revisa también que abras el Homebrew Menu con **R + un juego**. Si sigue cerrándose, abre un
issue con `logs/log.txt` (y, si hay uno, el archivo más nuevo de `sd:/atmosphere/crash_reports/`).
</details>

<details>
<summary><b>¿Cómo reporto un error?</b></summary>

Abre un [issue](../../issues/new/choose) y adjunta `logs/log.txt` de la carpeta del port. Ahí está lo que
pasó la última vez que lo abriste, y nunca contiene archivos del juego.
</details>

## Cómo funciona

El juego de Android es un programa ARM de 32 bits, y el homebrew de Switch solo funciona como
programas de 64 bits. El port:

1. **Recompila el código del juego** con [Dynarmic](https://github.com/azahar-emu/dynarmic), el
   recompilador de CPU que usan los emuladores de 3DS (la única parte emulada del port), adaptado a
   las reglas de memoria de la Switch.
2. **Carga él mismo las cinco librerías `.so` del juego** y las conecta con reemplazos nativos de
   todo lo que usan: unas 330 funciones de libc, matemáticas e hilos, OpenGL ES 2.0 y APIs de Android.
3. **Hace el papel de la parte Java**: un JNI simulado con las clases Java del juego (actividad,
   bucle principal, assets, control MOGA, audio FMOD, dibujo de texto) reescritas en C++.
4. **Lleva el ciclo de vida de Android** igual que la app real, cuadro por cuadro, con las llamadas
   gráficas del juego en su propio núcleo de CPU.

Más detalles en [docs/TECHNICAL.md](docs/TECHNICAL.md) (en inglés).

## Compilar desde el código fuente

Necesitas [devkitPro](https://devkitpro.org/wiki/Getting_Started) con `switch-dev`, `switch-mesa`,
`switch-libdrm_nouveau` y `deko3d`, CMake 3.16 o superior y los headers de Boost, y libuam, el
compilador de shaders de deko3d, que se compila una vez con `tools/build_libuam.sh` (necesita meson,
ninja, bison, flex y mako de Python). Luego:

```sh
bash tools/build_libuam.sh
cmake -B build-switch -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-switch -j
```

El resultado es `build-switch/NFSMostWanted2012.nro`. Los detalles están en
[docs/BUILDING.md](docs/BUILDING.md) (en inglés).

## Más de SantiBros

Otros proyectos homebrew gratuitos para Nintendo Switch del mismo autor:

- 🕷️ **[Spider-Man 2 (Xbox, 2004)](https://github.com/SantiBros/SpiderMan2-2004-NX/blob/main/README.es.md)**: balancéate por Nueva York en modo Original o Remaster, con modo foto y logros
- 🎸 **[Pepperland NX: The Beatles: Rock Band (Xbox 360)](https://github.com/SantiBros/Pepperland-NX/blob/main/README.es.md)**: guitarra y bajo en el control, mi primer port en llegar a la 1.0
- 🃏 **[Compendium](https://github.com/SantiBros/Compendium-NX/blob/main/README.es.md)**: un gestor de mods de Persona 5 Royal que arma el CPK del juego en la consola, sin PC

Todos en [mi perfil de GitHub](https://github.com/SantiBros).

## Apoyo

Si te gusta este port, puedes apoyar mi trabajo en Ko-fi. ¡Me ayuda a seguir actualizando mis ports y crear nuevos!

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/S4I32A0WMU)

## Créditos

Gracias a quienes hicieron posible este proyecto:

- **Electronic Arts** y **Firemonkeys Studios**, que hicieron el juego. Apoya el original.
- [**Dynarmic**](https://github.com/azahar-emu/dynarmic) de merryhime y colaboradores, con oaknut,
  mcl, fmt, robin-map y Boost.
- [**libnx**](https://github.com/switchbrew/libnx) y la comunidad switchbrew,
  [**devkitPro**](https://devkitpro.org) (devkitA64, switch-tools, switch-mesa) y
  [**Atmosphère**](https://github.com/Atmosphere-NX/Atmosphere).
- [**deko3d**](https://github.com/devkitPro/deko3d) de fincs y devkitPro, la API gráfica de la
  Switch con la que el port dibuja desde la 0.4.0, y **UAM**, el compilador de shaders de fincs para
  ella, como la librería [**libuam**](https://github.com/averne/libuam) de averne, que compila los
  shaders del juego en la consola.
- [**Mesa**](https://mesa3d.org) y **libdrm_nouveau**, para OpenGL ES en la GPU de la Switch, la API
  gráfica de respaldo (UAM también está hecho sobre el compilador GLSL de Mesa y el generador de
  código de nouveau).
- [**zlib**](https://zlib.net) (su `inffast.c`, adaptado) para leer los datos del juego de forma nativa.
- [**stb**](https://github.com/nothings/stb) de Sean Barrett (dibujo de texto, descompresión del APK, el ícono de tu APK).
- **Barlow Condensed** de Jeremy Tribby (licencia SIL Open Font), usada en el banner, el ícono y los
  banners de los logros de la comunidad.
- La capa GL sobre deko3d y el actualizador del juego están adaptados del propio
  [port de Spider-Man 2 (Xbox)](https://github.com/SantiBros/SpiderMan2-2004-NX) de SantiBros, y el
  actualizador sigue también a su [port de Pepperland](https://github.com/SantiBros/Pepperland-NX)
  (los dos con licencia MIT, como este).

La lista completa con licencias está en [THIRD_PARTY.md](THIRD_PARTY.md).

## Licencia

El código propio del port (`src/`, `tools/`, `res/`, `patches/`) está bajo la
[licencia MIT](LICENSE). El código de terceros incluido mantiene sus propias licencias
([THIRD_PARTY.md](THIRD_PARTY.md)). El juego no está incluido y esta licencia no lo cubre de ninguna
manera.

## Aviso legal

Este es un proyecto no oficial hecho por fans. No está afiliado, respaldado ni patrocinado por
Electronic Arts Inc., Firemonkeys Studios ni Nintendo. *Need for Speed* y *Most Wanted* son marcas
de Electronic Arts Inc.; Nintendo Switch es una marca de Nintendo. Aquí no se distribuye ningún
código ni dato del juego: necesitas tu propia copia.

Usar homebrew requiere un firmware modificado, lo que va contra las condiciones de servicio de
Nintendo y puede hacer que una consola quede baneada de los servicios en línea; esa decisión es
tuya. El software se ofrece tal cual, sin garantía (ver [LICENSE](LICENSE)).

---

<div align="center">

Un proyecto de **SantiBros** · Si te gusta, dale una estrella ⭐ al repositorio y compártelo

</div>
