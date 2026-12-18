# 🌙 Fernseh Mond – Alexa optional einrichten

**Deutsch** | [English](ALEXA.en.md)

Du brauchst keinen Account des Launcher-Entwicklers. Der Launcher arbeitet vollständig lokal, solange du diese optionale Verbindung nicht einrichtest.

## So funktioniert es

Alexa/Echo → eigener privater Custom Skill → eigene AWS-Lambda-Funktion → eigener Cloudflare Worker → eigener LG-TV (ausgehende HTTPS-Verbindung).

Der Fernseher muss nicht aus dem Internet erreichbar sein. Keine Portfreigabe. Der Worker nimmt nur Anfragen mit den vorher eingerichteten Geheimnissen an. Die Lambda-Funktion akzeptiert die festgelegte Skill-ID und leitet Alexa-Anfragen weiter. Der Mond am TV zeigt den Zustand, sofern der Launcher offen ist.

## 1. Alexa-Skill anlegen

1. https://developer.amazon.com/alexa/console/ask öffnen und mit dem Amazon-Konto anmelden, das auch mit deinem Echo verknüpft ist.
2. **Create Skill** → Name „Fernseh Mond“, Sprache Deutsch (DE), Typ **Custom**, Provisioning **Provision your own** (eigener Endpoint), Vorlage ohne vorgegebenes Modell.
3. Skill-ID in der Developer Console kopieren. Sie beginnt mit amzn1.ask.skill. und bleibt dieselbe.
4. Unter Build → Interaction Model → JSON Editor den Inhalt von [de-DE.json](../voice/alexa/de-DE.json) einfügen, speichern und **Build Model** starten. Aufrufname: fernseh mond. Bei abweichenden Console-Menüs siehe [Amazon Custom Skills](https://developer.amazon.com/en-US/docs/alexa/custom-skills/understanding-custom-skills.html).

## 2. Eigene Cloudflare-Brücke erstellen

Benötigt Cloudflare-Konto, Node.js (LTS) und den Ordner voice dieses Repositories. Keine Kopplung mit einem fremden Worker. In einem lokalen Terminal:

~~~sh
cd voice
npm install
npx wrangler login
~~~

Zwei **unterschiedliche** zufällige Schlüssel erzeugen (nicht als Chat-Nachricht senden):

~~~sh
python3 -c "import secrets; print(secrets.token_hex(16))"
python3 -c "import secrets; print(secrets.token_hex(32))"
~~~

Der erste ist TV_KEY (32 Hex-Zeichen), der zweite ALEXA_TOKEN (64 Hex-Zeichen). Privat und sicher aufbewahren. Anschließend den kostenlosen Workers-Tarif wählen, Worker deployen und die Secrets setzen:

~~~sh
npx wrangler deploy
npx wrangler secret put TV_KEY
npx wrangler secret put ALEXA_TOKEN
npx wrangler secret put SKILL_ID
~~~

Jeweils den entsprechenden Schlüssel bzw. die Skill-ID bei der Eingabe einfügen. Die öffentliche URL endet typischerweise auf .workers.dev. Nur die eigene Worker-URL verwenden. Im Browser öffnen: vor Abschluss der Secret-Einrichtung liefert die Brücke 503; danach steht dort „Bruecke eingerichtet“. Das bestätigt noch nicht die TV-Verbindung. Nicht die frühere Entwicklungsbrücke im Ordner cloudflare benutzen.

[Cloudflare Workers Secrets](https://developers.cloudflare.com/workers/configuration/secrets/) · [Tarife und Limits](https://developers.cloudflare.com/workers/platform/pricing/)

## 3. AWS Lambda – sicherer Skill-Endpunkt

In der AWS-Konsole ein eigenes Konto verwenden:

1. AWS Lambda in der für europäische Alexa Custom Skills vorgesehenen Region **EU (Ireland), eu-west-1** öffnen. Neue Funktion, Name z.B. luna-launcher-voice, unterstützte Node.js-LTS-Laufzeit (22 oder neuer) und Standard-Ausführungsrolle. Nicht in ein VPC-Netzwerk ohne Internet-Ausgang legen.
2. Im Code-Editor die Datei index.mjs mit [diesem Code](../voice/lambda/index.mjs) befüllen, Deploy drücken. Handler: index.handler. Timeout: 10 Sekunden. Keine öffentliche Function URL erstellen.
3. Configuration → Environment variables: **BRIDGE_URL** = deine Worker-HTTPS-Adresse ohne Pfad, **ALEXA_TOKEN** = zweiter Schlüssel, **SKILL_ID** = Skill-ID.
4. Add trigger → Alexa Skills Kit, **Skill ID verification aktivieren** und genau die eigene Skill-ID eintragen. Keine anderen Trigger/öffentlichen Berechtigungen.
5. Die ARN der Lambda-Funktion kopieren. In Alexa Developer Console → Build → Endpoint → AWS Lambda ARN, als Default Region (bzw. Europe) einfügen und speichern.
6. Alexa Developer Console → Test → Development. Der Skill bleibt im Entwicklungsmodus für dein eigenes Konto; eine öffentliche Alexa-Skill-Veröffentlichung ist nicht nötig.

[Amazon: Alexa Skill mit AWS Lambda hosten](https://developer.amazon.com/en-US/docs/alexa/custom-skills/host-a-custom-skill-as-an-aws-lambda-function.html)

## 4. TV koppeln

Luna Launcher auf dem TV öffnen. Das lokale Werkzeug aus der Installationsanleitung nutzen:

~~~sh
python3 luna-launcher.py --tv TV_IP voice-config
~~~

Eigene Worker-URL und TV_KEY eingeben. Der Schlüssel wird über SSH übertragen und nur für den App-Benutzer lesbar gespeichert. Eine andere App öffnen, wieder Luna starten, dann etwa 10 Sekunden warten.

Im Alexa-Test „öffne fernseh mond“ eingeben. Falls der Fernseher erreichbar ist, antwortet der Mond. Dann „öffne Netflix“ oder „öffne YouTube“ (App muss installiert und auf der Startseite sein). Am Echo: „Alexa, öffne Fernseh Mond“.

Die Brücke ist auf genau den eigenen Skill und TV-Schlüssel beschränkt. Ein Wechsel des Geräts erfolgt über neue Secrets, nicht durch einen öffentlichen Kopplungslink.

## 5. Freie KI-Fragen und IPTV

Standardmäßig sind freie KI-Fragen deaktiviert. Feste App-Sprachbefehle benötigen kein KI-Modell. Optional erst die gültigen Workers-AI-Modelle und Kosten prüfen, dann AI_ENABLED in wrangler.jsonc auf 1 setzen, Modellnamen prüfen und neu deployen. Bei Aktivierung werden freie Fragen und die Namen der Startkacheln an Workers AI übermittelt. Nicht alle Alexa-Befehle sind mit dem reinen Launcher möglich: Sender, EPG, Filme, Serien oder Erinnerungen benötigen die separat eingerichtete kompatible Luna IPTV-App; diese ist nicht Teil dieser Beta.

## 6. Kosten, Daten und Abschaltung

Cloudflare Workers Free hat Nutzungsgrenzen; häufiges Polling und Workers AI können Kontingente ausschöpfen. AWS Lambda und CloudWatch besitzen eigene Tarife, Freikontingente und mögliche Gebühren. Vor Aktivierung die aktuellen Konditionen und Budgetwarnungen prüfen. Keine Garantie für dauerhaft 0 €.

- [AWS Lambda Preise](https://aws.amazon.com/lambda/pricing/)
- [Workers AI Preise](https://developers.cloudflare.com/workers-ai/platform/pricing/)

Die Brücke speichert die gemeldeten App-Namen im Durable Object; Anfragen und Antworten werden nicht bewusst dauerhaft gespeichert. Amazon verarbeitet Sprachaufnahmen nach seinen eigenen Bedingungen. Cloudflare und AWS verarbeiten Netzwerk-/Betriebsdaten. Das Worker-Logging ist in der Vorlage deaktiviert; CloudWatch-Aufbewahrung und Zugriff selbst prüfen. Gib keine URLs mit Zugangsdaten ein und veröffentliche keine Secrets.

Abschalten:

~~~sh
python3 luna-launcher.py --tv TV_IP voice-off
~~~

Launcher beenden und neu öffnen. Worker-Secrets widerrufen oder Worker löschen (ggf. Durable-Object-Daten entfernen); Lambda und den privaten Alexa-Skill deaktivieren/löschen. Keine Auswirkung auf die lokale Startoberfläche.

**Beta-Status:** Schlüssel- und Skill-Prüfung sowie einfache Befehlsinterpretation wurden lokal getestet. Die neue Lambda-/Worker-Kette und Erstinstallation wurden noch nicht mit einem echten TV und Echo Ende-zu-Ende verifiziert. Bei Problemen zunächst den Alexa-Developer-Test nutzen, nie Schlüssel oder Rohereignisse veröffentlichen.
