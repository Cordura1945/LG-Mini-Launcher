// Prueft, ob eine Anfrage wirklich von Alexa kommt, und baut Antworten.
// Ablauf nach Amazons Anleitung "Host a Custom Skill as a Web Service": Adresse des Zertifikats, Zertifikat, Signature-256, Zeitstempel.
// Die Zertifikatskette selbst wird nicht bis zur Wurzel nachgerechnet: Das Zertifikat wird per HTTPS direkt aus Amazons Ablage geholt.

const b64 = (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
function der(d, p) { // ein ASN.1-Element: { art, von, bis }
  let n = d[p + 1], v = p + 2;
  if (n & 128) { let k = n & 127; if (k > 4) throw new Error("DER"); n = 0; while (k--) n = n * 256 + d[v++]; }
  if (v + n > d.length) throw new Error("DER");
  return { art: d[p], ab: p, von: v, bis: v + n };
}
const teile = (d, e) => { const l = []; for (let p = e.von; p < e.bis;) { const x = der(d, p); l.push(x); p = x.bis; } return l; };
const zeit = (d, e) => {
  let s = String.fromCharCode(...d.subarray(e.von, e.bis));
  if (e.art === 0x17) s = (+s.slice(0, 2) < 50 ? "20" : "19") + s;
  return Date.UTC(+s.slice(0, 4), +s.slice(4, 6) - 1, +s.slice(6, 8), +s.slice(8, 10), +s.slice(10, 12), +s.slice(12, 14));
};
export function liesZertifikat(pem) {
  const m = /-----BEGIN CERTIFICATE-----([\s\S]+?)-----END CERTIFICATE-----/.exec(pem);
  if (!m) throw new Error("kein Zertifikat");
  const d = b64(m[1].replace(/\s+/g, "")), f = teile(d, teile(d, der(d, 0))[0]);
  if (f[0].art === 0xa0) f.shift();
  const [, , , gueltig, , spki, ...rest] = f, [ab, bis] = teile(d, gueltig).map((x) => zeit(d, x));
  const namen = [], erw = rest.find((x) => x.art === 0xa3);
  for (const x of erw ? teile(d, teile(d, erw)[0]) : []) {
    const y = teile(d, x), o = d.subarray(y[0].von, y[0].bis);
    if (o.length === 3 && o[0] === 0x55 && o[1] === 0x1d && o[2] === 17)
      for (const n of teile(d, der(d, y[y.length - 1].von))) if (n.art === 0x82) namen.push(String.fromCharCode(...d.subarray(n.von, n.bis)));
  }
  return { ab, bis, namen, spki: d.slice(spki.ab, spki.bis) };
}

let gemerkt = null; // zuletzt benutztes Zertifikat, damit nicht jede Anfrage es neu holt
export async function istAlexa(req, roh) {
  const url = req.headers.get("SignatureCertChainUrl") || "", sig = req.headers.get("Signature-256") || "";
  let u;
  try { u = new URL(url); } catch { return "Zertifikatsadresse fehlt"; }
  if (u.protocol !== "https:" || u.hostname !== "s3.amazonaws.com" || u.port || !u.pathname.startsWith("/echo.api/") || u.username) return "Zertifikatsadresse falsch";
  if (!sig) return "Signatur fehlt";
  try {
    if (!gemerkt || gemerkt.url !== u.href || gemerkt.z.bis < Date.now()) {
      const a = await fetch(u.origin + u.pathname, { redirect: "manual" });
      if (!a.ok) return "Zertifikat nicht ladbar";
      const z = liesZertifikat(await a.text());
      gemerkt = { url: u.href, z, schluessel: await crypto.subtle.importKey("spki", z.spki, { name: "RSASSA-PKCS1-v1_5", hash: "SHA-256" }, false, ["verify"]) };
    }
    const { z, schluessel } = gemerkt, j = Date.now();
    if (j < z.ab || j > z.bis) { gemerkt = null; return "Zertifikat abgelaufen"; }
    if (!z.namen.includes("echo-api.amazon.com")) { gemerkt = null; return "Zertifikat gehoert nicht zu Alexa"; }
    if (!(await crypto.subtle.verify("RSASSA-PKCS1-v1_5", schluessel, b64(sig), roh))) return "Signatur falsch";
  } catch { gemerkt = null; return "Zertifikat oder Signatur unlesbar"; }
  return "";
}

export const antwort = (text, offen = false, nochmal = "") => Response.json({
  version: "1.0",
  response: {
    ...(text ? { outputSpeech: { type: "PlainText", text: text.slice(0, 6000) } } : {}),
    ...(offen ? { reprompt: { outputSpeech: { type: "PlainText", text: nochmal || "Was soll ich machen?" } } } : {}),
    shouldEndSession: !offen,
  },
});
