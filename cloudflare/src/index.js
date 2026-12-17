// Bruecke zwischen Alexa und dem eigenen Fernseher.
//   Alexa  -> POST /alexa    (mit Amazons Signatur)
//   TV     -> POST /tv       wartet bis zu 25 s auf einen Befehl (nur solange Mini-Launcher oder Mini-IPTV offen ist)
//   TV     -> POST /antwort  Rueckmeldung zu einem Befehl, wird vorgelesen
//   TV     -> POST /sage     Satz als Text, zum Testen ohne Alexa
// Gespeichert werden nur: Pruefsumme des TV-Schluessels, Kennung des Skills, Namen der Kacheln. Keine Saetze, keine Antworten.
import { DurableObject } from "cloudflare:workers";
import { antwort, istAlexa } from "./alexa.js";
import { verstehe, findeApp } from "./verstehen.js";
import { SAETZE } from "./saetze.js";

const WARTE_TV = 25000, GUELTIG = 15000, DA = 7000, ANTWORT_TV = 5000, ALEXA_MAX = 6800;
const text = (t, status = 200) => new Response(t, { status, headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" } });
const kurz = (s, n) => String(s ?? "").replace(/[\r\n\t]+/g, " ").trim().slice(0, n);
const schlaf = (ms) => new Promise((r) => setTimeout(r, ms));

export default {
  async fetch(req, env) {
    const u = new URL(req.url), b = () => env.BRUECKE.get(env.BRUECKE.idFromName("tv"));
    if (req.method === "GET" && u.pathname === "/") {
      const s = await b().stand(), z = (ok, t) => `<li>${ok ? "✅" : "⬜️"} ${t}</li>`;
      return new Response(`<!doctype html><html lang=de><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><meta name=robots content=noindex><title>Fernseh Mond</title>
<style>body{background:#0b1c26;color:#fff;font:18px/1.6 system-ui;margin:0;padding:32px;max-width:560px}ul{list-style:none;padding:0}p{color:#b4c6d6}</style>
<h1>🌙 Fernseh Mond</h1><ul>${z(true, "Brücke läuft")}${z(s.tv, "Fernseher gekoppelt")}${z(s.da, "Fernseher ist gerade erreichbar")}${z(s.alexa, "Alexa gekoppelt")}</ul>
<p>Adresse für den Fernseher:<br>${u.origin}</p><p>Adresse für den Alexa-Skill:<br>${u.origin}/alexa</p></html>`, { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });
    }
    if (req.method !== "POST") return text("Nicht gefunden", 404);
    if (+(req.headers.get("content-length") || 0) > 65536) return text("Zu gross", 413);
    const roh = new Uint8Array(await req.arrayBuffer());
    if (roh.length > 65536) return text("Zu gross", 413);

    if (u.pathname === "/alexa") {
      const fehler = await istAlexa(req, roh);
      if (fehler) return text(fehler, 400);
      let a;
      try { a = JSON.parse(new TextDecoder().decode(roh)); } catch { return text("JSON", 400); }
      const alter = Math.abs(Date.now() - Date.parse(a?.request?.timestamp));
      if (!(alter <= 150000)) return text("Zu alt", 400);
      const skill = a?.context?.System?.application?.applicationId || a?.session?.application?.applicationId || "";
      const r = a.request;
      if (r.type === "SessionEndedRequest") return antwort("");
      const l = !(await b().skill(skill)) ? null : await alexa(r, b());
      return l ? antwort(l.sag, l.offen, l.nochmal) : text("Dieser Skill gehoert nicht zu diesem Fernseher", 403);
    }

    const key = /^Bearer ([0-9a-f]{32})$/.exec(req.headers.get("authorization") || "")?.[1];
    if (!key) return text("Schluessel fehlt", 401);
    const summe = [...new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode("mond:" + key)))].map((x) => x.toString(16).padStart(2, "0")).join("");
    if (!(await b().tv(summe))) return text("Mit einem anderen Fernseher gekoppelt", 403);
    const t = new TextDecoder().decode(roh);
    if (u.pathname === "/tv") { const x = await b().warte(t); return x ? text(x) : new Response(null, { status: 204 }); }
    if (u.pathname === "/antwort") { await b().rueckmeldung(+u.searchParams.get("nr") || 0, kurz(t, 900)); return text("ok"); }
    if (u.pathname === "/sage") return text((await b().tu(kurz(t, 300))).sag);
    return text("Nicht gefunden", 404);
  },
};

async function alexa(r, b) {
  const hilfe = "Sag zum Beispiel: Spiele RTL. Was läuft um 20 Uhr 15? Oder: Öffne Netflix.";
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
    ctx.blockConcurrencyWhile(async () => {
      const s = ctx.storage;
      if ((await s.get("kopplung")) !== env.KOPPLUNG) { await s.delete(["tv", "skill"]); await s.put("kopplung", env.KOPPLUNG ?? ""); }
      this.tvSumme = await s.get("tv");
      this.skillId = await s.get("skill");
      this.apps = (await s.get("apps")) || [];
    });
  }
  da() { return this.wartend.length > 0 || Date.now() - this.gesehen < DA; }
  stand() { return { tv: !!this.tvSumme, alexa: !!this.skillId, da: this.da() }; }
  async tv(summe) { // Der erste Fernseher gewinnt, danach gilt nur noch sein Schluessel
    if (!this.tvSumme) { this.tvSumme = summe; await this.ctx.storage.put("tv", summe); }
    return this.tvSumme === summe;
  }
  async skill(id) { // Ebenso der erste Skill, aber erst wenn der Fernseher gekoppelt ist
    if (!/^amzn1\.ask\.skill\.[0-9a-f-]{36}$/.test(id) || !this.tvSumme) return false;
    if (!this.skillId) { this.skillId = id; await this.ctx.storage.put("skill", id); }
    return this.skillId === id;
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
    const r = await this.schickeUndWarte(a.art, a.wert, satz);
    return { sag: r ?? "Der Fernseher hat nicht geantwortet. Versuch es bitte noch einmal." };
  }
  async frageKI(satz) {
    if (!this.env.AI) return { fehler: "Freie Fragen sind noch nicht eingeschaltet." };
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
