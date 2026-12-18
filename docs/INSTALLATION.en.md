# Installing Luna Launcher 1.5.4 (Public Beta)

[Deutsch](INSTALLATION.md) | **English** | [Back to project](../README.en.md)

## Before you start

- Use only your own, already rooted LG TV running webOS 4.x on ARMv7. LG Home and Homebrew Channel must be working.
- Home Chooser is optional: https://github.com/webosbrew/home-chooser (check the project information and compatibility).
- A PC, Mac, Linux computer or iPhone with iSH, Python 3 and OpenSSH. Both devices must be on your own Wi-Fi network. Configure SSH keys and verify the host key against your TV at first connection. Never expose root SSH to the internet or use a default password.
- This guide does not modify firmware or root the TV. Native apps on a rooted device still carry risks. Stop if your model is unsupported.
- Existing Mini/Luna Launcher installations are deliberately not overwritten. Their individual data and Home configuration are not part of this package.

The application and utility prompts are currently in German. Copy commands exactly as shown, including the German confirmation word.

## 1. Download the files

Download the [IPK](../downloads/tv.minilauncher.app_1.5.4_arm.ipk) and [luna-launcher.py](../tools/luna-launcher.py) from this repository and save them in the same local directory. Verify the checksum against the [download manifest](../downloads/SHA256SUMS). The utility validates the package and ARM executable.

## 2. Install without changing Home

Run this in your **local terminal**, not inside the TV's SSH shell. Replace TV_IP with the TV's own local IPv4 address:

~~~sh
python3 luna-launcher.py --tv TV_IP install --package tv.minilauncher.app_1.5.4_arm.ipk
~~~

The helper checks root access, webOS 4, ARMv7 and that Luna is not already installed. Only after you enter the exact confirmation word `INSTALLIEREN` will it install the application through the webOS installation service. No boot scripts or Home assignments are changed. If the operation stops, do not edit system files.

## 3. Test the app and prepare its writable data directory

Open Luna Launcher from LG's regular app list or Homebrew Channel. Then run this locally:

~~~sh
python3 luna-launcher.py --tv TV_IP prepare
~~~

The helper checks the running app process, its user and private storage. It creates the data directory only if needed. Open another app, then reopen Luna. Test at least:

- Left/right and OK, Back, HDMI and LG settings.
- Opening the app library, pinning an app and returning.
- Saving appearance settings, reopening the app and testing QR photo upload on your local network.
- Restarting the TV and reopening Luna from regular LG Home.

Only after these tests, optionally choose Luna as Home using Home Chooser. If LG Home appears briefly before Luna during boot, Home Chooser and webOS initialization may be the reason.

## 4. Return to LG Home

Open Home Chooser, select the original LG Home (Ribbon/Fullscreen, depending on your model) and verify that it works. Only then uninstall Luna using the regular app management interface. Do not delete personal app data without checking it first. If problems occur after switching Home, use the documented Home Chooser recovery path through Homebrew Channel or SSH. Never write to system partitions.

## Diagnostics

~~~sh
python3 luna-launcher.py --tv TV_IP diag
~~~

Shows memory, uptime, PSS and launcher swap. Include the model and webOS version when reporting results. Do not publish personal, channel, account or network data.

[Optional Alexa setup](ALEXA.en.md)
