# Teleprompter

Read your script while looking at the camera.

Teleprompter is a prompter app for Omarchy. Write or paste a script, put it on a second monitor or a prompter behind glass, and it scrolls at the speed you talk. The editor stays on your desk with a live preview.

![A script in the editor, with the prompter's preview and controls beside it](docs/screenshot.png)

## What it does

- Keeps your scripts as plain `.md` and `.txt` files in `~/Documents/Teleprompter`, saved as you type. Edits show up on the prompter at once, including edits made in another program.
- Fills the monitor you choose, and remembers it by make and model. If it's unplugged, the script pauses, and it comes back when the monitor does.
- Mirrors the text left to right, top to bottom, or both, for a prompter's glass.
- Scrolls smoothly at a set number of words a minute, with a countdown before you start and the time left on screen.
- Keeps your place when you edit the script or change the text size.
- Keeps the screen awake while a script is up.
- Works from the keyboard, a presenter remote, a foot pedal, or Hyprland keybindings.
- Follows your Omarchy theme and language as they change (English and Danish so far).

## Writing a script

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

You need Arch Linux with Omarchy. From a checkout:

```sh
bin/install
```

This builds a package, installs it with pacman, and adds Teleprompter to the app launcher.

## Shortcuts

These work on the prompter, and in the editor's window after you press Esc:

| Key | Action |
| --- | --- |
| Space | Play or pause |
| Up / Down | Back or forward a line (the mouse wheel does the same) |
| Left / Right | Slower or faster |
| Page Up / Page Down | Previous or next section |
| Home | Back to the top |
| Backspace | Back to where you were before the last jump |
| + / - | Larger or smaller text |
| M | Mirror left to right |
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

A prompter is most useful while another app has the keyboard, such as your recorder. Bind keys to the `teleprompter` command in `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + F9", "Teleprompter play or pause", "teleprompter toggle")
o.bind("SUPER + F10", "Teleprompter back a line", "teleprompter back")
o.bind("SUPER + F11", "Teleprompter slower", "teleprompter slower")
o.bind("SUPER + F12", "Teleprompter faster", "teleprompter faster")
```

`teleprompter --help` lists every command. Add `--json` for output a script can read. The commands need the app to be open.

## Elgato Prompter

The Elgato Prompter is a DisplayLink display of 1024 × 600, so Linux only sees it once the `evdi` kernel module and the DisplayLink driver are installed. Both are in the AUR, as `evdi-dkms` and `displaylink`. After that, choose "Elgato Prom." under **Monitor**. It shows text the right way round, so leave the mirroring off.

The prompter's view has been tried on a real one, drawn straight to the display at 60 frames a second. Using it as a monitor in Hyprland hasn't been tried yet, and is [reported not to work](https://github.com/data-goblin/omgato) with an NVIDIA card.

## Development

C++ and Qt Quick, built with CMake.

```sh
bin/build
bin/test
```

`src/prompter.cpp` works out where the text is from the clock, `src/promptlayout.cpp` breaks it into lines, and `src/prompttext.cpp` draws it. The preview and the prompter share all three. Settings are in `~/.config/teleprompter/settings.json`.

## License

[MIT](LICENSE).
