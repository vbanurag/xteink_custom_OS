# Xteink Custom OS

Custom firmware for the **Xteink X4** e-reader. It is a fork of
[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader), which
already works as a full EPUB reader. On top of that, this fork adds:

- an **Apps** launcher with To-do, Notes, Ask AI and an offline Tiny AI
- a new BOOX-inspired theme, **Slate**
- a redesigned **Lyra** theme
- Light and Dark mode
- a cleaner Settings menu

Everything below runs on the stock X4: an ESP32-C3 with about 380 KB of RAM and
16 MB of flash. Flashing it needs nothing more than a USB-C cable.

## Screenshots

All screenshots are taken from the device's framebuffer over USB serial, at 480 × 800.

| Home (Lyra) | Apps | To-do | Night mode |
|---|---|---|---|
| ![Home](docs/screenshots/lyra-home.png) | ![Apps](docs/screenshots/lyra-apps.png) | ![To-do](docs/screenshots/lyra-todo.png) | ![Night mode](docs/screenshots/lyra-home-night.png) |

| Slate: Home | Slate: Settings | Slate: Display |
|---|---|---|
| ![Slate home](docs/screenshots/slate-home.png) | ![Slate settings](docs/screenshots/slate-settings.png) | ![Slate display](docs/screenshots/slate-display.png) |

| Classic | RoundedRaff |
|---|---|
| ![Classic](docs/screenshots/classic-home.png) | ![RoundedRaff](docs/screenshots/raff-home.png) |

## What's new compared with CrossPoint

### Apps (Home → Apps)

| App | What it does | Where it stores data |
|---|---|---|
| **To-do** | Add tasks, tick them off, clear the completed ones. Open tasks are listed first and done tasks under a "Done" heading. | `/todo.txt` (`[ ] task` / `[x] task`) |
| **Notes** | Short notes. Saving a note empty deletes it. | `/notes.txt`, one note per line |
| **Ask AI** | Type a question. The X4 sends it over Wi-Fi to an OpenAI-compatible server (LiteLLM, Ollama, llama.cpp) and opens the answer in the reader. | `/AI/ask-N.txt`, config in `/ai.json` |
| **Tiny AI (offline)** | Writes short stories on the device itself, using llama2.c's `stories260K` model. No network is needed. | `/AI/story-N.txt` |
| **Night Mode** | Light or Dark (inverted) display, everywhere | settings |
| **UI Theme** | Switches theme on each press | settings |

All of these files are plain text. You can edit them on a computer through File
Transfer, or by taking the SD card out.

### Themes

| Theme | Look |
|---|---|
| **Lyra** (redesigned) | A carousel of your 5 most recent books, which you step through with Up/Down, with a position indicator. Home menu as 2-column tiles with large icons. The selected item is solid black with white text. Outlined continue-reading card. Button hints are rounded pills, with the Select key filled black. |
| **Slate** (new) | Paper-white and inspired by BOOX. The same recent-books carousel, a borderless 3-column icon launcher, full-width list rows with hairline dividers, near-square corners, and a command bar with a hairline, plain labels and a solid Select key. |
| Lyra Extended, Classic, RoundedRaff | Same as upstream CrossPoint |

Any theme can be combined with Night Mode, so there are light and dark versions of every theme.

### Settings

Each section now has a one-line description. The Display row shows the current
theme and mode, for example "Slate · Dark".

## Build and flash

You need [PlatformIO](https://platformio.org/) and the X4 connected over USB.

```sh
git clone --recursive https://github.com/vbanurag/xteink_custom_OS.git
cd xteink_custom_OS
pio run -e gh_release -t upload            # build + flash
```

On macOS the board appears as `/dev/cu.usbmodem*`. If the device is asleep, wake
it before flashing. To go back to stock CrossPoint, flash an official release
with its web flasher.

## Ask AI setup (LiteLLM on your computer)

The X4 cannot run a real LLM itself, so Ask AI sends your question to a server on
your local network.

```sh
cd tools/x4-ai
python3 -m venv .venv && .venv/bin/pip install 'litellm[proxy]'
cp config.example.yaml config.yaml          # set master_key, pick models
cp ai.example.json ai.json                  # set url (your computer's LAN IP) and the same key
./start.sh                                  # serves http://0.0.0.0:4000
```

Next, copy `ai.json` to the root of the SD card, using File Transfer or the card
itself. `config.example.yaml` routes requests to Ollama models. You can point it
at any provider that LiteLLM supports.

> The X4 sends requests over plain HTTP. Use it only on a network you trust.
> The key in `/ai.json` is stored in plain text.

## Tiny AI model (offline)

The model is about 1 MB. It is stored in flash, in a part of the `spiffs`
partition that the font cache does not use, and the firmware reads it from there
directly. Only the model's working memory uses RAM, about 85 KB.

```sh
cd tools/x4-ai/tinyllm
curl -LO https://huggingface.co/karpathy/tinyllamas/resolve/main/stories260K/stories260K.bin
curl -LO https://huggingface.co/karpathy/tinyllamas/resolve/main/stories260K/tok512.bin
python3 pack.py stories260K.bin tok512.bin x4llm.bin
esptool.py --chip esp32c3 write_flash 0xE10000 x4llm.bin
```

It generates about 2 tokens per second and up to 128 tokens per story. The model
is a toy: it writes simple children's stories and cannot answer questions.

## Project layout

| Path | Contents |
|---|---|
| `src/activities/apps/` | Apps launcher, To-do/Notes, Ask AI, Tiny AI |
| `lib/TinyLlm/` | Small llama2.c inference engine that reads the model straight from flash |
| `src/components/themes/slate/` | Slate theme |
| `src/components/themes/lyra/` | Redesigned Lyra theme |
| `tools/x4-ai/` | LiteLLM proxy config, model packer, host test |
| `docs/CROSSPOINT_README.md` | The original CrossPoint README (reader features, controls, file formats) |

## Credits and license

This project is based on [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
(MIT). Tiny AI uses the inference approach and the `stories260K` model from
Andrej Karpathy's [llama2.c](https://github.com/karpathy/llama2.c) (MIT). The
project is released under the MIT license; see [LICENSE](LICENSE).

This is an unofficial project and is not affiliated with Xteink, CrossPoint or BOOX.
