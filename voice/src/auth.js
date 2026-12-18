export function configured(env) {
  return /^[a-f0-9]{32}$/.test(env.TV_KEY || "") && /^[a-f0-9]{64}$/.test(env.ALEXA_TOKEN || "") &&
    /^amzn1\.ask\.skill\.[a-f0-9-]{36}$/.test(env.SKILL_ID || "");
}
export function authorized(header, key) {
  if (!key || header?.length !== key.length + 7) return false;
  const expected = "Bearer " + key;
  let diff = 0;
  for (let i=0;i<expected.length;i++) diff |= header.charCodeAt(i) ^ expected.charCodeAt(i);
  return diff === 0;
}
export function alexaEvent(a, skill, now=Date.now()) {
  const app = a?.context?.System?.application?.applicationId || a?.session?.application?.applicationId;
  return !!skill && app === skill && Math.abs(now-Date.parse(a?.request?.timestamp)) <= 150000 &&
    typeof a?.request?.requestId === "string" && a.request.requestId.length > 0 && a.request.requestId.length <= 256 &&
    ["LaunchRequest","IntentRequest","SessionEndedRequest"].includes(a.request.type);
}
