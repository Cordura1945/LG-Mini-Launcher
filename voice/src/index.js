import { DurableObject } from "cloudflare:workers";
import { authorized, alexaEvent, configured } from "./auth.js";
import { antwort } from "./antwort.js";
import { verstehe, findeApp } from "./verstehen.js";
import { SAETZE } from "./saetze.js";

const WARTE_TV = 25000, GUELTIG = 15000, DA = 7000, ANTWORT_TV = 5000, ALEXA_MAX = 6800;
const text = (t, status = 200) => new Response(t, { status, headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" } });
const kurz = (s, n) => String(s ?? "").replace(/[\r\n\t]+/g, " ").trim().slice(0, n);
const schlaf = (ms) => new Promise((r) => setTimeout(r, ms));

export default {
  async fetch(req, env) {
    const u = new URL(req.url);
    const b = () => env.BRUECKE.get(env.BRUECKE.idFromName("tv"));
    if (!configured(env)) return text("Bruecke noch nicht eingerichtet", 503);
    if (req.method === "GET" && u.pathname === "/") return text("Luna Launcher: Bruecke eingerichtet. TV-Erreichbarkeit nur im Alexa-Test pruefen.");
    if (req.method !== "POST" || !["/alexa", "/tv", "/antwort"].includes(u.pathname)) return text("Nicht gefunden", 404);
    if (!authorized(req.headers.get("authorization"), u.pathname === "/alexa" ? env.ALEXA_TOKEN : env.TV_KEY)) return text("Nicht autorisiert", 403);
    if (+(req.headers.get("content-length") || 0) > 65536) return text("Zu gross", 413);
    const reader = req.body?.getReader();
    let chunks = [], size = 0;
    if (reader) {
      while (true) {
        const {done, value} = await reader.read();
        if (done) break;
        size += value.byteLength;
        if (size > 65536) { await reader.cancel(); return text("Zu gross", 413); }
        chunks.push(value);
      }
    }
    const roh = new Uint8Array(size);
    let offset = 0; for (const c of chunks) { roh.set(c, offset); offset += c.byteLength; }
    const t = new TextDecoder().decode(roh);
    if (u.pathname === "/alexa") {
      let a; try { a = JSON.parse(t); } catch { return text("JSON",400); }
      if (!alexaEvent(a, env.SKILL_ID)) return text("Skill oder Anfrage ungueltig",403);
      if (!await b().einmal(a.request.requestId)) return text("Anfrage bereits verarbeitet",409);
      const r = a.request;
      if (r.type === "SessionEndedRequest") return antwort("");
      const l = await alexa(r, b());
      return antwort(l.sag, l.offen, l.nochmal);
    }
    if (u.pathname === "/tv") { const x = await b().warte(t); return x ? text(x) : new Response(null, {status:204}); }
    await b().rueckmeldung(+u.searchParams.get("nr") || 0, kurz(t,900));
    return text("ok");
  },
};

async function alexa(r, b) {
  const hilfe = "Sag zum Beispiel: Öffne YouTube. Oder: Öffne Netflix.";
  if (r.type === "LaunchRequest") {
    const da = await b.hallo();
    return { sag: da ? "Ja?" : "Ja? Dein Fernseher ist gerade nicht verbunden. Drück die Home-Taste, dann bin ich da.", offen: true, nochmal: hilfe };
  }
  if (r.type !== "IntentRequest") return { sag: "" };
  const n = r.intent?.name || "";
  if (n === "AMAZON.HelpIntent") return { sag: hilfe, offen: true, nochmal: hilfe };
  if (n === "AMAZON.StopIntent" || n === "AMAZON.CancelIntent" || n === "AMAZON.NavigateHomeIntent") return { sag: "" };
  const fest = { "AMAZON.PauseIntent": "pause", "AMAZON.ResumeIntent": "weiter", "AMAZON.NextIntent": "nächster sender", "AMAZON.PreviousIntent": "voriger sender" }[n];
  const wort = r.intent?.slots?.text?.value;
  const satz = fest || (n in SAETZE ? `${SAETZE[n]} ${wort || ""}`.trim() : "");
  if (!satz) return { sag: "Das habe ich nicht verstanden. " + hilfe, offen: true, nochmal: hilfe };
  return await b.tu(kurz(satz, 300));
}

const REGELN = (apps) => `Du bist der Mond, ein Sprachassistent auf einem Fernseher. Du antwortest auf Deutsch.
Heute ist ${new Date().toLocaleString("de-DE", { timeZone: "Europe/Berlin", dateStyle: "full", timeStyle: "short" })}.
Der Satz kommt aus einer Spracherkennung und kann Hörfehler enthalten. Antworte NUR mit einem JSON-Objekt: {"art":"...","wert":"..."}
art ist genau eines davon:
- "sender": einen Fernsehsender einschalten, wert = Name des Senders
- "app": eine App öffnen, wert = eine von: ${apps.join(", ") || "Mini-IPTV"}, Mini-Launcher
- "film" oder "serie": abspielen, wert = Titel
- "suche": im Fernsehprogramm, in Filmen und Serien suchen, wert = ein bis drei Suchwörter
- "jetzt": was gerade läuft, wert = Sender oder leer
- "erinnere": an eine Sendung erinnern, wert = Titel der Sendung
- "antwort": alles andere, wert = deine Antwort, höchstens zwei kurze Sätze, gut vorlesbar, ohne Sonderzeichen. Weißt du etwas nicht sicher oder könnte es sich geändert haben, sag das.`;
const ARTEN = new Set(["sender", "app", "film", "serie", "suche", "jetzt", "danach", "erinnere", "antwort"]);

export function liesKI(a) { // Antwort des Modells: JSON, auch wenn Text drumherum steht
  const roh = typeof a === "string" ? a : a?.choices?.[0]?.message?.content ?? a?.response ?? "";
  if (roh && typeof roh === "object") return ARTEN.has(roh.art) ? { art: roh.art, wert: kurz(roh.wert, 700) } : null;
  const s = String(roh).replace(/<think>[\s\S]*?<\/think>/g, ""), i = s.indexOf("{"), j = s.lastIndexOf("}");
  if (i >= 0 && j > i) try { const o = JSON.parse(s.slice(i, j + 1)); if (ARTEN.has(o.art)) return { art: o.art, wert: kurz(o.wert, 700) }; } catch { /* unten */ }
  return s.trim() && i < 0 ? { art: "antwort", wert: kurz(s, 700) } : null;
}

export class Bruecke extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.wartend = []; // { wer, fertig }
    this.offen = [];   // Befehle, die noch kein Fernseher geholt hat: { nr, art, wert, frage, seit }
    this.fragen = new Map(); // nr -> Funktion, die auf die Rueckmeldung wartet
    this.nr = Math.floor(Date.now() / 1000);
    this.gesehen = 0;
    this.werDa = "";
    this.apps = [];
    this.ids = new Map();
    ctx.blockConcurrencyWhile(async () => { this.apps = (await ctx.storage.get("apps")) || []; });
  }
  da() { return this.wartend.length > 0 || Date.now() - this.gesehen < DA; }
  einmal(id) {
    const now = Date.now();
    for (const [k,v] of this.ids) if (now-v > 300000) this.ids.delete(k);
    if (this.ids.has(id) || this.ids.size >= 1000) return false;
    this.ids.set(id,now);
    return true;
  }

  async warte(t) {
    const wer = /^wer=(launcher|iptv)$/m.exec(t)?.[1] || "launcher";
    const apps = [...t.matchAll(/^app=(.+)$/gm)].map((m) => kurz(m[1], 40)).filter(Boolean).slice(0, 12);
    if (apps.length && JSON.stringify(apps) !== JSON.stringify(this.apps)) { this.apps = apps; await this.ctx.storage.put("apps", apps); }
    this.gesehen = Date.now();
    this.werDa = wer;
    for (const w of this.wartend.splice(0)) w.fertig(""); // Es gibt nur einen Fernseher, eine alte Verbindung ist tot
    const x = this.hole();
    if (x) return x;
    const e = await new Promise((fertig) => {
      const w = { wer, fertig: (v) => { clearTimeout(uhr); fertig(v); } };
      const uhr = setTimeout(() => { this.wartend = this.wartend.filter((y) => y !== w); fertig(""); }, WARTE_TV);
      this.wartend.push(w);
    });
    this.gesehen = Date.now();
    return e;
  }
  hole() {
    this.offen = this.offen.filter((b) => Date.now() - b.seit < GUELTIG);
    const b = this.offen.shift();
    return b ? `${b.nr} ${b.art}\n${b.wert}\n${b.frage}\n` : "";
  }
  schicke(art, wert, frage) {
    const nr = ++this.nr;
    this.offen.push({ nr, art, wert: kurz(wert, 700), frage: kurz(frage, 300).replace(/^./u, (c) => c.toUpperCase()), seit: Date.now() });
    if (this.offen.length > 8) this.offen.shift();
    const w = this.wartend.shift();
    if (w) w.fertig(this.hole());
    return nr;
  }
  async schickeUndWarte(art, wert, frage, ms = ANTWORT_TV) {
    const nr = this.schicke(art, wert, frage);
    const a = await Promise.race([new Promise((r) => this.fragen.set(nr, r)), schlaf(ms).then(() => null)]);
    this.fragen.delete(nr);
    this.offen = this.offen.filter((b) => b.nr !== nr); // Was zu spaet kaeme, soll auch nicht mehr passieren
    return a;
  }
  rueckmeldung(nr, t) { this.gesehen = Date.now(); this.fragen.get(nr)?.(t); }

  hallo() { const d = this.da(); if (d) this.schicke("hallo", "", ""); return d; }

  async tu(satz) {
    const a = verstehe(satz, this.apps);
    if (a) return this.befehl(a, satz);
    if (this.da()) this.schicke("denkt", "", satz);
    const ki = this.frageKI(satz);
    const l = await Promise.race([ki, schlaf(ALEXA_MAX).then(() => undefined)]);
    if (l === undefined) { // Alexa wartet hoechstens acht Sekunden
      this.ctx.waitUntil(ki.then((x) => { if (x && this.da()) this.schicke("zeige", x.art === "antwort" ? x.wert : "Bitte sag es noch einmal etwas anders.", satz); }));
      return { sag: this.da() ? "Einen Moment, die Antwort kommt gleich auf den Fernseher." : "Das hat zu lange gedauert. Frag mich bitte noch einmal." };
    }
    if (!l) { if (this.da()) this.schicke("zeige", "Das habe ich leider nicht verstanden.", satz); return { sag: "Das habe ich leider nicht verstanden." }; }
    if (l.fehler) { if (this.da()) this.schicke("zeige", l.fehler, satz); return { sag: l.fehler }; }
    if (l.art === "antwort") { if (this.da()) this.schicke("zeige", l.wert, satz); return { sag: l.wert }; }
    if (l.art === "app") l.wert = findeApp(l.wert, this.apps) || l.wert;
    return this.befehl(l, satz);
  }
  async befehl(a, satz) {
    if (!this.da()) return { sag: "Dein Fernseher ist gerade nicht verbunden. Drück die Home-Taste, damit der Launcher offen ist, und sag es noch einmal." };
    if (a.art !== "app" && this.werDa !== "iptv" && !this.apps.some(n => /(?:luna|mini)[ -]?iptv/i.test(n))) return { sag: "Dafür brauchst du die separat eingerichtete Luna IPTV App." };
    if (a.art === "app" && a.wert !== "Mini-Launcher" && !this.apps.some(n => n.toLowerCase() === a.wert.toLowerCase())) return { sag: "Diese App muss zuerst auf die Startseite." };
    const r = await this.schickeUndWarte(a.art, a.wert, satz);
    return { sag: r ?? "Der Fernseher hat nicht geantwortet. Versuch es bitte noch einmal." };
  }
  async frageKI(satz) {
    if (this.env.AI_ENABLED !== "1" || !this.env.AI) return { fehler: "Freie Fragen sind noch nicht eingeschaltet." };
    let letzter = "";
    for (const modell of String(this.env.KI_MODELLE || "").split(",").map((s) => s.trim()).filter(Boolean)) {
      try {
        const a = await this.env.AI.run(modell, { messages: [{ role: "system", content: REGELN(this.apps) }, { role: "user", content: satz }], max_tokens: 300, temperature: 0.2, chat_template_kwargs: { enable_thinking: false } });
        const l = liesKI(a);
        if (l) return l;
      } catch (e) { letzter = String(e?.message || e); }
    }
    if (/neuron|allocation|limit|quota|4006|429/i.test(letzter)) return { fehler: "Die freien Fragen für heute sind aufgebraucht. Sender, Apps und Programm gehen weiter." };
    return letzter ? { fehler: "Die KI antwortet gerade nicht. Versuch es gleich noch einmal." } : null;
  }
}

