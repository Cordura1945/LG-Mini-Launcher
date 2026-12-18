# 🌙 Luna Launcher

**Deutsch** | [English documentation](README.en.md)

**Ein schlanker, nativer Home-Launcher für ältere LG webOS-Fernseher.**

Luna ersetzt die Startoberfläche, nicht die Firmware. Eine ruhige Landschaft, direkte App-Starts und Fernbedienungsnavigation stehen im Mittelpunkt. Entwickelt für ältere Geräte mit wenig Arbeitsspeicher.

**Individuelles Designbeispiel mit eigenen App-Symbolen**

[![Luna Launcher – individuell gestaltete Startseite](docs/screenshots/06-individuelle-startseite.jpg)](docs/screenshots/06-individuelle-startseite.jpg)

*Die eigene Symbolgestaltung und Luna IPTV sind nicht im Standardpaket enthalten. Marken und Logos gehören ihren jeweiligen Rechteinhabern.*

## Download – 1.5.4 Public Beta

- [Launcher-IPK herunterladen](downloads/tv.minilauncher.app_1.5.4_arm.ipk)
- [Installations- und Diagnosewerkzeug (Python)](tools/luna-launcher.py)
- [SHA-256-Prüfsumme](downloads/SHA256SUMS)
- [Installation Schritt für Schritt](docs/INSTALLATION.md) · [English installation guide](docs/INSTALLATION.en.md)
- [Optionale Alexa-Steuerung: Cloudflare und Amazon einrichten](docs/ALEXA.md) · [English Alexa setup](docs/ALEXA.en.md)

**Voraussetzungen:** Bereits gerooteter LG-TV mit webOS 4.x, ARMv7, Homebrew Channel und optional Home Chooser. Der Installer rootet nicht. Erst als normale App testen, dann freiwillig als Home wählen. Diese erste öffentliche Beta ist kein universell geprüfter Ersatz für LG Home.

## Funktionen

- Native C-/SDL2-Oberfläche, keine permanente Web-App für den Launcher.
- Sechs Startkacheln; Apps über die Bibliothek entdecken und anheften. HDMI-Quellenauswahl, LG-Einstellungen und verfügbare Stores.
- Tag-/Nachtlandschaft, Sonne und Mond, einstellbare Kachelgröße, Farben und Uhr.
- Hintergrundgalerie: Fotos per QR-Code aus dem eigenen WLAN übertragen; Bildwechsel in 20, 40 oder 60 Sekunden.
- Optionale Sprachsteuerung: Alexa-Skill „Fernseh Mond“ mit eigener Cloudflare-Brücke. Mondanzeige beim Zuhören und Antworten.
- Diagnose und lokale Protokolle; kein automatischer Austausch der LG-Systemkomponenten.

IPTV, EPG und Senderbefehle setzen eine separat erhältliche kompatible IPTV-App und rechtmäßig nutzbare Quellen voraus. Dieses Paket enthält weder IPTV-Software noch Senderlisten, Abos oder Streaming-Zugangsdaten. Die Kacheln verwenden vorhandene App-Symbole, sofern verfügbar; keine Drittanbieter-Logo-Sammlung.

## Einblicke

| Individuelle Tagansicht | Standardansicht der öffentlichen Beta |
|---|---|
| [![Startseite mit eigenen Symbolen bei Tag](docs/screenshots/07-individuelle-tagansicht.jpg)](docs/screenshots/07-individuelle-tagansicht.jpg) | [![Standard-Startseite bei Nacht](docs/screenshots/01-startseite-nacht.jpg)](docs/screenshots/01-startseite-nacht.jpg) |
| Individuelles Kacheldesign wie oben. | Standard-/Ersatzsymbole ohne zusätzliches Symbolpaket. |

