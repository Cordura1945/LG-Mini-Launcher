# Fernseh Mond – Brücke zwischen Alexa und dem LG-Fernseher

[![Deploy to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/Cordura1945/LG-Mini-Launcher/tree/main/cloudflare)

Läuft im Gratis-Tarif von Cloudflare (Workers Free). Es werden keine Schlüssel eingetragen:
Der erste Fernseher, der sich meldet, wird gekoppelt, danach der erste Alexa-Skill. Alle anderen werden abgelehnt.
Neu koppeln: in den Einstellungen des Workers die Variable `KOPPLUNG` ändern.

Gespeichert werden nur die Prüfsumme des TV-Schlüssels, die Skill-Kennung und die Namen der Kacheln – keine Sätze, keine Antworten.
Freie Fragen beantwortet Workers AI. Dafür gehen der gesprochene Satz und die Kachelnamen an das Modell, sonst nichts.
