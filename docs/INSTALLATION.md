# Installation von Luna Launcher 1.5.4 (Public Beta)

**Deutsch** | [English](INSTALLATION.en.md)

## Vorbereitungen

- Nur eigener, bereits gerooteter LG-TV mit webOS 4.x und ARMv7; mindestens funktionierender LG Home und Homebrew Channel.
- Home Chooser optional: https://github.com/webosbrew/home-chooser (Projektinformationen und Kompatibilität prüfen).
- PC/Mac/Linux oder iPhone mit iSH, Python 3 und OpenSSH. Beide Geräte im eigenen WLAN. SSH-Schlüssel einrichten und Hostschlüssel beim ersten SSH-Zugriff anhand des Geräts verifizieren. Root-SSH niemals ins Internet freigeben, Standardpasswort nicht verwenden.
- Diese Anleitung verändert keine Firmware und rootet den TV nicht. Native Apps auf einem gerooteten Gerät haben dennoch Risiken. Bei einem nicht unterstützten Modell abbrechen.
- Vorhandene Mini-/Luna-Launcher-Installationen werden bewusst nicht überschrieben; ihre individuellen Daten und ihre Home-Konfiguration sind nicht Bestandteil dieses Pakets.

## 1. Dateien herunterladen

Aus dem Repository downloads/tv.minilauncher.app_1.5.4_arm.ipk und tools/luna-launcher.py herunterladen und in denselben lokalen Ordner legen. Die Prüfsumme muss dem Download-Manifest entsprechen. Das Werkzeug prüft Paket und ARM-Programmdatei.

## 2. Installieren, ohne Home umzuschalten

Im lokalen Terminal, nicht bereits in der TV-SSH-Shell, eingeben (TV_IP durch die eigene lokale IPv4 ersetzen):

~~~sh
python3 luna-launcher.py --tv TV_IP install --package tv.minilauncher.app_1.5.4_arm.ipk
~~~

Der Helper prüft Root, webOS 4, ARMv7 und das Fehlen einer vorhandenen Installation. Erst nach Eingabe von INSTALLIEREN wird die Anwendung über den webOS-Installationsdienst installiert. Keine Boot-Skripte oder Home-Zuordnungen werden geändert. Bei Abbruch keine Systemdateien bearbeiten.

## 3. App testen und Schreibbereich vorbereiten

Luna Launcher über LGs normale App-Liste oder Homebrew Channel öffnen. Dann lokal:

~~~sh
python3 luna-launcher.py --tv TV_IP prepare
~~~

Der Helper prüft den laufenden App-Prozess, seinen Benutzer und den privaten App-Speicher. Er legt den Datenordner nur bei Bedarf an. Andere App öffnen, Luna erneut öffnen. Teste mindestens:
- Links/rechts und OK; zurück; HDMI und LG-Einstellungen.
- Öffnen der App-Bibliothek, App anheften und zurückkehren.
- Gestaltung speichern, erneut öffnen, QR-Fotoupload im Heimnetz testen.
- Neustart und erneutes Öffnen aus normalem LG Home.

Erst nach diesen Tests optional über Home Chooser Luna als Home wählen. Ein kurz sichtbarer LG Home vor Luna beim Booten kann von der Initialisierung durch Home Chooser und webOS abhängen.

## 4. Rückkehr zu LG Home

Home Chooser öffnen, ursprünglichen LG Home (Ribbon/Fullscreen, abhängig vom Modell) wählen und prüfen. Erst danach Luna über die normale App-Verwaltung deinstallieren. Persönliche App-Daten nicht ungeprüft löschen. Falls nach Home-Wechsel Probleme auftreten, zunächst über Homebrew Channel bzw. SSH den dokumentierten Rückweg von Home Chooser nutzen; keine Systempartitionen beschreiben.

## Diagnose

~~~sh
python3 luna-launcher.py --tv TV_IP diag
~~~

Zeigt Speicher, Uptime, PSS und Launcher-Swap. Für einen Bericht Modell und webOS-Version ergänzen. Keine Benutzer-, Sender-, Konto- oder Netzwerkdaten mitveröffentlichen.