| Tagansicht | App-Bibliothek |
|---|---|
| [![Startseite bei Tag](docs/screenshots/02-startseite-tag.jpg)](docs/screenshots/02-startseite-tag.jpg) | [![App-Bibliothek mit installiertem Startseitenangebot](docs/screenshots/03-app-bibliothek.jpg)](docs/screenshots/03-app-bibliothek.jpg) |
| Die Landschaft wechselt mit der Tageszeit. | Installierte Apps öffnen und die Startseite bearbeiten. |
| **Gestaltung & Hintergrund** | **Mond-Assistent** |
| [![Darstellungsoptionen](docs/screenshots/04-gestaltung.jpg)](docs/screenshots/04-gestaltung.jpg) | [![Aufgegangener Mond](docs/screenshots/05-mond-assistent.jpg)](docs/screenshots/05-mond-assistent.jpg) |
| Kachelgröße, Farben, Glasstil und QR-Fotogalerie. | Der Mond geht aus der Landschaft auf; Alexa ist optional. |

*Diese 1920 × 1080-Vorschauen wurden aus dem echten nativen Launcher-Code 1.5.4 in einer Linux-Testumgebung gerendert, mit eingestelltem Tag-/Nachthintergrund und Beispieluhrzeit. Für die beiden individuellen Ansichten wurden die eigenen V49/V50-Symbole lokal eingebunden. Auf dem TV erscheinen die Symbole der tatsächlich installierten Apps, sofern verfügbar. Die Sprachverbindung ist in der Vorschau nicht aktiv.*

[Fünf Full-HD-Vorschaubilder herunterladen (ZIP)](docs/screenshots/Luna_Launcher_Reddit_Bilder.zip)

## Leistungswerte

Messung auf einem älteren LG mit webOS 4.x, ARMv7 und ca. 843 MiB nutzbarem RAM (Launcher 1.5.4, 18.12.2026):

| Messgröße | Beobachtung |
|---|---:|
| Erstes Bild ab Prozessstart | ca. 1,05 s |
| Residenter Speicher (Momentaufnahme) | ca. 40,5 MiB |
| PSS (beim Start) | ca. 9,4 MiB |
| Prozess-Swap (Momentaufnahme) | 0 KiB |
| Peak-RSS (spätere Momentaufnahme) | ca. 48,6 MiB |
| CPU-Leerlauf (gesamter TV, kurze Messung) | ca. 97 % |

Einzelgerät und kurze Beobachtung, kein Langzeitbenchmark und kein belegter Vergleich zu einem anderen Launcher. Der zugrunde liegende ARM-Build lief am Testgerät; eine frische Installation des öffentlichen Pakets sowie der neue Cloudflare/Lambda-Einrichtungsweg sind noch nicht am echten TV getestet. Andere Modelle und Firmware-Versionen sind nicht freigegeben. Bitte Erfahrungen mit Modell, webOS-Version und anonymisierten Messwerten als Issue melden.

## Sicherheit und Datenschutz

LG-Firmware, Kernel, RootFS und TV-Service bleiben unverändert. Home wird ausschließlich bewusst mit Home Chooser umgestellt. Keine App-Zwangsbeendigung im voreingestellten Neuinstallationsprofil. Die App-Bibliothek enthält installierte Apps, keine automatisch installierten Repositories. Fotos nur im vertrauenswürdigen Heimnetz übertragen. Alexa und KI sind optional; die lokale Startoberfläche benötigt keine Cloud. Die QR-Sitzung nur bei Bedarf öffnen.

Die neue Sprachbrücke nutzt feste, getrennte Geheimnisse für TV und Alexa sowie eine vorab festgelegte Skill-ID; keine Kopplung nach dem Prinzip „wer zuerst kommt“. Sie ist ein Beta-Baustein. Eine ältere Entwicklungsbrücke im Ordner cloudflare ist **nicht** der öffentliche Einrichtungsweg. Keine Tokens oder TV-IP-Adressen in Issues veröffentlichen.

## Lizenz

Öffentlich herunterladbar für persönliche Nutzung; keine allgemeine Erlaubnis zur Weiterverbreitung des Quellcodes. Siehe [LICENSE.md](LICENSE.md) und [Drittanbieter-Lizenzen](THIRD_PARTY_NOTICES.md).

## English

[English README](README.en.md) · [Installation](docs/INSTALLATION.en.md) · [Alexa setup](docs/ALEXA.en.md)
