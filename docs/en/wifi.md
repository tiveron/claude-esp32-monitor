# Wi-Fi and settings

[← Back to README](../../README.md) · [Português](../pt-BR/wifi.md)

The Wi-Fi password is never compiled into the firmware. The board opens its own network and you pick your Wi-Fi from a phone.

## First connection

![Wi-Fi setup screen](../img/wifi-config.png)

1. Power on the board. With no saved network it shows **"Configurar o Wi-Fi"** with a QR code, the name of its own network (`Claude-Monitor-XXXX`, the end of the MAC address) and a password that changes every time.
2. On your phone, scan the QR code with the camera (or join the network and type the password). The setup page should open by itself. If it does not, open **`http://192.168.4.1`** in the browser.
3. Choose your network (2.4 GHz only), type its password and tap **"Conectar"**. The board tests the network for up to 20 seconds, shows "Conectado!" with its IP and closes its own network 10 seconds later.

The network is **only saved if the connection works**. A wrong password or an out-of-range network is reported on the screen and on the page.

![Setup page on the phone](../img/wifi-pagina.png)

### If the page does not open on Android

The board runs a captive portal: a DNS server that answers every name with the board's IP, DHCP option 114 (captive portal URL, Android 11+ and iOS 14+) and redirects for the usual connectivity checks (`/generate_204`, `/hotspot-detect.html`, `/connecttest.txt` and others). Even so, **Android may not open the page automatically**. This is a known limitation on the author's phone. Then:

1. **Turn off mobile data.** Without internet on the board's network, Android sends traffic through mobile data instead.
2. If Android asks, choose "Keep connection" / "Use this network anyway".
3. Open **`http://192.168.4.1`** with the phone still on `Claude-Monitor-XXXX`.
4. Use Chrome and type `http://` explicitly. Browsers that force HTTPS (Brave, "HTTPS-only" mode) do not open the page. With Brave, the author also had to grant the "network discovery" (local network) permission.
5. If you set a fixed "Private DNS" (Settings > Network), switch it to Automatic during setup.

The Serial Monitor shows `Rede própria: N aparelho(s) conectado(s)`, `aparelho recebeu o IP ...` and each page requested, so you can see how far the phone got.

## When the board opens the setup network by itself

- No saved network.
- The saved network does not answer **45 seconds** after boot, or has been down for **5 minutes**.
- While nobody is connected to it, the board keeps trying the saved network every minute and closes its own network when the saved one comes back.

## Changing networks

- On the board: gear > **"Trocar rede Wi-Fi"**. The old network stays saved until the new one works, and you can cancel.
- Without the screen: hold the **BOOT** button for **5 seconds** while the board is running. This erases the saved Wi-Fi and opens the setup network.

## Settings screen

![Settings](../img/configuracoes.png)

Tap the gear in the top-right corner:

| Item | Options |
| --- | --- |
| Brightness | 10 to 100%; changes live while you drag |
| Screensaver ("Protetor de tela") | 1, 5, 15 or 30 min, or never |
| Screen off ("Apagar a tela") | 10 min, 30 min, 1 hour or never |
| Turn off now ("Apagar a tela agora") | Turns the backlight off immediately. Touch wakes it; working sessions do not, only alerts (pending approval, long task finished, limit warning) |
| Wi-Fi | Current network, signal, IP, `claude-monitor.local`, and the "Trocar rede Wi-Fi" button |
| About and update ("Sobre e atualização") | Firmware version, build date, uptime, OTA password |

Settings are saved to the board's flash **3 seconds after the last change**, once, and only if something changed. Every flash write goes through the same routine that lowers the display clock during the write, to avoid screen noise (see [Display diagnostics](display-diagnostics.md)).

Factory defaults for the screensaver live at the top of `firmware/claude_monitor/ui.cpp` (`SAVER_AFTER_S`, `SAVER_OFF_AFTER_S`, `BRIGHT_AWAKE`, `BRIGHT_SAVER`).

## Next step

[Connect Claude Code →](collector.md)
