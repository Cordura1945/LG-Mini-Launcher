import {test} from "node:test";
import assert from "node:assert/strict";
import {configured, authorized, alexaEvent} from "./auth.js";
import {verstehe} from "./verstehen.js";
const env={TV_KEY:"a".repeat(32),ALEXA_TOKEN:"b".repeat(64),SKILL_ID:"amzn1.ask.skill.12345678-1234-1234-1234-123456789abc"};
test("fail closed, separate secrets",()=>{assert(configured(env));assert(!configured({}));assert(authorized("Bearer "+env.TV_KEY,env.TV_KEY));assert(!authorized("Bearer "+env.TV_KEY,env.ALEXA_TOKEN));assert(!authorized(null,env.TV_KEY));assert(!authorized("Bearer "+"b".repeat(32),env.TV_KEY));});
test("only fixed skill, recent request",()=>{const r={session:{application:{applicationId:env.SKILL_ID}},request:{timestamp:new Date().toISOString(),requestId:"test",type:"IntentRequest"}};assert(alexaEvent(r,env.SKILL_ID));assert(!alexaEvent(r,"other"));assert(!alexaEvent(r,env.SKILL_ID,Date.now()+200000));delete r.request.requestId;assert(!alexaEvent(r,env.SKILL_ID));});
test("existing voice interpretation",()=>{assert.deepEqual(verstehe("öffne Netflix",["Netflix"]),{art:"app",wert:"Netflix"});assert.deepEqual(verstehe("startseite",[]),{art:"app",wert:"Mini-Launcher"});});
