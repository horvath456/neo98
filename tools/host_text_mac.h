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
// NEO98_LANGUAGE (en, es) before the first language of the Mac. A run
// without a screen has nobody to read a translation: the tests read the menu.
inline bool Spanish()
{
    static const bool spanish = [] {
        if (const char *named = getenv("NEO98_LANGUAGE"); named && *named)
            return !strncmp(named, "es", 2);
        if (const char *driver = getenv("SDL_VIDEODRIVER"); driver && !strcmp(driver, "dummy"))
            return false;
        return bool([NSLocale.preferredLanguages.firstObject hasPrefix:@"es"]);
    }();
    return spanish;
}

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
        @"Install from an English, German or Spanish Windows 98 SE full-version ISO, ZIP or 7z. For the Windows of an old PC, choose the copy of its drive C: with “Use existing installation…”." :
            @"Usa un ISO, ZIP o 7z de Windows 98 SE completo en español, inglés o alemán. Si es de un PC antiguo, elige la copia de su unidad C: en «Usar instalación existente…».",
        @"Neo98 copies the installation. The original stays as it is." :
            @"Neo98 copia la instalación. El original no cambia.",
        @"This usually takes 2 to 4 minutes." :
            @"Suele tardar de 2 a 4 minutos.",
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

// Only a text that is in the table as it stands: for what may be a path.
inline NSString *Fixed(NSString *text) { return Spanish() ? SpanishTexts()[text] ?: text : text; }

// A text with a name in it. The name stays as it is, whatever it reads like.
inline NSString *Tr(NSString *format, const std::string &name)
{
    return [Fixed(format) stringByReplacingOccurrencesOfString:@"%@" withString:[NSString stringWithUTF8String:name.c_str()] ?: @""];
}

// A text that other code has put together already. Of the texts that fit
// around a name, the one with the most text of its own is meant.
inline NSString *Tr(NSString *text)
{
    if (!text.length || !Spanish())
        return text;
    NSDictionary<NSString *, NSString *> *texts = SpanishTexts();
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
