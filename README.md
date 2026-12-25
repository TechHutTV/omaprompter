# Omaprompter

Read your script while looking at the camera.

Omaprompter is a teleprompter for Omarchy. Write or paste a script, put it on a second monitor or a prompter behind glass, and it scrolls at the speed you talk. The editor stays on your desk with a live preview.

![A script in the editor, with the prompter's preview and controls beside it](docs/screenshot.png)

## What it does

- Keeps your scripts as plain `.md` and `.txt` files in `~/Documents/Omaprompter`, saved as you type. Edits show up on the prompter at once, including edits made in another program.
- Fills the monitor you choose, or an [Elgato Prompter](#elgato-prompter) the desktop can't use, and remembers it by make and model. If it's unplugged, the script pauses, and it comes back when the monitor does.
- Mirrors the text left to right, top to bottom, or both, for a prompter's glass.
- Marks the line to read, which you put level with your camera's lens: drag it in the preview, press Shift with Up or Down, or use **Reading line height**.
- Scrolls smoothly at a set number of words a minute, with a countdown before you start and the time left on screen.
- Or [follows your voice](#following-your-voice): the text moves as you read aloud, and waits when you stop. It listens on your own computer, in English.
- Keeps your place when you edit the script or change the text size.
- Keeps the screen awake while a script is up.
- Works from the keyboard, a presenter remote, a foot pedal, or Hyprland keybindings.
- Follows your Omarchy theme and language as they change (English and Danish so far).

## Writing a script

The app starts with a short sample, which you can change or move to the trash.

Everything you type is read out, apart from:

| In the script | On the prompter |
| --- | --- |
| `# Title` | A section you can jump to |
| `[show the box]` | A cue in another color, left out of the word count |
| `**loud**` and `*soft*` | Bold and italic |
| `- item` | A bullet |

Put a backslash before a character to show it as it is: `\[like this\]`.

Opening a file from elsewhere copies it into your library and leaves the original alone.

## Install

You need Arch Linux with Omarchy.

```sh
git clone https://github.com/TechHutTV/omaprompter
cd omaprompter
bin/install
```

This builds a package, installs it with pacman, and adds Omaprompter to the app launcher.

## Shortcuts

These work on the prompter, and in the editor's window after you press Esc:

| Key | Action |
| --- | --- |
| Space | Play or pause |
| Up / Down | Back or forward a line (the mouse wheel does the same) |
| Left / Right | Slower or faster, or while it follows your voice, less or more ahead of it |
| Page Up / Page Down | Previous or next section |
| Home | Back to the top |
| Backspace | Back to where you were before the last jump |
| + / - | Larger or smaller text |
| Shift + Up / Down | Move the reading line up or down |
| M | Mirror left to right |
| V | Follow your voice, or scroll at the set speed again |
| Esc | Take the script off the prompter |

If a remote or pedal only sends Page Up and Page Down, you can make them play, pause and step back instead, under **Scrolling**. Without sections, they jump between paragraphs.

These work anywhere in the editor's window:

| Key | Action |
| --- | --- |
| F5 | Show on the prompter, or take it off |
| Ctrl+P | Play or pause |
| Ctrl+G | Move the prompter to the cursor |
| Ctrl+E | Edit the script |
| Ctrl+N / Ctrl+O | New script / open a file |
| F2 | Rename |
| F1 | Show all shortcuts |
| Ctrl+W / Ctrl+Q | Close the window / quit |

Closing the editor while a script is on the prompter leaves the script up.

## Keybindings and the command line

A prompter is most useful while another app has the keyboard, such as your recorder. Bind keys to the `omaprompter` command in `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + F9", "Omaprompter play or pause", "omaprompter toggle")
o.bind("SUPER + F10", "Omaprompter back a line", "omaprompter back")
o.bind("SUPER + F11", "Omaprompter slower", "omaprompter slower")
o.bind("SUPER + F12", "Omaprompter faster", "omaprompter faster")
o.bind("SUPER + SHIFT + F9", "Omaprompter follows my voice or not", "omaprompter voice")
```

`omaprompter --help` lists every command. Add `--json` for output a script can read. The commands need the app to be open.

## On the bar

A plugin for Omarchy's bar shows whether the script plays, the time left, and a microphone while the app listens. Click it to play or pause. Right-click it to put the script on the prompter or take it off, move between sections, or go to another script. While the app is closed, a click opens it.

```sh
ln -s /usr/share/omaprompter/plugin ~/.config/omarchy/plugins/techhuttv.omaprompter
omarchy-shell shell rescanPlugins
omarchy plugin enable techhuttv.omaprompter
```

`omarchy plugin disable techhuttv.omaprompter` takes it off again.

## Following your voice

Turn on **Follow my voice** under **Scrolling**, or press V. It needs a speech model, which you choose there and download once:

| Model | Download | |
| --- | --- | --- |
| [FastConformer](https://catalog.ngc.nvidia.com/orgs/nvidia/teams/nemo/models/stt_en_fastconformer_hybrid_large_streaming_80ms) (recommended) | 137 MB | Quick, and light enough for any computer |
| [Nemotron Speech](https://huggingface.co/nvidia/nemotron-speech-streaming-en-0.6b) | 662 MB | Hears words more accurately, but needs a fast computer |

NVIDIA made both, but they run on the processor. You don't need an NVIDIA graphics card, or any other.

From then on the script keeps to the words you say instead of the clock:

- Pause, or talk about something else, and the text waits. It goes on after about three words of the script.
- Skip a part or start a paragraph over, and the text goes there after four or five words. It looks up to 300 words in each direction.
- Cues in square brackets and section titles aren't expected to be read.
- After the last word the script stops by itself.
- The keys still work. If you move the script by hand, it listens for you from there.

**Text ahead of your voice** sets how far ahead of the words you say the text is, from a line behind to two lines ahead. Change it if the text runs away from you or lags behind.

Your voice sets the speed then, so **Speed** only decides the time left on screen. Both models only understand English, and the text follows numbers written as digits less well, since they are heard as words. If it loses you, press V to scroll at the set speed. A computer too slow for the chosen model goes over to that by itself, and says so.

It uses the desktop's default microphone, which is on only while a script plays or counts down. What you say is turned into words on this computer, and neither the sound nor the words are saved or sent anywhere. The only thing it goes online for is the model, when you click **Download**.

The models come from huggingface.co, converted for ONNX Runtime ([FastConformer](https://huggingface.co/csukuangfj/sherpa-onnx-nemo-streaming-fast-conformer-transducer-en-80ms-int8), [Nemotron](https://huggingface.co/csukuangfj2/sherpa-onnx-nemotron-speech-streaming-en-0.6b-160ms-int8-2026-04-25)). They have NVIDIA's own terms, and are neither in this repository nor in the package. They are kept in `~/.local/share/omaprompter/voice`, each in a folder of its own; delete one to remove it.

## Elgato Prompter

The Elgato Prompter is a DisplayLink display of 1024 × 600. The app draws on it directly instead of going through Hyprland, which is [reported not to work](https://github.com/data-goblin/omgato) with this display on an NVIDIA card. Windows can't get lost on it, and it never takes the keyboard from your recorder.

To set it up:

1. Install the driver, `evdi-dkms` and `displaylink`, from the AUR. `evdi-dkms` also needs the headers for your kernel, such as `linux-omarchy-headers`.
2. With the Prompter unplugged, install [the udev rule](#the-udev-rule), then restart the computer.
3. Plug it in and choose "Elgato Prom." under **Monitor**, if it isn't chosen already. It shows text the right way round, so leave the mirroring off.

There is no window on the Prompter, so its keys work in the editor's window instead. While another app has the keyboard, use [keybindings](#keybindings-and-the-command-line). If you close the editor, opening Omaprompter again brings it back.

### The udev rule

Linux hands every display to the desktop. This rule keeps DisplayLink displays out of Hyprland's reach and lets you, and no other user, draw on them. Without it, the app can't use the Prompter directly.

```sh
sed "s/@USER@/$USER/" /usr/share/omaprompter/72-omaprompter.rules | sudo tee /etc/udev/rules.d/72-omaprompter.rules
sudo udevadm control --reload
```

What it says:

| Part | What it does |
| --- | --- |
| `SUBSYSTEM`, `KERNEL`, `DEVTYPE`, `DEVPATH` | Picks the displays made by the DisplayLink driver, `evdi` |
| `ENV{ID_SEAT}="seat-prompter"` | Moves them off the desktop's seat, so Hyprland ignores them. The app looks for this name |
| `TAG-="uaccess"`, `TAG-="master-of-seat"` | Keeps the login manager from giving them back |
| `MODE`, `RUN` | Closes them to everyone, then opens them to you |

It covers **every** DisplayLink display, so a DisplayLink dock or monitor will stay dark on the desktop while the rule is installed. To undo it, remove the rule and restart the computer, which gives every one of them back to the desktop:

```sh
sudo rm /etc/udev/rules.d/72-omaprompter.rules
```

## Development

C++ and Qt Quick, built with CMake.

```sh
bin/build
bin/test
```

`src/prompter.cpp` works out where the text is from the clock, `src/promptlayout.cpp` breaks it into lines, and `src/prompttext.cpp` draws it. The preview and the prompter share all three. `src/drmoutput.cpp` finds the displays the desktop leaves alone and puts frames on them, and `src/directview.cpp` draws those frames.

For a voice, `src/speech.cpp` opens the microphone, `src/recogniser.cpp` turns sound into words with ONNX Runtime, `src/follower.cpp` finds them in the script, and `src/voice.cpp` moves the text there.

`plugin/` is the bar plugin. It watches `$XDG_RUNTIME_DIR/omaprompter.json`, where `src/control.cpp` keeps the app's status while it is open, and sends the same commands as a keybinding.

Settings are in `~/.config/omaprompter/settings.json`.

## License

[MIT](LICENSE).
