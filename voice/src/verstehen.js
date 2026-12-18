// Feste Befehle auf Deutsch, ohne KI. verstehe(text, apps) -> { art, wert } oder null.
// art: sender, app, film, serie, suche, jetzt, danach, um, erinnere, taste

const ZAHL = { null: 0, ein: 1, eins: 1, eine: 1, zwei: 2, zwo: 2, drei: 3, vier: 4, fünf: 5, sechs: 6, sieben: 7, acht: 8, neun: 9, zehn: 10, elf: 11, zwölf: 12,
  dreizehn: 13, vierzehn: 14, fünfzehn: 15, sechzehn: 16, siebzehn: 17, achtzehn: 18, neunzehn: 19 };
const ZEHNER = { zwanzig: 20, dreißig: 30, dreissig: 30, vierzig: 40, fünfzig: 50 };

export function zahl(w) {
  if (/^\d{1,4}$/.test(w)) return +w;
  if (w in ZAHL) return ZAHL[w];
  if (w in ZEHNER) return ZEHNER[w];
  const m = /^(.+)und(zwanzig|dreißig|dreissig|vierzig|fünfzig)$/.exec(w);
  return m && m[1] in ZAHL ? ZAHL[m[1]] + ZEHNER[m[2]] : -1;
}

// Findet eine Uhrzeit und gibt { h, m, rest } zurueck. Ohne Angabe "morgens" zaehlen 1 bis 11 als Abend, wie beim Fernsehen ueblich.
export function uhrzeit(t) {
  const W = "([a-zäöüß]+|\\d{1,2})";
  let x, h = -1, m = 0;
  if ((x = /\b(?:um |gegen |ab )?(\d{1,2})[:.](\d{2})(?: uhr)?\b/.exec(t))) { h = +x[1]; m = +x[2]; }
  else if ((x = new RegExp(`(?:um |gegen |ab )?(?<![a-zäöüß])${W} uhr(?: ${W}(?![a-zäöüß]))?`).exec(t))) {
    h = zahl(x[1]);
    const mm = x[2] ? zahl(x[2]) : 0;
    if (x[2] && mm < 0) x = [x[0].slice(0, x[0].length - x[2].length), x[1]];
    m = Math.max(0, mm);
  } else if ((x = new RegExp(`(?:um |gegen |ab )?(viertel nach|viertel vor|halb|kurz nach) ${W}`).exec(t))) {
    h = zahl(x[2]);
    if (h >= 0) { if (x[1] === "viertel nach") m = 15; else if (x[1] === "viertel vor") { h--; m = 45; } else if (x[1] === "halb") { h--; m = 30; } }
  } else if ((x = new RegExp(`(?:um|gegen|ab) ${W}(?= |$)`).exec(t))) h = zahl(x[1]);
  if (!x || h < 0 || h > 24 || m > 59) return null;
  const frueh = /\b(morgens|vormittags?|früh|nachts)\b/.test(t);
  if (h >= 1 && h <= 11 && !frueh && !/^0/.test(x[1])) h += 12;
  return { h: h % 24, m, rest: t.replace(x[0], " ").replace(/\b(morgens|vormittags?|früh|nachts|abends|uhr)\b/g, " ").replace(/\s+/g, " ").trim() };
}

