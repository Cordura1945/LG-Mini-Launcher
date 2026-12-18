# 🌙 Fernseh Mond – optional Alexa setup

[Deutsch](ALEXA.md) | **English** | [Back to project](../README.en.md)

You do not need the launcher developer's account. The launcher operates entirely locally unless you configure this optional connection.

**Language note:** This guide is in English, but the supplied Alexa interaction model is German (de-DE). Use the German skill name and example commands below. An English interaction model is not included in this beta.

## How it works

Alexa/Echo → your own private custom skill → your own AWS Lambda function → your own Cloudflare Worker → your own LG TV (outbound HTTPS connection).

The TV does not need to be reachable from the internet. No port forwarding is required. The Worker accepts only requests with the previously configured secrets. The Lambda function accepts the specified skill ID and forwards Alexa requests. The moon displays the state on the TV while the launcher is open.

## 1. Create your Alexa skill

1. Open https://developer.amazon.com/alexa/console/ask and sign in with the Amazon account linked to your Echo.
2. Select **Create Skill** → name “Fernseh Mond”, language German (DE), type **Custom**, provisioning **Provision your own** (your own endpoint), and a template without a predefined model.
3. Copy the skill ID from the Developer Console. It starts with `amzn1.ask.skill.` and remains the same.
4. Under Build → Interaction Model → JSON Editor, paste the contents of [de-DE.json](../voice/alexa/de-DE.json), save and select **Build Model**. Invocation name: `fernseh mond`. If the console menus differ, consult [Amazon Custom Skills](https://developer.amazon.com/en-US/docs/alexa/custom-skills/understanding-custom-skills.html).

## 2. Create your own Cloudflare bridge

You need a Cloudflare account, Node.js (LTS) and the voice directory from this repository. Do not pair with someone else's Worker. In your local terminal:

~~~sh
cd voice
npm install
npx wrangler login
~~~

Generate two **different** random secrets. Do not send them in a chat message:

~~~sh
python3 -c "import secrets; print(secrets.token_hex(16))"
python3 -c "import secrets; print(secrets.token_hex(32))"
~~~

The first is TV_KEY (32 hexadecimal characters), the second ALEXA_TOKEN (64 hexadecimal characters). Keep them private and secure. Choose the free Workers plan, deploy the Worker and set the secrets:

~~~sh
npx wrangler deploy
npx wrangler secret put TV_KEY
npx wrangler secret put ALEXA_TOKEN
npx wrangler secret put SKILL_ID
~~~

Paste the corresponding secret or skill ID at each prompt. The public URL usually ends in .workers.dev. Use only your own Worker URL. Open it in your browser: before secret setup is complete, the bridge returns 503; afterward it displays “Bruecke eingerichtet” (bridge configured). This does not yet confirm TV connectivity. Do not use the older development bridge in the cloudflare directory.

[Cloudflare Workers secrets](https://developers.cloudflare.com/workers/configuration/secrets/) · [Pricing and limits](https://developers.cloudflare.com/workers/platform/pricing/)

## 3. AWS Lambda – secure skill endpoint

Use your own account in the AWS console:

1. Open AWS Lambda in the region intended for European Alexa custom skills, **EU (Ireland), eu-west-1**. Create a new function, e.g. luna-launcher-voice, with a supported Node.js LTS runtime (22 or later) and default execution role. Do not put the function in a VPC without internet access.
2. In the code editor, fill index.mjs with [this code](../voice/lambda/index.mjs) and select Deploy. Handler: index.handler. Timeout: 10 seconds. Do not create a public Function URL.
3. Configuration → Environment variables: **BRIDGE_URL** = your Worker HTTPS address without a path; **ALEXA_TOKEN** = the second secret; **SKILL_ID** = your skill ID.
4. Add trigger → Alexa Skills Kit, **enable Skill ID verification** and enter your exact skill ID. Do not add other triggers or public permissions.
5. Copy the Lambda function ARN. In Alexa Developer Console → Build → Endpoint → AWS Lambda ARN, paste it for Default Region (or Europe) and save.
6. Alexa Developer Console → Test → Development. The skill remains in development mode for your own account; public Alexa skill publication is not required.

[Amazon: Host a custom skill as an AWS Lambda function](https://developer.amazon.com/en-US/docs/alexa/custom-skills/host-a-custom-skill-as-an-aws-lambda-function.html)

## 4. Pair your TV

Open Luna Launcher on the TV. Use the local utility from the [installation guide](INSTALLATION.en.md):

~~~sh
python3 luna-launcher.py --tv TV_IP voice-config
~~~

Replace TV_IP with your TV's local IPv4 address. Enter your own Worker URL and TV_KEY. The key is transferred over SSH and saved so only the app user can read it. Open another app, reopen Luna, then wait about 10 seconds.

In the Alexa test console, enter “öffne fernseh mond” (open Fernseh Mond). If the TV is reachable, the moon responds. Then try “öffne Netflix” or “öffne YouTube” (the app must be installed and on the home screen). On your Echo, say “Alexa, öffne Fernseh Mond”.

The bridge is restricted to your specific skill and TV key. Change devices using new secrets, not a public pairing link.

## 5. Free-form AI questions and IPTV

Free-form AI questions are disabled by default. Fixed app voice commands do not require an AI model. If you want to enable AI, first check valid Workers AI models and costs; set AI_ENABLED to 1 in wrangler.jsonc, verify the model name and redeploy. When enabled, free-form questions and home tile names are sent to Workers AI. Not all Alexa commands work with the launcher alone: channels, EPG, movies, series and reminders require the separately configured compatible Luna IPTV app, which is not included in this beta.

## 6. Costs, data and disabling voice control

Cloudflare Workers Free has usage limits; frequent polling and Workers AI can exhaust quotas. AWS Lambda and CloudWatch have separate pricing, free allowances and possible charges. Check current conditions and budget alerts before enabling them. There is no guarantee of permanently zero cost.

- [AWS Lambda pricing](https://aws.amazon.com/lambda/pricing/)
- [Workers AI pricing](https://developers.cloudflare.com/workers-ai/platform/pricing/)

The bridge stores reported app names in the Durable Object. Requests and responses are not intentionally stored permanently. Amazon processes voice recordings under its own terms. Cloudflare and AWS handle network and operational data. Worker logging is disabled in the template; review CloudWatch retention and access yourself. Do not enter URLs containing credentials or publish secrets.

To disable voice control:

~~~sh
python3 luna-launcher.py --tv TV_IP voice-off
~~~

Close and reopen the launcher. Revoke Worker secrets or delete the Worker (remove Durable Object data if needed); disable or delete the Lambda function and private Alexa skill. The local home screen is unaffected.

**Beta status:** Key and skill verification and basic command interpretation were tested locally. The new Lambda/Worker chain and fresh installation have not yet been verified end to end with a real TV and Echo. If you encounter problems, start with the Alexa Developer test and never publish secrets or raw events.
