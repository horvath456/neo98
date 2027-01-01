// SPDX-License-Identifier: GPL-2.0-or-later
// The texts of the Mac menu bar, its dialogs, the setup assistant and the
// settings window in the language of the Mac. The English text is the key, so a text without a
// translation stays English. The host's log is always English.
#pragma once
#import <Foundation/Foundation.h>
#include <cstdlib>
#include <cstring>
#include <string>

namespace HostText
{
// %@ stands for one name or number; Tr finds the text around it. A text with
// more of them is a format: Tr goes around the format, not around the result.
inline NSDictionary<NSString *, NSString *> *SpanishTexts()
{
    static NSDictionary<NSString *, NSString *> *const texts = @{
        @"About Neo98" :
            @"Acerca de Neo98",
        @"Check for updates …" :
            @"Buscar actualizaciones…",
        @"Checking for updates …" :
            @"Buscando actualizaciones…",
        @"Install Neo98 %@ …" :
            @"Instalar Neo98 %@…",
        @"Download Neo98 %@ …" :
            @"Descargar Neo98 %@…",
        @"Install updates automatically" :
            @"Instalar actualizaciones automáticamente",
        @"Neo98 asks GitHub once a day for a new version and installs it the next time it starts." :
            @"Neo98 consulta GitHub una vez al día y, si hay una versión nueva, la instala la próxima vez que se inicia.",
        @"Settings …" :
            @"Configuración…",
        @"Quit Neo98" :
            @"Salir de Neo98",
        @"File" :
            @"Archivo",
        @"Open program …" :
            @"Abrir programa…",
        @"DOS program settings …" :
            @"Configuración del programa DOS…",
        @"Configure another DOS file …" :
            @"Configurar otro archivo DOS…",
        @"Edit" :
            @"Edición",
        @"Cut" :
            @"Cortar",
        @"Copy" :
            @"Copiar",
        @"Paste" :
            @"Pegar",
        @"Machine" :
            @"Máquina",
        @"Restart" :
            @"Reiniciar",
        @"Restart (guest not responding)" :
            @"Reiniciar (Windows no responde)",
        @"Restart in safe mode" :
            @"Reiniciar en modo a prueba de fallos",
        @"Write crash report" :
            @"Generar informe de fallos",
        @"Pause" :
            @"Pausar",
        @"Pause when Neo98 loses focus" :
            @"Pausar cuando Neo98 pierda el foco",
        @"Save state" :
            @"Guardar estado",
        @"Load latest state" :
            @"Cargar el último estado",
        @"States …" :
            @"Estados…",
        @"States are available only in a game machine." :
            @"Los estados solo están disponibles en una máquina de juego.",
        @"A state is being loaded." :
            @"Se está cargando un estado.",
        @"The game has exited." :
            @"El juego se cerró.",
        @"Cannot save a state while DOS and Windows programs are running together." :
            @"No se puede guardar un estado mientras se ejecutan a la vez programas de DOS y de Windows.",
        @"Release mouse (Ctrl+Option)" :
            @"Liberar el mouse (Ctrl+Option)",
        @"Mouse released (click the window to capture it)" :
            @"Mouse liberado (haz clic en la ventana para capturarlo)",
        @"Send Ctrl+Alt+Delete" :
            @"Enviar Ctrl+Alt+Supr",
        @"Send key" :
            @"Enviar tecla",
        @"Ctrl+Break" :
            @"Ctrl+Interrumpir",
        @"Insert" :
            @"Insertar",
        @"Scroll Lock" :
            @"Bloqueo de desplazamiento",
        @"Mount ISO, CUE, NRG or folder as CD-ROM …" :
            @"Montar ISO, CUE, NRG o carpeta como CD-ROM…",
        @"Eject CD-ROM" :
            @"Expulsar CD-ROM",
        @"No CD-ROM mounted" :
            @"No hay ningún CD-ROM montado",
        @"Choose drive D: …" :
            @"Elegir la unidad D:…",
        @"D: not mounted" :
            @"D: sin montar",
        @"MIDI instruments" :
            @"Instrumentos MIDI",
        @"Built-in tones" :
            @"Tonos integrados",
        @"Included SoundFont (TimGM6mb)" :
            @"SoundFont incluido (TimGM6mb)",
        @"Choose SoundFont …" :
            @"Elegir SoundFont…",
        @"Choose a SoundFont (SF2) for MIDI music" :
            @"Elija un SoundFont (SF2) para la música MIDI",
        @"Instruments" :
            @"Instrumentos",
        @"Extra sounds for a song (optional)" :
            @"Sonidos adicionales para una pieza (opcional)",
        @"None" :
            @"Ninguno",
        @"Choose extra SoundFont …" :
            @"Elegir SoundFont adicional…",
        @"Choose a SoundFont (SF2) with extra sounds for a song" :
            @"Elija un SoundFont (SF2) con sonidos adicionales para una pieza",
        @"Only for music that comes with a small SoundFont of its own. Instructions for a Sound Blaster AWE32 or AWE64 call this User Bank 1." :
            @"Solo para música que trae un pequeño SoundFont propio. Las instrucciones de una Sound Blaster AWE32 o AWE64 lo llaman banco de usuario 1.",
        @"Serial ports" :
            @"Puertos serie",
        @"disconnected" :
            @"desconectado",
        @"Microphone in Windows" :
            @"Micrófono en Windows",
        @"Windows programs record through your Mac's microphone. macOS asks for permission on first use." :
            @"Los programas de Windows graban con el micrófono del Mac. macOS pide permiso la primera vez.",
        @"Network" :
            @"Red",
        @"Internet connected" :
            @"Internet conectado",
        @"Allow LAN connections" :
            @"Permitir conexiones de la red local",
        @"Applies to newly opened game ports. Restart running game servers." :
            @"Se aplica a los puertos de juego que se abran desde ahora. Reinicia los servidores de juego en ejecución.",
        @"Wi-Fi in Windows" :
            @"Wi-Fi en Windows",
        @"Windows shows your Mac's Wi-Fi in the system tray and lets you select networks." :
            @"Windows muestra el Wi-Fi del Mac junto al reloj y permite elegir redes.",
        @"Network adapter: %@" :
            @"Adaptador de red: %@",
        @"View" :
            @"Ver",
        @"Scale 1x" :
            @"Escala 1x",
        @"Scale 2x" :
            @"Escala 2x",
        @"Refresh rate" :
            @"Frecuencia de actualización",
        @"Same as the monitor (%@ Hz)" :
            @"La misma que la del monitor (%@ Hz)",
        @"Fullscreen" :
            @"Pantalla completa",
        @"Keep full screen below the notch" :
            @"Pantalla completa por debajo de la muesca",
        @"Leaves the strip beside the camera black, so the notch covers nothing of Windows." :
            @"Deja en negro la franja junto a la cámara, para que la muesca no tape nada de Windows.",
        @"Seamless" :
            @"Modo integrado",
        @"Taskbar in seamless mode" :
            @"Barra de tareas en el modo integrado",
        @"One Mac window per guest window" :
            @"Una ventana del Mac por cada ventana de Windows",
        @"Show desktop icons" :
            @"Mostrar los iconos del escritorio",
        @"One Dock icon per program" :
            @"Un icono en el Dock por programa",
        @"Mouse wheel scrolls the focused window (Windows 98 behavior)" :
            @"La rueda del mouse desplaza la ventana activa (como en Windows 98)",
        @"Window" :
            @"Ventana",
        @"Minimize" :
            @"Minimizar",
        @"Start menu" :
            @"Menú Inicio",
        @"Windows 98 applications on your Apple silicon Mac." :
            @"Programas de Windows 98 en tu Mac con chip de Apple.",
        @"Choose" :
            @"Elegir",
        @"Cancel" :
            @"Cancelar",
        @"Close" :
            @"Cerrar",
        @"Later" :
            @"Más tarde",
        @"Mount an ISO, CUE, NRG or folder as a CD-ROM" :
            @"Montar una imagen ISO, CUE, NRG o una carpeta como CD-ROM",
        @"Choose a folder for drive D:" :
            @"Elige una carpeta para la unidad D:",
        @"Open a program or document in Windows 98" :
            @"Abrir un programa o documento en Windows 98",
        @"Choose a DOS program or PIF" :
            @"Elige un programa de DOS o un archivo PIF",
        @"Serial port COM%@" :
            @"Puerto serie COM%@",
        @"Connect to a TCP endpoint (tcp:HOST:PORT) or a Mac serial device (/dev/cu.NAME). The connection opens when a program opens the port." :
            @"Conecta el puerto con una dirección TCP (tcp:HOST:PUERTO) o un dispositivo serie del Mac (/dev/cu.NOMBRE). La conexión se abre cuando un programa abre el puerto.",
        @"Apply" :
            @"Aplicar",
        @"Disconnected" :
            @"Desconectado",
        @"Could not run the DOS program" :
            @"No se pudo ejecutar el programa de DOS",
        @"Could not mount CD-ROM" :
            @"No se pudo montar el CD-ROM",
        @"The selected file or folder is inaccessible. The CD was not changed." :
            @"No se puede acceder al archivo o la carpeta. El CD no cambió.",
        @"Another fullscreen app is not supported" :
            @"No se admite otra aplicación en pantalla completa",
        @"Neo98 does not currently support multiple fullscreen games. Exit fullscreen in the running game, then open the other app again." :
            @"Por ahora, Neo98 no admite varios juegos en pantalla completa. Sal de la pantalla completa en el juego abierto y vuelve a abrir la otra aplicación.",
        @"Game machines" :
            @"Máquinas de juego",
        @"New game machine for a program …" :
            @"Nueva máquina de juego para un programa…",
        @"New game machine for the foreground program" :
            @"Nueva máquina de juego para el programa en primer plano",
        @"New game machine for \"%@\" …" :
            @"Nueva máquina de juego para «%@»…",
        @"%@ (running)" :
            @"%@ (en ejecución)",
        @"Program: %@" :
            @"Programa: %@",
        @"1 saved state" :
            @"1 estado guardado",
        @"%@ saved states" :
            @"%@ estados guardados",
        @"Bring to front" :
            @"Traer al frente",
        @"Start" :
            @"Iniciar",
        @"Show in Finder" :
            @"Mostrar en el Finder",
        @"Create desktop launcher" :
            @"Crear acceso directo en el escritorio",
        @"Delete …" :
            @"Eliminar…",
        @"Delete" :
            @"Eliminar",
        @"Ask when opening from Finder" :
            @"Preguntar al abrir desde el Finder",
        @"Choose a program for the game machine" :
            @"Elige un programa para la máquina de juego",
        @"Choose the game's executable on drive C:. The game machine runs only this program and keeps its saved files separate." :
            @"Elige el ejecutable del juego en la unidad C:. La máquina de juego solo ejecuta ese programa y guarda sus archivos por separado.",
        @"Open \"%@\"" :
            @"Abrir «%@»",
        @"Normally, this program runs alongside other Windows 98 programs.\n\nA game machine gives it a separate window, private saves, pause controls and saved states." :
            @"Normalmente, este programa se ejecuta junto a los demás programas de Windows 98.\n\nUna máquina de juego le da una ventana aparte, partidas propias, pausa y estados guardados.",
        @"Open normally" :
            @"Abrir normalmente",
        @"Open as game machine" :
            @"Abrir como máquina de juego",
        @"Do not show this dialog again" :
            @"No volver a preguntar",
        @"Multiple game machines for \"%@\"" :
            @"Hay varias máquinas de juego para «%@»",
        @"Which one should start?" :
            @"¿Cuál quieres iniciar?",
        @"New game machine" :
            @"Nueva máquina de juego",
        @"A separate machine for %@.\n\nIt runs only this program in its own window. It reads the main machine's drive C: and keeps the game's saved files in the game machine." :
            @"Una máquina aparte para %@.\n\nSolo ejecuta este programa, en su propia ventana. Lee la unidad C: de la máquina principal y guarda los archivos del juego en la máquina de juego.",
        @"Game machine name" :
            @"Nombre de la máquina de juego",
        @"Create" :
            @"Crear",
        @"Delete game machine \"%@\"?" :
            @"¿Eliminar la máquina de juego «%@»?",
        @"This deletes its drive C: and everything the game saved there: saves, settings and high scores." :
            @"Se elimina su unidad C: y todo lo que el juego guardó en ella: partidas, configuración y puntuaciones.",
        @"Its saved state will also be deleted." :
            @"También se eliminará su estado guardado.",
        @"Its %@ saved states will also be deleted." :
            @"También se eliminarán sus %@ estados guardados.",
        @"The main machine and the game installed there are unchanged." :
            @"La máquina principal y el juego instalado en ella no cambian.",
        @"Game machine \"%@\" created" :
            @"Máquina de juego «%@» creada",
        @"Game machine not created" :
            @"No se creó la máquina de juego",
        @"Game machine not started" :
            @"No se inició la máquina de juego",
        @"Game machine not deleted" :
            @"No se eliminó la máquina de juego",
        @"Launcher not created" :
            @"No se creó el acceso directo",
        @"No drive letter is available for the program's folder." :
            @"No queda ninguna letra de unidad para la carpeta del programa.",
        @"A game machine requires the game's executable file (.exe or .com)." :
            @"Una máquina de juego necesita el archivo ejecutable del juego (.exe o .com).",
        @"No program is in the foreground." :
            @"No hay ningún programa en primer plano.",
        @"The program must be on one of the machine's drives, such as drive C:." :
            @"El programa debe estar en una unidad de la máquina, como la unidad C:.",
        @"The game machine is still running. Close it first." :
            @"La máquina de juego sigue en ejecución. Ciérrala primero.",
        @"Neo98 %@ is ready" :
            @"Neo98 %@ está listo",
        @"Neo98 %@ is available" :
            @"Neo98 %@ está disponible",
        @"Windows closes and starts again in the new version. Save your work first." :
            @"Windows se cierra y vuelve a iniciarse en la versión nueva. Guarda antes tu trabajo.",
        @"It was not installed yet." :
            @"Todavía no se ha instalado.",
        @"Restart and install" :
            @"Reiniciar e instalar",
        @"Install at the next start" :
            @"Instalar en el próximo inicio",
        @"Open the download page" :
            @"Abrir la página de descarga",
        @"Skip this version" :
            @"Omitir esta versión",
        @"Another Neo98 is running" :
            @"Hay otro Neo98 en ejecución",
        @"Close the other game machines first. The update is installed when Neo98 next starts." :
            @"Cierra primero las otras máquinas de juego. La actualización se instala la próxima vez que se inicie Neo98.",
        @"Updates" :
            @"Actualizaciones",
        @"The update helper of Neo98 did not start." :
            @"El asistente de actualización de Neo98 no se inició.",
        @"Another Neo98 is downloading an update right now." :
            @"Otro Neo98 está descargando una actualización en este momento.",
        @"No update was installed" :
            @"No se instaló ninguna actualización",
        @"Neo98 is up to date" :
            @"Neo98 está actualizado",
        @"Version %@ is the newest one." :
            @"La versión %@ es la más reciente.",
        @"Settings" :
            @"Configuración",
        @"Machine folder" :
            @"Carpeta de la máquina",
        @"Drive C" :
            @"Unidad C",
        @"Drive %@" :
            @"Unidad %@",
        @"no media" :
            @"sin disco",
        @"Scale" :
            @"Escala",
        @"Logs" :
            @"Registros",
        @"Settings file" :
            @"Archivo de configuración",
        @"(none)" :
            @"(ninguna)",
        @"connected" :
            @"conectada",
        @"Change drives, CD-ROM, scale and networking in the menu bar. Settings are saved here. A new machine folder takes effect after restarting the machine." :
            @"Cambia las unidades, el CD-ROM, la escala y la red en la barra de menús. La configuración se guarda aquí. Una carpeta de máquina nueva se aplica al reiniciar la máquina.",
        @"Choose another machine folder …" :
            @"Elegir otra carpeta de máquina…",
        @"Choose another machine folder" :
            @"Elige otra carpeta de máquina",
        @"Machine folder changed" :
            @"Carpeta de la máquina cambiada",
        @"%@ will be drive C: after the next machine restart." :
            @"%@ será la unidad C: cuando se reinicie la máquina.",
        @"This Windows 98 has to be imported first" :
            @"Primero hay que importar este Windows 98",
        @"After restarting, the assistant will offer to copy it into a machine of its own." :
            @"Después de reiniciar, el asistente ofrecerá copiarlo en una máquina propia.",
        @"This folder has no Windows 98 installation" :
            @"Esta carpeta no tiene Windows 98 instalado",
        @"After restarting, the assistant will help you set up Windows in this folder." :
            @"Después de reiniciar, el asistente te ayudará a instalar Windows en esta carpeta.",
        @"Restart now" :
            @"Reiniciar ahora",
        @"Undo" :
            @"Deshacer",
        @"Redo" :
            @"Rehacer",
        @"Select All" :
            @"Seleccionar todo",
        @"Set up Neo98" :
            @"Configurar Neo98",
        @"Install Windows 98" :
            @"Instalar Windows 98",
        @"Import Windows 98" :
            @"Importar Windows 98",
        @"Full Windows 98 SE ISO, ZIP or 7z in English, German, Spanish, French, Dutch or Russian. For an old PC, choose the copy of its drive C: with “Use existing installation…”." :
            @"Windows 98 SE completo (ISO, ZIP o 7z) en español, inglés, alemán, francés, neerlandés o ruso. De un PC antiguo, elige la copia de su unidad C: en «Usar instalación existente…».",
        @"Neo98 copies the installation. The original stays as it is." :
            @"Neo98 copia la instalación. El original no cambia.",
        @"This usually takes 2 to 4 minutes." :
            @"Suele tardar de 2 a 4 minutos.",
        @"On an Intel Mac this can take 15 minutes." :
            @"En un Mac con Intel puede tardar 15 minutos.",
        @"Windows Setup will restart several times." :
            @"El instalador de Windows se reiniciará varias veces.",
        @"Windows 98 SE image, choose a file or drop it here:" :
            @"Imagen de Windows 98 SE: elige un archivo o arrástralo aquí:",
        @"ISO, ZIP or 7z file" :
            @"Archivo ISO, ZIP o 7z",
        @"Choose…" :
            @"Elegir…",
        @"Product key:" :
            @"Clave del producto:",
        @"25-character product key" :
            @"Clave del producto de 25 caracteres",
        @"Install location:" :
            @"Ubicación de la instalación:",
        @"Check again" :
            @"Comprobar",
        @"Open Windows programs with Neo98" :
            @"Abrir los programas de Windows con Neo98",
        @"Use existing installation…" :
            @"Usar instalación existente…",
        @"Quit" :
            @"Salir",
        @"Install" :
            @"Instalar",
        @"Show details" :
            @"Ver detalles",
        @"Hide details" :
            @"Ocultar detalles",
        @"Ready to install." :
            @"Todo listo para instalar.",
        @"Missing: %@" :
            @"Falta: %@",
        @"%@ will open when Windows 98 is ready." :
            @"%@ se abrirá cuando Windows 98 esté listo.",
        @"Choose a Windows 98 SE image" :
            @"Elige una imagen de Windows 98 SE",
        @"Choose an install location" :
            @"Elige una ubicación para la instalación",
        @"Choose an existing installation" :
            @"Elige una instalación existente",
        @"No Windows 98 installation found in: %@. Choose the folder that contains the WINDOWS folder." :
            @"No se encontró Windows 98 en: %@. Elige la carpeta que contiene la carpeta WINDOWS.",
        @"Choose an install location that has no Windows yet." :
            @"Elige una ubicación que todavía no tenga Windows.",
        @"Import this Windows 98 installation?" :
            @"¿Importar esta instalación de Windows 98?",
        @"Neo98 copies %@ to %@ and starts Windows from the copy. The original stays as it is." :
            @"Neo98 copia %@ en %@ e inicia Windows desde la copia. El original no cambia.",
        @"Import" :
            @"Importar",
        @"Could not create the folder: %@" :
            @"No se pudo crear la carpeta: %@",
        @"Starting the import…" :
            @"Iniciando la importación…",
        @"Choose a Windows 98 SE ISO, ZIP or 7z file." :
            @"Elige un archivo ISO, ZIP o 7z de Windows 98 SE.",
        @"Choose an install location." :
            @"Elige una ubicación para la instalación.",
        @"Some required tools are missing. Run in Terminal: %@, then click \"Check again\"." :
            @"Faltan herramientas necesarias. Ejecuta en Terminal: %@, y haz clic en «Comprobar».",
        @"Enter the 25-character product key." :
            @"Escribe la clave del producto, de 25 caracteres.",
        @"Starting installation…" :
            @"Iniciando la instalación…",
        @"Could not create the preview folder." :
            @"No se pudo crear la carpeta de la vista previa.",
        @"Could not start Python: %@" :
            @"No se pudo iniciar Python: %@",
        @"Import cancelled." :
            @"Importación cancelada.",
        @"Installation cancelled." :
            @"Instalación cancelada.",
        @"Windows Setup did not accept the product key. Check it and click Install again." :
            @"El instalador de Windows no aceptó la clave del producto. Revísala y vuelve a hacer clic en Instalar.",
        @"Import failed. %@" :
            @"La importación falló. %@",
        @"Installation failed. %@" :
            @"La instalación falló. %@",
        @"Cancelling…" :
            @"Cancelando…",
        @"checking the ISO" :
            @"comprobando el ISO",
        @"unpacking the CD" :
            @"descomprimiendo el CD",
        @"copying the Windows files" :
            @"copiando los archivos de Windows",
        @"checking the product key" :
            @"comprobando la clave del producto",
        @"preparing the devices" :
            @"preparando los dispositivos",
        @"installing Windows 98" :
            @"instalando Windows 98",
        @"installing the devices" :
            @"instalando los dispositivos",
        @"preparing Windows' first start" :
            @"preparando el primer inicio de Windows",
        @"finishing drive C:" :
            @"terminando la unidad C:",
        @"Windows 98 installed" :
            @"Windows 98 instalado",
        @"%@; installing in a QEMU machine" :
            @"%@; se instala en una máquina QEMU",
        @"preparing the installation disk" :
            @"preparando el disco de instalación",
        @"starting headless Windows 98 installation" :
            @"iniciando la instalación de Windows 98",
        @"DOS started" :
            @"DOS iniciado",
        @"installation CD found" :
            @"CD de instalación encontrado",
        @"C: made bootable" :
            @"unidad C: preparada para arrancar",
        @"Windows Setup started" :
            @"instalador de Windows iniciado",
        @"Windows reached the first desktop" :
            @"Windows llegó al primer escritorio",
        @"guest reboot; restarting QEMU" :
            @"Windows se reinicia",
        @"user information confirmed" :
            @"datos del usuario confirmados",
        @"license accepted" :
            @"licencia aceptada",
        @"product key confirmed" :
            @"clave del producto confirmada",
        @"start wizard finished" :
            @"asistente de inicio terminado",
        @"date and time confirmed" :
            @"fecha y hora confirmadas",
        @"%@ min elapsed" :
            @"%@ min transcurridos",
        @"%@ MiB written to disk" :
            @"%@ MiB escritos en el disco",
        @"copying the installation into %@" :
            @"copiando la instalación en %@",
        @"importing the registry and generating assets" :
            @"importando el registro y generando los recursos",
        @"recording checksums" :
            @"registrando las sumas de comprobación",
        @"copying Windows 98" :
            @"copiando Windows 98",
        @"preparing Windows 98" :
            @"preparando Windows 98",
        @"Windows 98 ready in %@" :
            @"Windows 98 listo en %@",
    };
    return texts;
}

inline NSDictionary<NSString *, NSString *> *FrenchTexts()
{
    static NSDictionary<NSString *, NSString *> *const texts = @{
        @"About Neo98" :
            @"À propos de Neo98",
        @"Check for updates …" :
            @"Rechercher les mises à jour…",
        @"Checking for updates …" :
            @"Recherche de mises à jour…",
        @"Install Neo98 %@ …" :
            @"Installer Neo98 %@…",
        @"Download Neo98 %@ …" :
            @"Télécharger Neo98 %@…",
        @"Install updates automatically" :
            @"Installer les mises à jour automatiquement",
        @"Neo98 asks GitHub once a day for a new version and installs it the next time it starts." :
            @"Neo98 demande à GitHub une fois par jour s’il existe une nouvelle version et l’installe au prochain démarrage.",
        @"Settings …" :
            @"Réglages…",
        @"Quit Neo98" :
            @"Quitter Neo98",
        @"File" :
            @"Fichier",
        @"Open program …" :
            @"Ouvrir un programme…",
        @"DOS program settings …" :
            @"Réglages du programme DOS…",
        @"Configure another DOS file …" :
            @"Configurer un autre fichier DOS…",
        @"Edit" :
            @"Édition",
        @"Cut" :
            @"Couper",
        @"Copy" :
            @"Copier",
        @"Paste" :
            @"Coller",
        @"Machine" :
            @"Machine",
        @"Restart" :
            @"Redémarrer",
        @"Restart (guest not responding)" :
            @"Redémarrer (Windows ne répond pas)",
        @"Restart in safe mode" :
            @"Redémarrer en mode sans échec",
        @"Write crash report" :
            @"Créer un rapport de plantage",
        @"Pause" :
            @"Pause",
        @"Pause when Neo98 loses focus" :
            @"Mettre en pause quand Neo98 n’est plus au premier plan",
        @"Save state" :
            @"Enregistrer l’état",
        @"Load latest state" :
            @"Charger le dernier état",
        @"States …" :
            @"États…",
        @"States are available only in a game machine." :
            @"Les états ne sont disponibles que dans une machine de jeu.",
        @"A state is being loaded." :
            @"Un état est en cours de chargement.",
        @"The game has exited." :
            @"Le jeu s’est terminé.",
        @"Cannot save a state while DOS and Windows programs are running together." :
            @"Impossible d’enregistrer un état quand des programmes DOS et Windows s’exécutent ensemble.",
        @"Release mouse (Ctrl+Option)" :
            @"Libérer la souris (Ctrl+Option)",
        @"Mouse released (click the window to capture it)" :
            @"Souris libérée (cliquez dans la fenêtre pour la capturer)",
        @"Send Ctrl+Alt+Delete" :
            @"Envoyer Ctrl+Alt+Suppr",
        @"Send key" :
            @"Envoyer une touche",
        @"Ctrl+Break" :
            @"Ctrl+Pause",
        @"Insert" :
            @"Inser",
        @"Scroll Lock" :
            @"Arrêt défil",
        @"Mount ISO, CUE, NRG or folder as CD-ROM …" :
            @"Monter une image ISO, CUE, NRG ou un dossier comme CD-ROM…",
        @"Eject CD-ROM" :
            @"Éjecter le CD-ROM",
        @"No CD-ROM mounted" :
            @"Aucun CD-ROM monté",
        @"Choose drive D: …" :
            @"Choisir le lecteur D:…",
        @"D: not mounted" :
            @"D: non monté",
        @"MIDI instruments" :
            @"Instruments MIDI",
        @"Built-in tones" :
            @"Sons intégrés",
        @"Included SoundFont (TimGM6mb)" :
            @"SoundFont fournie (TimGM6mb)",
        @"Choose SoundFont …" :
            @"Choisir une SoundFont…",
        @"Choose a SoundFont (SF2) for MIDI music" :
            @"Choisissez une SoundFont (SF2) pour la musique MIDI",
        @"Instruments" :
            @"Instruments",
        @"Extra sounds for a song (optional)" :
            @"Sons supplémentaires pour un morceau (facultatif)",
        @"None" :
            @"Aucun",
        @"Choose extra SoundFont …" :
            @"Choisir une SoundFont supplémentaire…",
        @"Choose a SoundFont (SF2) with extra sounds for a song" :
            @"Choisissez une SoundFont (SF2) avec des sons supplémentaires pour un morceau",
        @"Only for music that comes with a small SoundFont of its own. Instructions for a Sound Blaster AWE32 or AWE64 call this User Bank 1." :
            @"Uniquement pour la musique livrée avec sa propre petite SoundFont. Les instructions pour une Sound Blaster AWE32 ou AWE64 parlent de banque utilisateur 1.",
        @"Serial ports" :
            @"Ports série",
        @"disconnected" :
            @"déconnecté",
        @"Microphone in Windows" :
            @"Microphone dans Windows",
        @"Windows programs record through your Mac's microphone. macOS asks for permission on first use." :
            @"Les programmes Windows enregistrent avec le microphone du Mac. macOS demande l’autorisation à la première utilisation.",
        @"Network" :
            @"Réseau",
        @"Internet connected" :
            @"Internet connecté",
        @"Allow LAN connections" :
            @"Autoriser les connexions du réseau local",
        @"Applies to newly opened game ports. Restart running game servers." :
            @"S’applique aux ports de jeu ouverts à partir de maintenant. Redémarrez les serveurs de jeu en cours d’exécution.",
        @"Wi-Fi in Windows" :
            @"Wi-Fi dans Windows",
        @"Windows shows your Mac's Wi-Fi in the system tray and lets you select networks." :
            @"Windows affiche le Wi-Fi du Mac à côté de l’horloge et permet de choisir un réseau.",
        @"Network adapter: %@" :
            @"Carte réseau : %@",
        @"View" :
            @"Présentation",
        @"Scale 1x" :
            @"Échelle 1x",
        @"Scale 2x" :
            @"Échelle 2x",
        @"Refresh rate" :
            @"Fréquence de rafraîchissement",
        @"Same as the monitor (%@ Hz)" :
            @"Identique à celle du moniteur (%@ Hz)",
        @"Fullscreen" :
            @"Plein écran",
        @"Keep full screen below the notch" :
            @"Garder le plein écran sous l’encoche",
        @"Leaves the strip beside the camera black, so the notch covers nothing of Windows." :
            @"Laisse en noir la bande à côté de la caméra, pour que l’encoche ne cache rien de Windows.",
        @"Seamless" :
            @"Mode intégré",
        @"Taskbar in seamless mode" :
            @"Barre des tâches en mode intégré",
        @"One Mac window per guest window" :
            @"Une fenêtre Mac par fenêtre Windows",
        @"Show desktop icons" :
            @"Afficher les icônes du bureau",
        @"One Dock icon per program" :
            @"Une icône dans le Dock par programme",
        @"Mouse wheel scrolls the focused window (Windows 98 behavior)" :
            @"La molette fait défiler la fenêtre active (comme dans Windows 98)",
        @"Window" :
            @"Fenêtre",
        @"Minimize" :
            @"Réduire",
        @"Start menu" :
            @"Menu Démarrer",
        @"Windows 98 applications on your Apple silicon Mac." :
            @"Les programmes Windows 98 sur votre Mac avec puce Apple.",
        @"Choose" :
            @"Choisir",
        @"Cancel" :
            @"Annuler",
        @"Close" :
            @"Fermer",
        @"Later" :
            @"Plus tard",
        @"Mount an ISO, CUE, NRG or folder as a CD-ROM" :
            @"Monter une image ISO, CUE, NRG ou un dossier comme CD-ROM",
        @"Choose a folder for drive D:" :
            @"Choisissez un dossier pour le lecteur D:",
        @"Open a program or document in Windows 98" :
            @"Ouvrir un programme ou un document dans Windows 98",
        @"Choose a DOS program or PIF" :
            @"Choisissez un programme DOS ou un fichier PIF",
        @"Serial port COM%@" :
            @"Port série COM%@",
        @"Connect to a TCP endpoint (tcp:HOST:PORT) or a Mac serial device (/dev/cu.NAME). The connection opens when a program opens the port." :
            @"Connectez le port à une adresse TCP (tcp:HÔTE:PORT) ou à un périphérique série du Mac (/dev/cu.NOM). La connexion s’ouvre quand un programme ouvre le port.",
        @"Apply" :
            @"Appliquer",
        @"Disconnected" :
            @"Déconnecté",
        @"Could not run the DOS program" :
            @"Impossible d’exécuter le programme DOS",
        @"Could not mount CD-ROM" :
            @"Impossible de monter le CD-ROM",
        @"The selected file or folder is inaccessible. The CD was not changed." :
            @"Le fichier ou le dossier choisi est inaccessible. Le CD n’a pas changé.",
        @"Another fullscreen app is not supported" :
            @"Une autre app en plein écran n’est pas prise en charge",
        @"Neo98 does not currently support multiple fullscreen games. Exit fullscreen in the running game, then open the other app again." :
            @"Neo98 ne prend pas encore en charge plusieurs jeux en plein écran. Quittez le plein écran dans le jeu ouvert, puis rouvrez l’autre app.",
        @"Game machines" :
            @"Machines de jeu",
        @"New game machine for a program …" :
            @"Nouvelle machine de jeu pour un programme…",
        @"New game machine for the foreground program" :
            @"Nouvelle machine de jeu pour le programme au premier plan",
        @"New game machine for \"%@\" …" :
            @"Nouvelle machine de jeu pour « %@ »…",
        @"%@ (running)" :
            @"%@ (en cours d’exécution)",
        @"Program: %@" :
            @"Programme : %@",
        @"1 saved state" :
            @"1 état enregistré",
        @"%@ saved states" :
            @"%@ états enregistrés",
        @"Bring to front" :
            @"Mettre au premier plan",
        @"Start" :
            @"Démarrer",
        @"Show in Finder" :
            @"Afficher dans le Finder",
        @"Create desktop launcher" :
            @"Créer un raccourci sur le bureau",
        @"Delete …" :
            @"Supprimer…",
        @"Delete" :
            @"Supprimer",
        @"Ask when opening from Finder" :
            @"Demander à l’ouverture depuis le Finder",
        @"Choose a program for the game machine" :
            @"Choisissez un programme pour la machine de jeu",
        @"Choose the game's executable on drive C:. The game machine runs only this program and keeps its saved files separate." :
            @"Choisissez le fichier exécutable du jeu sur le lecteur C:. La machine de jeu n’exécute que ce programme et conserve ses fichiers séparément.",
        @"Open \"%@\"" :
            @"Ouvrir « %@ »",
        @"Normally, this program runs alongside other Windows 98 programs.\n\nA game machine gives it a separate window, private saves, pause controls and saved states." :
            @"Normalement, ce programme s’exécute avec les autres programmes Windows 98.\n\nUne machine de jeu lui donne sa propre fenêtre, ses propres sauvegardes, la pause et des états enregistrés.",
        @"Open normally" :
            @"Ouvrir normalement",
        @"Open as game machine" :
            @"Ouvrir comme machine de jeu",
        @"Do not show this dialog again" :
            @"Ne plus afficher ce message",
        @"Multiple game machines for \"%@\"" :
            @"Plusieurs machines de jeu pour « %@ »",
        @"Which one should start?" :
            @"Laquelle démarrer ?",
        @"New game machine" :
            @"Nouvelle machine de jeu",
        @"A separate machine for %@.\n\nIt runs only this program in its own window. It reads the main machine's drive C: and keeps the game's saved files in the game machine." :
            @"Une machine séparée pour %@.\n\nElle n’exécute que ce programme, dans sa propre fenêtre. Elle lit le lecteur C: de la machine principale et conserve les fichiers enregistrés par le jeu dans la machine de jeu.",
        @"Game machine name" :
            @"Nom de la machine de jeu",
        @"Create" :
            @"Créer",
        @"Delete game machine \"%@\"?" :
            @"Supprimer la machine de jeu « %@ » ?",
        @"This deletes its drive C: and everything the game saved there: saves, settings and high scores." :
            @"Son lecteur C: et tout ce que le jeu y a enregistré seront supprimés : sauvegardes, réglages et meilleurs scores.",
        @"Its saved state will also be deleted." :
            @"Son état enregistré sera aussi supprimé.",
        @"Its %@ saved states will also be deleted." :
            @"Ses %@ états enregistrés seront aussi supprimés.",
        @"The main machine and the game installed there are unchanged." :
            @"La machine principale et le jeu qui y est installé ne changent pas.",
        @"Game machine \"%@\" created" :
            @"Machine de jeu « %@ » créée",
        @"Game machine not created" :
            @"La machine de jeu n’a pas été créée",
        @"Game machine not started" :
            @"La machine de jeu n’a pas démarré",
        @"Game machine not deleted" :
            @"La machine de jeu n’a pas été supprimée",
        @"Launcher not created" :
            @"Le raccourci n’a pas été créé",
        @"No drive letter is available for the program's folder." :
            @"Aucune lettre de lecteur n’est disponible pour le dossier du programme.",
        @"A game machine requires the game's executable file (.exe or .com)." :
            @"Une machine de jeu a besoin du fichier exécutable du jeu (.exe ou .com).",
        @"No program is in the foreground." :
            @"Aucun programme n’est au premier plan.",
        @"The program must be on one of the machine's drives, such as drive C:." :
            @"Le programme doit se trouver sur un lecteur de la machine, par exemple le lecteur C:.",
        @"The game machine is still running. Close it first." :
            @"La machine de jeu est encore en cours d’exécution. Fermez-la d’abord.",
        @"Neo98 %@ is ready" :
            @"Neo98 %@ est prêt",
        @"Neo98 %@ is available" :
            @"Neo98 %@ est disponible",
        @"Windows closes and starts again in the new version. Save your work first." :
            @"Windows se ferme et redémarre dans la nouvelle version. Enregistrez d’abord votre travail.",
        @"It was not installed yet." :
            @"La mise à jour n’est pas encore installée.",
        @"Restart and install" :
            @"Redémarrer et installer",
        @"Install at the next start" :
            @"Installer au prochain démarrage",
        @"Open the download page" :
            @"Ouvrir la page de téléchargement",
        @"Skip this version" :
            @"Ignorer cette version",
        @"Another Neo98 is running" :
            @"Un autre Neo98 est en cours d’exécution",
        @"Close the other game machines first. The update is installed when Neo98 next starts." :
            @"Fermez d’abord les autres machines de jeu. La mise à jour s’installera au prochain démarrage de Neo98.",
        @"Updates" :
            @"Mises à jour",
        @"The update helper of Neo98 did not start." :
            @"Le programme de mise à jour de Neo98 n’a pas démarré.",
        @"Another Neo98 is downloading an update right now." :
            @"Un autre Neo98 est en train de télécharger une mise à jour.",
        @"No update was installed" :
            @"Aucune mise à jour n’a été installée",
        @"Neo98 is up to date" :
            @"Neo98 est à jour",
        @"Version %@ is the newest one." :
            @"La version %@ est la plus récente.",
        @"Settings" :
            @"Réglages",
        @"Machine folder" :
            @"Dossier de la machine",
        @"Drive C" :
            @"Lecteur C",
        @"Drive %@" :
            @"Lecteur %@",
        @"no media" :
            @"aucun disque",
        @"Scale" :
            @"Échelle",
        @"Logs" :
            @"Journaux",
        @"Settings file" :
            @"Fichier de réglages",
        @"(none)" :
            @"(aucun)",
        @"connected" :
            @"connecté",
        @"Change drives, CD-ROM, scale and networking in the menu bar. Settings are saved here. A new machine folder takes effect after restarting the machine." :
            @"Les lecteurs, le CD-ROM, l’échelle et le réseau se règlent dans la barre des menus. Les réglages sont enregistrés ici. Un nouveau dossier de machine s’applique après le redémarrage de la machine.",
        @"Choose another machine folder …" :
            @"Choisir un autre dossier de machine…",
        @"Choose another machine folder" :
            @"Choisissez un autre dossier de machine",
        @"Machine folder changed" :
            @"Dossier de la machine modifié",
        @"%@ will be drive C: after the next machine restart." :
            @"%@ sera le lecteur C: après le prochain redémarrage de la machine.",
        @"This Windows 98 has to be imported first" :
            @"Ce Windows 98 doit d’abord être importé",
        @"After restarting, the assistant will offer to copy it into a machine of its own." :
            @"Après le redémarrage, l’assistant proposera de le copier dans une machine à part.",
        @"This folder has no Windows 98 installation" :
            @"Ce dossier ne contient pas de Windows 98 installé",
        @"After restarting, the assistant will help you set up Windows in this folder." :
            @"Après le redémarrage, l’assistant vous aidera à installer Windows dans ce dossier.",
        @"Restart now" :
            @"Redémarrer maintenant",
        @"Undo" :
            @"Annuler",
        @"Redo" :
            @"Rétablir",
        @"Select All" :
            @"Tout sélectionner",
        @"Set up Neo98" :
            @"Configurer Neo98",
        @"Install Windows 98" :
            @"Installer Windows 98",
        @"Import Windows 98" :
            @"Importer Windows 98",
        @"Full Windows 98 SE ISO, ZIP or 7z in English, German, Spanish, French, Dutch or Russian. For an old PC, choose the copy of its drive C: with “Use existing installation…”." :
            @"Windows 98 SE complet en français, anglais, allemand, espagnol, néerlandais ou russe. Pour un ancien PC, la copie de son lecteur C: avec « Installation existante… ».",
        @"Neo98 copies the installation. The original stays as it is." :
            @"Neo98 copie l’installation. L’original ne change pas.",
        @"This usually takes 2 to 4 minutes." :
            @"Cela prend en général 2 à 4 minutes.",
        @"On an Intel Mac this can take 15 minutes." :
            @"Sur un Mac Intel, cela peut prendre 15 minutes.",
        @"Windows Setup will restart several times." :
            @"Le programme d’installation de Windows redémarrera plusieurs fois.",
        @"Windows 98 SE image, choose a file or drop it here:" :
            @"Image de Windows 98 SE : choisissez un fichier ou déposez-le ici :",
        @"ISO, ZIP or 7z file" :
            @"Fichier ISO, ZIP ou 7z",
        @"Choose…" :
            @"Choisir…",
        @"Product key:" :
            @"Clé du produit :",
        @"25-character product key" :
            @"Clé du produit de 25 caractères",
        @"Install location:" :
            @"Emplacement de l’installation :",
        @"Check again" :
            @"Vérifier",
        @"Open Windows programs with Neo98" :
            @"Ouvrir les programmes Windows avec Neo98",
        @"Use existing installation…" :
            @"Installation existante…",
        @"Quit" :
            @"Quitter",
        @"Install" :
            @"Installer",
        @"Show details" :
            @"Voir les détails",
        @"Hide details" :
            @"Masquer les détails",
        @"Ready to install." :
            @"Prêt à installer.",
        @"Missing: %@" :
            @"Manquant : %@",
        @"%@ will open when Windows 98 is ready." :
            @"%@ s’ouvrira quand Windows 98 sera prêt.",
        @"Choose a Windows 98 SE image" :
            @"Choisissez une image de Windows 98 SE",
        @"Choose an install location" :
            @"Choisissez un emplacement pour l’installation",
        @"Choose an existing installation" :
            @"Choisissez une installation existante",
        @"No Windows 98 installation found in: %@. Choose the folder that contains the WINDOWS folder." :
            @"Aucune installation de Windows 98 dans : %@. Choisissez le dossier qui contient le dossier WINDOWS.",
        @"Choose an install location that has no Windows yet." :
            @"Choisissez un emplacement qui ne contient pas encore Windows.",
        @"Import this Windows 98 installation?" :
            @"Importer cette installation de Windows 98 ?",
        @"Neo98 copies %@ to %@ and starts Windows from the copy. The original stays as it is." :
            @"Neo98 copie %@ dans %@ et démarre Windows depuis la copie. L’original ne change pas.",
        @"Import" :
            @"Importer",
        @"Could not create the folder: %@" :
            @"Impossible de créer le dossier : %@",
        @"Starting the import…" :
            @"Démarrage de l’importation…",
        @"Choose a Windows 98 SE ISO, ZIP or 7z file." :
            @"Choisissez un fichier ISO, ZIP ou 7z de Windows 98 SE.",
        @"Choose an install location." :
            @"Choisissez un emplacement pour l’installation.",
        @"Some required tools are missing. Run in Terminal: %@, then click \"Check again\"." :
            @"Des outils nécessaires manquent. Exécutez dans le Terminal : %@, puis cliquez sur « Vérifier ».",
        @"Enter the 25-character product key." :
            @"Saisissez la clé du produit, de 25 caractères.",
        @"Starting installation…" :
            @"Démarrage de l’installation…",
        @"Could not create the preview folder." :
            @"Impossible de créer le dossier de l’aperçu.",
        @"Could not start Python: %@" :
            @"Impossible de démarrer Python : %@",
        @"Import cancelled." :
            @"Importation annulée.",
        @"Installation cancelled." :
            @"Installation annulée.",
        @"Windows Setup did not accept the product key. Check it and click Install again." :
            @"Le programme d’installation de Windows a refusé la clé du produit. Vérifiez-la et cliquez à nouveau sur Installer.",
        @"Import failed. %@" :
            @"L’importation a échoué. %@",
        @"Installation failed. %@" :
            @"L’installation a échoué. %@",
        @"Cancelling…" :
            @"Annulation…",
        @"checking the ISO" :
            @"vérification de l’image ISO",
        @"unpacking the CD" :
            @"décompression du CD",
        @"copying the Windows files" :
            @"copie des fichiers de Windows",
        @"checking the product key" :
            @"vérification de la clé du produit",
        @"preparing the devices" :
            @"préparation des périphériques",
        @"installing Windows 98" :
            @"installation de Windows 98",
        @"installing the devices" :
            @"installation des périphériques",
        @"preparing Windows' first start" :
            @"préparation du premier démarrage de Windows",
        @"finishing drive C:" :
            @"finalisation du lecteur C:",
        @"Windows 98 installed" :
            @"Windows 98 installé",
        @"%@; installing in a QEMU machine" :
            @"%@ ; installation dans une machine QEMU",
        @"preparing the installation disk" :
            @"préparation du disque d’installation",
        @"starting headless Windows 98 installation" :
            @"démarrage de l’installation de Windows 98",
        @"DOS started" :
            @"DOS démarré",
        @"installation CD found" :
            @"CD d’installation trouvé",
        @"C: made bootable" :
            @"lecteur C: rendu amorçable",
        @"Windows Setup started" :
            @"programme d’installation de Windows démarré",
        @"Windows reached the first desktop" :
            @"Windows a atteint le premier bureau",
        @"guest reboot; restarting QEMU" :
            @"Windows redémarre",
        @"user information confirmed" :
            @"informations utilisateur confirmées",
        @"license accepted" :
            @"licence acceptée",
        @"product key confirmed" :
            @"clé du produit confirmée",
        @"start wizard finished" :
            @"assistant de démarrage terminé",
        @"date and time confirmed" :
            @"date et heure confirmées",
        @"%@ min elapsed" :
            @"%@ min écoulées",
        @"%@ MiB written to disk" :
            @"%@ Mio écrits sur le disque",
        @"copying the installation into %@" :
            @"copie de l’installation dans %@",
        @"importing the registry and generating assets" :
            @"importation du registre et création des ressources",
        @"recording checksums" :
            @"enregistrement des sommes de contrôle",
        @"copying Windows 98" :
            @"copie de Windows 98",
        @"preparing Windows 98" :
            @"préparation de Windows 98",
        @"Windows 98 ready in %@" :
            @"Windows 98 prêt dans %@",
    };
    return texts;
}

// The texts of the language, nil for English: NEO98_LANGUAGE (en, es, fr) before
// the first language of the Mac. A run without a screen has nobody to read a
// translation: the tests read the menu.
inline NSDictionary<NSString *, NSString *> *Texts()
{
    static NSDictionary<NSString *, NSString *> *const texts = [] {
        NSString *language = NSLocale.preferredLanguages.firstObject;
        const char *named = getenv("NEO98_LANGUAGE"), *driver = getenv("SDL_VIDEODRIVER");
        if (named && *named)
            language = @(named);
        else if (driver && !strcmp(driver, "dummy"))
            language = @"en";
        return [language hasPrefix:@"es"] ? SpanishTexts() : [language hasPrefix:@"fr"] ? FrenchTexts() : nil;
    }();
    return texts;
}

// Only a text that is in the table as it stands: for what may be a path.
inline NSString *Fixed(NSString *text) { return Texts()[text] ?: text; }

// A text with a name in it. The name stays as it is, whatever it reads like.
inline NSString *Tr(NSString *format, const std::string &name)
{
    return [Fixed(format) stringByReplacingOccurrencesOfString:@"%@" withString:[NSString stringWithUTF8String:name.c_str()] ?: @""];
}

// A text that other code has put together already. Of the texts that fit
// around a name, the one with the most text of its own is meant.
inline NSString *Tr(NSString *text)
{
    NSDictionary<NSString *, NSString *> *texts = Texts();
    if (!text.length || !texts)
        return text;
    if (NSString *found = texts[text])
        return found;
    NSString *best = nil, *name = nil;
    for (NSString *key in texts)
    {
        const NSRange hole = [key rangeOfString:@"%@"];
        if (hole.location == NSNotFound || key.length <= best.length)
            continue;
        NSString *before = [key substringToIndex:hole.location], *after = [key substringFromIndex:NSMaxRange(hole)];
        if (text.length <= before.length + after.length || (before.length && ![text hasPrefix:before]) ||
            (after.length && ![text hasSuffix:after]))
            continue;
        best = key;
        name = [text substringWithRange:NSMakeRange(before.length, text.length - before.length - after.length)];
    }
    return best ? [texts[best] stringByReplacingOccurrencesOfString:@"%@" withString:name] : text;
}
inline NSString *Tr(const std::string &text) { return Tr([NSString stringWithUTF8String:text.c_str()] ?: @""); }
} // namespace HostText
