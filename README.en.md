# 🌙 Luna Launcher

[Deutsch](README.md) | **English**

**A lightweight native home launcher for older LG webOS TVs.**

Luna replaces the home screen, not the firmware. It focuses on a calm landscape, direct application launch and remote-control navigation. It is designed for older devices with limited memory.

**Example of a customized home screen with personal app icons**

[![Luna Launcher – customized home screen](docs/screenshots/06-individuelle-startseite.jpg)](docs/screenshots/06-individuelle-startseite.jpg)

*Custom icons and Luna IPTV are not included in the standard package. Trademarks and logos belong to their respective owners.*

## Download – 1.5.4 Public Beta

- [Launcher IPK](downloads/tv.minilauncher.app_1.5.4_arm.ipk)
- [Installation and diagnostic utility (Python)](tools/luna-launcher.py)
- [SHA-256 checksums](downloads/SHA256SUMS)
- [Step-by-step installation guide (English)](docs/INSTALLATION.en.md)
- [Optional Alexa voice control: Cloudflare and Amazon setup (English)](docs/ALEXA.en.md)

**Requirements:** An already rooted LG TV running webOS 4.x on ARMv7, Homebrew Channel and optionally Home Chooser. The installer does not root the TV. Test Luna as a regular app before deliberately selecting it as your Home application. This first public beta is not a universally tested replacement for LG Home.

## Features

- Native C/SDL2 interface; no permanently running web app for the launcher.
- Six home tiles; discover and pin apps using the app library. HDMI input selection, LG settings and available stores.
- Day/night landscape with sun and moon, adjustable tile sizes, colors and clock.
- Wallpaper gallery: transfer photos via QR code over your own Wi-Fi; automatic rotation every 20, 40 or 60 seconds.
- Optional Alexa voice control via the “Fernseh Mond” skill and your own Cloudflare bridge. The moon displays listening and response states.
- Diagnostics and local logs; no automatic replacement of LG system components.

IPTV, EPG and channel commands require a separately available compatible IPTV app and legally accessible sources. The package includes no IPTV software, channel lists, subscriptions or streaming credentials. Tiles use available installed app icons, rather than bundling a collection of third-party logos.

## Screenshots

| Customized daytime view | Public beta default view |
|---|---|
| [![Home with custom icons in daylight](docs/screenshots/07-individuelle-tagansicht.jpg)](docs/screenshots/07-individuelle-tagansicht.jpg) | [![Default nighttime home screen](docs/screenshots/01-startseite-nacht.jpg)](docs/screenshots/01-startseite-nacht.jpg) |
| The same custom tile design as above. | Standard/fallback icons without an additional icon pack. |

| Daytime view | App library |
|---|---|
| [![Daytime home screen](docs/screenshots/02-startseite-tag.jpg)](docs/screenshots/02-startseite-tag.jpg) | [![App library](docs/screenshots/03-app-bibliothek.jpg)](docs/screenshots/03-app-bibliothek.jpg) |
| The landscape changes with the time of day. | Open installed apps and edit the home screen. |
| **Appearance & wallpaper** | **Moon assistant** |
| [![Display options](docs/screenshots/04-gestaltung.jpg)](docs/screenshots/04-gestaltung.jpg) | [![Raised moon](docs/screenshots/05-mond-assistent.jpg)](docs/screenshots/05-mond-assistent.jpg) |
| Tile sizes, colors, glass style and QR photo gallery. | The moon rises from the landscape; Alexa is optional. |

These 1920 × 1080 previews were rendered from the actual native 1.5.4 launcher code in a Linux test environment with configured day/night backgrounds and example times. The two customized home screens use locally supplied V49/V50 icons. On the TV, icons from installed apps appear when available. Voice connectivity is not active in these previews.

[Download five Full HD preview images (ZIP)](docs/screenshots/Luna_Launcher_Reddit_Bilder.zip)

## Performance

Measurements on one older LG TV with webOS 4.x, ARMv7 and approximately 843 MiB of usable RAM (Launcher 1.5.4, December 18, 2026):

| Metric | Observation |
|---|---:|
| First frame from process start | approx. 1.05 s |
| Resident memory (snapshot) | approx. 40.5 MiB |
| PSS (at startup) | approx. 9.4 MiB |
| Launcher process swap (snapshot) | 0 KiB |
| Peak RSS (later snapshot) | approx. 48.6 MiB |
| CPU idle (whole TV, short sample) | approx. 97% |

These are short observations from one device, not a long-term benchmark or a verified comparison against another launcher. The underlying ARM build ran on the test device. A fresh installation of the public package and the new Cloudflare/Lambda setup have not yet been verified on real TV hardware. Other models and firmware versions are not certified. Please report your experience, TV model, webOS version and anonymized measurements in an issue.

## Safety and privacy

LG firmware, kernel, root filesystem and TV service are left unchanged. Home is switched only by a deliberate choice in Home Chooser. The default fresh-install profile does not forcibly terminate apps. The app library lists installed apps; it does not automatically install repositories. Transfer photos only on a trusted local network. Alexa and AI are optional; the local home screen does not require the cloud. Open QR transfer sessions only when needed.

The new voice bridge uses separate fixed secrets for the TV and Alexa and a preconfigured skill ID, rather than first-come-first-served pairing. It is a beta component. The older development bridge in the cloudflare directory is **not** the public setup path. Never post tokens or TV IP addresses in issues.

## Language

The documentation is available in English and German. The current launcher interface, diagnostic prompts and supplied Alexa interaction model are in German. The English documentation does not add an English-language Alexa model or translate the application itself.

## License

Publicly downloadable for personal use; no general permission to redistribute the source code. See [LICENSE.md](LICENSE.md) and [third-party notices](THIRD_PARTY_NOTICES.md).
