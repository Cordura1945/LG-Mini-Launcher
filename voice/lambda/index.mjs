// Lambda: Alexa Skills Kit trigger ONLY, with Skill ID verification enabled.
const fail = () => ({version:"1.0",response:{outputSpeech:{type:"PlainText",text:"Die Fernsehbrücke ist gerade nicht erreichbar."},shouldEndSession:true}});
export async function handler(event) {
  const {BRIDGE_URL, ALEXA_TOKEN, SKILL_ID} = process.env;
  const id = event?.context?.System?.application?.applicationId || event?.session?.application?.applicationId;
  if (!SKILL_ID || id !== SKILL_ID || !(Math.abs(Date.now()-Date.parse(event?.request?.timestamp))<=150000) || !/^[a-f0-9]{64}$/.test(ALEXA_TOKEN || "")) return fail();
  try {
    const u = new URL(BRIDGE_URL);
    if (u.protocol !== "https:" || u.username || u.password || u.port || u.pathname !== "/" || u.search || u.hash) return fail();
    const res = await fetch(u.origin+"/alexa",{method:"POST",headers:{authorization:"Bearer "+ALEXA_TOKEN,"content-type":"application/json"},body:JSON.stringify(event),redirect:"error",signal:AbortSignal.timeout(7200)});
    if (!res.ok) return fail();
    const data = await res.json();
    return data.version === "1.0" && data.response ? data : fail();
  } catch { return fail(); }
}