const glatt = (s) => s.toLowerCase().replace(/\+/g, " plus ").replace(/[„“"'’!?;,]/g, " ").replace(/\.(?!\d)/g, " ").replace(/\s+/g, " ").trim();
export const schluessel = (s) => { // "Sat eins", "SAT.1" und "sat 1" sollen gleich sein
  let t = s.toLowerCase().replace(/\+/g, "plus").replace(/&/g, "und").replace(/ä/g, "ae").replace(/ö/g, "oe").replace(/ü/g, "ue").replace(/ß/g, "ss").replace(/[^a-z0-9]/g, "");
  for (const [w, z] of [["eins", 1], ["zwei", 2], ["drei", 3], ["vier", 4], ["fuenf", 5], ["sechs", 6], ["sieben", 7], ["acht", 8], ["neun", 9]]) t = t.replaceAll(w, z);
  return t;
};

const APP_NAMEN = { netflix: ["netflix"], youtube: ["youtube", "jutjub"], primevideo: ["prime", "amazonprime", "amazonvideo", "amazon"], rtlplus: ["rtlplus"], miniiptv: ["miniiptv", "iptv", "iptvapp", "miniiptvapp"],
  hdmi: ["hdmi"], lgstore: ["store", "appstore"], einstellungen: ["einstellungen", "lgeinstellungen"], homebrew: ["homebrewchannel"] };

const SCHOEN = { netflix: "Netflix", youtube: "YouTube", primevideo: "Prime Video", rtlplus: "RTL+", miniiptv: "Mini-IPTV", hdmi: "HDMI", lgstore: "LG Store", einstellungen: "Einstellungen", homebrew: "Homebrew" };

export function findeApp(name, apps) {
  const k = schluessel(name.replace(/^(die|das|den|der) /, "").replace(/ ?app$/, ""));
  if (!k) return null;
  if (/^(minilauncher|launcher|startseite|startbildschirm|home|hauptmenue|menue)$/.test(k)) return "Mini-Launcher";
  for (const a of apps) if (schluessel(a) === k) return a;
  for (const a of apps) { const s = schluessel(a); if ((APP_NAMEN[s] || []).includes(k)) return a; }
  for (const [s, l] of Object.entries(APP_NAMEN)) if (l.includes(k)) return apps.find((a) => schluessel(a).startsWith(s)) || SCHOEN[s];
  return null;
}

const TAG = (t) => (/(^| )übermorgen\b/.test(t) ? 2 : /\bmorgen\b/.test(t) ? 1 : 0);
const nurSender = (t) => t.replace(/(^| )übermorgen\b/g, " ").replace(/\b(heute|morgen|abend|nachmittag|mittag|nacht|jetzt|gerade|grade|momentan|im moment|aktuell|denn|so|alles|eigentlich|danach|später|nachher|als nächstes|im fernsehen|im tv)\b/g, " ")
  .replace(/\s+/g, " ").trim().replace(/^(auf|bei|im|in|am)\b ?(dem |der |den )?/, "").replace(/^(sender|kanal|programm) /, "").trim();
const z2 = (n) => String(n).padStart(2, "0");

export function verstehe(roh, apps = []) {
  let t = glatt(roh);
  t = t.replace(/\b(bitte|mal|doch|eben|schnell)\b/g, " ").replace(/\s+/g, " ").trim()
    .replace(/^(kannst|könntest|würdest) du (mir )?/, "").replace(/^(ich (will|möchte|würde gern|würde gerne) )/, "")
    .replace(/^(dass|das) (er|du) (soll )?/, "").replace(/^(er|du) soll(st)? /, "")
    .replace(/ (im|in|in der|über|mit|auf) (der |dem )?mini[- ]?(iptv|i p t v)( app)?/, "").replace(/ (auf|an) dem (fernseher|tv)| am (fernseher|tv)/, "").trim();
  if (!t) return null;
  let m;

  if (/^(pause|pausieren?|anhalten|halt an|stopp|bild anhalten)$/.test(t)) return { art: "taste", wert: "pause" };
  if (/^(weiter|fortsetzen|weiterspielen|spiel(e|en)? weiter|play)$/.test(t)) return { art: "taste", wert: "weiter" };
  if (/^((ein|eins|einen|nächster|nächsten|nächste) (sender |kanal |programm )?weiter|(den )?nächste[rn]? (sender|kanal|programm)|umschalten|sender weiter|schalt(e)? (um|weiter)|weiterschalten|schalte? (auf )?(den )?nächsten (sender|kanal))$/.test(t)) return { art: "taste", wert: "naechster" };
  if (/^((den )?vorige[rn]? (sender|kanal)|sender zurück|(den )?vorherige[rn]? (sender|kanal)|einen? (sender )?zurück|schalte? (auf )?(den )?vorigen (sender|kanal))$/.test(t)) return { art: "taste", wert: "voriger" };
  if (/^((den )?letzte[rn]? (sender|kanal)|zurückschalten|schalte? zurück|schalte? (auf )?(den )?letzten (sender|kanal))$/.test(t)) return { art: "taste", wert: "letzter" };
  if (/^((zeige?|öffne|mach) )?(mir )?(das |die )?(tv[- ]?programm|fernsehprogramm|programm|programmübersicht|epg|programmzeitung)( an| auf)?$/.test(t)) return { art: "taste", wert: "programm" };
  if (/^((zeige?|öffne) )?(mir )?(die )?sender(liste)?( an)?$/.test(t)) return { art: "taste", wert: "liste" };
  if (/^(geh |zurück )?(nach hause|zur startseite|zum startbildschirm|zum launcher|home|startseite)$/.test(t)) return { art: "app", wert: "Mini-Launcher" };

  if ((m = /^erinner(?:e|n)? (?:mich )?(?:an )?(?:die |den |das |der )?(?:sendung )?(.+)$/.exec(t))) return { art: "erinnere", wert: m[1] };

  if ((m = /^(?:was|welche sendung|welcher film)\s+(?:läuft|kommt|gibt es|gibts|gibt's|ist|spielt|zeigt)\b(.*)$/.exec(t)) && !/^was (ist|gibt es|gibts|spielt|zeigt) (?!(jetzt|gerade|auf|um|heute (abend|um|auf)|morgen (abend|um|auf)|im (tv|fernsehen|ersten|zweiten))\b)/.test(t)) {
    const r = m[1].trim(), u = uhrzeit(r), tag = TAG(r);
    if (u) return { art: "um", wert: `${tag} ${z2(u.h)}:${z2(u.m)} ${nurSender(u.rest)}`.trim() };
    if (/\b(danach|später|nachher|als nächstes)\b/.test(r)) return { art: "danach", wert: nurSender(r) };
    if (tag || /\babend\b/.test(r)) return { art: "um", wert: `${tag} 20:15 ${nurSender(r)}`.trim() };
    return { art: "jetzt", wert: nurSender(r) };
  }
  if (/^(was schaue ich( gerade)?|wie heißt (der|die|das) (film|serie|sendung))$/.test(t)) return { art: "jetzt", wert: "" };

  if ((m = /^(?:suche?|finde|such) (?:mir )?(?:nach )?(?:dem |der |den |die |das |einen |einem )?(film |serie )?(.+)$/.exec(t))) return { art: "suche", wert: (m[1] ? m[1].trim() + ":" : "") + m[2] };

  if ((m = /^(?:spiele?|starte?|schaue?|zeige?|öffne|mach)\s+(?:mir )?(?:den |die |einen |eine )?(film|serie)\s+(.+?)(?:\s+(?:an|ab|auf|ein))?$/.exec(t))) return { art: m[1], wert: m[2] };

  if ((m = /^(?:(spiele?n?|starten?|schauen?|zeigen?|mach|öffnen?|sehen|gucken?)|schalte?n?(?: um| rüber)?|wechseln?|wechsle|geh|gehe)\s+(?:mir )?(?:(?:auf|zu|zum|in|nach)\s+)?(?:den |die |das |dem |der )?(sender |kanal |programm |app )?(?:den |die |das )?(.+?)(?:\s+(?:an|ab|auf|ein|um|öffnen|starten|schauen|sehen))?$/.exec(t))) {
    const was = m[3].trim(), art = (m[2] || "").trim();
    const a = art === "sender" || art === "kanal" || art === "programm" ? null : findeApp(was, apps);
    if (a) return { art: "app", wert: a };
    if (art === "app") return { art: "app", wert: was };
    // Lange Wuensche ohne das Wort "Sender" ("spiele etwas Lustiges fuer Kinder") soll lieber die KI deuten
    if (art || (was.split(" ").length <= 4 && !/\b(etwas|was|irgend\w*|einen|eine|ein|musik|lustig\w*|spannend\w*)\b/.test(was))) return { art: "sender", wert: /^(nummer )?\S+$/.test(was) && zahl(was.replace("nummer ", "")) > 0 ? String(zahl(was.replace("nummer ", ""))) : was };
    return null;
  }
  // Nur ein Name: "Netflix", "RTL einschalten", "(ich will) RTL schauen"
  if (!/^(wie|was|wer|wo|wann|warum|wieso|welche[rs]?|womit|woher|soll|darf|kann) /.test(t) && (m = /^(.+?) (?:an|ein|einschalten|anmachen|öffnen|starten|aufmachen|anschalten|schauen|anschauen|sehen|gucken)$/.exec(t))) { const a = findeApp(m[1], apps); return a ? { art: "app", wert: a } : { art: "sender", wert: m[1].replace(/^(den |die )?(sender|kanal) /, "") }; }
  const a = findeApp(t, apps);
  return a ? { art: "app", wert: a } : null;
}

