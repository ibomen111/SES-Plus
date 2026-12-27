# SES+ (VOLUME+)

A very simple, ad-free, open-source volume knob app for Windows 10 and 11.
Turn your keyboard knob, or press any keys you assign, to change the Windows master volume.

[Türkçe](README.tr.md)

| App | Setup |
| --- | --- |
| ![SES+ main window](docs/main.png) | ![Language screen of the setup](docs/setup.png) |

## 19 languages

The program and the setup are both available in:

<table>
<tr>
<td><img src="bayrak/en.png" width="24" alt=""> English</td>
<td><img src="bayrak/tr.png" width="24" alt=""> Türkçe</td>
<td><img src="bayrak/de.png" width="24" alt=""> Deutsch</td>
<td><img src="bayrak/it.png" width="24" alt=""> Italiano</td>
</tr>
<tr>
<td><img src="bayrak/nl.png" width="24" alt=""> Nederlands</td>
<td><img src="bayrak/sv.png" width="24" alt=""> Svenska</td>
<td><img src="bayrak/no.png" width="24" alt=""> Norsk</td>
<td><img src="bayrak/da.png" width="24" alt=""> Dansk</td>
</tr>
<tr>
<td><img src="bayrak/fi.png" width="24" alt=""> Suomi</td>
<td><img src="bayrak/pl.png" width="24" alt=""> Polski</td>
<td><img src="bayrak/cs.png" width="24" alt=""> Čeština</td>
<td><img src="bayrak/sk.png" width="24" alt=""> Slovenčina</td>
</tr>
<tr>
<td><img src="bayrak/hu.png" width="24" alt=""> Magyar</td>
<td><img src="bayrak/ro.png" width="24" alt=""> Română</td>
<td><img src="bayrak/hr.png" width="24" alt=""> Hrvatski</td>
<td><img src="bayrak/es.png" width="24" alt=""> Español</td>
</tr>
<tr>
<td><img src="bayrak/fr.png" width="24" alt=""> Français</td>
<td><img src="bayrak/pt.png" width="24" alt=""> Português</td>
<td><img src="bayrak/id.png" width="24" alt=""> Bahasa Indonesia</td>
</tr>
</table>

Found a mistake in a translation? Please open an issue.

## Features

- Changes only the Windows master volume, in steps of 1%, 5% or 10%
- Works with a keyboard knob or any keys you assign
- Knob press: mute, or play/pause
- Square on-screen indicator with a choice of positions
- 19 languages, and you can add your own translation
- Dark and light themes, round or square shapes, custom fonts
- No ads, no data collection, no internet connection

## Download

Get the latest version from [Releases](../../releases/latest).

- **Setup**: installs the program, starts it with Windows and adds an uninstaller.
- **Portable zip**: unzip anywhere and run `SES+.exe`. Everything else stays in the `Build` folder.

The files are not code-signed, so Windows may warn about an unknown publisher.

## Permissions

- A keyboard hook is used to catch the volume keys you assigned. Key presses are not stored or sent anywhere.
- "Start with Windows" creates a scheduled task that runs the program as administrator.
  Keep the program in a folder that only administrators can change, such as `Program Files`.

## Build from source

On Linux with mingw-w64 and Python 3:

```sh
sh derle.sh                  # SES+.exe
cd kurulum && sh derle.sh    # Setup SES+.exe and Uninstall SES+.exe
```

## Add a translation

Copy `example.ini` into `Build/Translate`, fill in your language and restart the program.

## License

[MIT](LICENSE). The GitHub mark comes from Octicons, see [OCTICONS-LICENSE.txt](OCTICONS-LICENSE.txt).
