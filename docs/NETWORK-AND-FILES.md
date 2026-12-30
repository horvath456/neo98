# The network, and getting files into Windows

Windows in Neo98 uses the network of your computer. There is nothing to set
up: when your Mac or Linux PC is online, so is Windows.

## Getting files into Windows

The network is not needed for this. Windows' drives are ordinary folders of
your computer, and both sides can use them at the same time.

- **Drive C:** is the folder `Neo98/C` in your home folder. Copy files into
  it with Finder or your file manager; Windows sees them at once.
- **Drive D:** is any folder you choose with **Machine → Choose drive D:…**
  (on Linux in the **Drives** menu).
- **A file server or NAS** works as drive D: too. Connect to the share in
  Finder (**Go → Connect to Server…**, `smb://server/share`) or mount it on
  Linux, then choose its folder, or a folder on it, as drive D:.
- **CD images** and folders can be a CD-ROM: **Machine → Mount ISO, CUE, NRG
  or folder as CD-ROM…**
- **Copy and paste** works for text and pictures between Windows and your
  other apps.
- **From the internet or your local network**, Internet Explorer and `ftp`
  fetch files over HTTP and FTP.

## What works

- **TCP and UDP** for Windows programs: browsers, mail, chat, FTP, games over
  TCP/IP. 16-bit programs use the same connection.
- **The tools of the MS-DOS Prompt:** `ping`, `tracert`, `ipconfig`, `route
  print` and `ftp`, with `>` and `|` as in Windows 98. (From Neo98 0.2.43 on. Older
  versions ran them, but showed none of what they wrote.)
- **DOS programs** go online with a modem or a network card that you give
  them: [DOS-NETWORK.md](DOS-NETWORK.md).
- **Servers in Windows**, such as a game you host, can be reached from your
  own computer. Other computers of your local network reach them after
  **Network → Allow LAN connections**; start the server again after that. Your
  computer's firewall has a say too.
- **Network → Internet connected** pulls the network cable out of Windows and
  puts it back.

Windows shows one network card with the address of your computer. It is your
computer that makes the connections, so its VPN, its firewall and its name
servers count for Windows as well. There is no virtual network with addresses
of its own.

On Linux, `ping` and `tracert` need the right to send pings without being
root. Most distributions grant it; if yours does not,
`sudo sysctl net.ipv4.ping_group_range="0 2147483647"` does until the next
start of the computer.

## What does not work

- **Windows file sharing.** Network Neighborhood, `\\server\share`, `net use`
  and shared folders and printers of Windows itself need the Client for
  Microsoft Networks and NetBIOS, which Neo98 does not have. Even with them,
  Windows 98 could not talk to most servers of today: it knows only the first
  version of SMB, which Windows, Samba and macOS have switched off. Use a
  drive D: as described above.
- **IPX.** Games that only know IPX/SPX for their network play find no
  network.
- **Most websites of today** in the Internet Explorer of Windows 98. It knows
  neither their encryption (HTTPS with TLS 1.2 and newer) nor their pages.
  Sites made for old computers, such as `http://frogfind.com`, work. It is
  easier to download a file with the browser of your computer and to put it
  into drive C:.
- **IPv6**, which Windows 98 does not know. A name with only an IPv6 address
  is not found.
- **`netstat`, `arp` and `nbtstat`** run but know little: the first two list
  nothing, the last says that it finds no NetBIOS.

## Behind it

`src/x86_wsock2.cpp` is the socket layer of Windows (WSOCK2.VXD) and hands
every socket to one of the host (`src/net_host.h`, `tools/host_net.h`), so
there is no packet driver and no virtual card below it. The Network applet of
the Control Panel: [NETWORK-APPLET.md](NETWORK-APPLET.md). Console programs in
a window: [DOS-WINDOW-CONSOLE.md](DOS-WINDOW-CONSOLE.md).
