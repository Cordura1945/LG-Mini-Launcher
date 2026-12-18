export const antwort = (text, offen = false, nochmal = "") => Response.json({
  version: "1.0",
  response: {
    ...(text ? { outputSpeech: { type: "PlainText", text: text.slice(0, 6000) } } : {}),
    ...(offen ? { reprompt: { outputSpeech: { type: "PlainText", text: nochmal || "Was soll ich machen?" } } } : {}),
    shouldEndSession: !offen,
  },
});

