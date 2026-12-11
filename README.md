# Mirror OS Faces

A collection of watch faces for my ultra-long-battery-life reflective LCD smart watch running [mirror-OS](https://github.com/coderelectronics/mirror-os). Each face is a small C program built for the Tick VM (RV32IM), which is the runtime Mirror OS uses for faces and apps.

## Faces

| Face | Description |
| --- | --- |
| `analog/` | Classic analog dial with hour, minute and second hands. |
| `digital/` | Large pixel-style digital time. |
| `horizon/` | Inspired by the Bell & Ross BR-03 Horizon. The sky/ground disc rotates once every 12 hours behind a fixed aircraft symbol. |
| `radar/` | Inspired by the Bell & Ross BR 03-92 Radar. Two aircraft orbit the dial (hours and minutes) and a sweep acts as the seconds hand. |
| `slides/` | Inspired by Pebble's Slides of Time. Four digit wheels spin into place with the current time in an inverted band. |
| `words/` | Tells the time as up to four stacked words, like "IT'S / FIVE / THIRTY". |

## Setup and build

Each face is its own git repo (cloned from the tick-engine app template) and pulls in `tick-headers` as a submodule. All faces build the same way, so the steps below apply to any folder.

### Build a face

```sh
# pick a face
cd analog

# fetch tick-headers (first time only)
git submodule update --init --recursive

# build and package
just build

# OTHERS

# pull the latest face and update tick-headers
just update

# print a disassembly of the face
just disasm

# remove the build folder
just clean
```

The output is `build/app.mbin`, the face binary with its metadata header (name, version, author and icon from `package.json`) prepended. `build/app.elf` and `build/app.bin` are the intermediate files. Please give it a unique filename before uploading.

### Build every face

From the root of this repo:

```sh
for f in analog digital horizon radar slides words; do
  (cd "$f" && git submodule update --init --recursive && just build)
done
```

## Face layout

Every face has the same structure.

| Path | Contents |
| --- | --- |
| `src/main.c` | The face itself. Drawing and time logic using the Mirror OS bindings. |
| `package.json` | Face metadata: `name`, `version`, `author` and a 12x12 `icon_grid` (`X` is a lit pixel) shown in the face menu. |
| `CMakeLists.txt` | Cross-compile setup for `rv32im`, linking with `common/linker.ld`. Fails with a hint if the toolchain or `tick-headers` is missing. |
| `common/` | `crt0.S` startup code, `linker.ld` and `pack_meta.py`, which builds the `.mbin`. |
| `tick-headers/` | Submodule with the `mirror_target.h` and `mirror_bindings.h` headers that define the face API. |
| `justfile` | Shortcuts for `update`, `build`, `disasm` and `clean`. |
| `build/` | Build output (ignored by git). |

To make a new face:

1. Copy an existing face folder (or start from the tick-engine app template).
2. Edit `package.json` with the new name, author and icon.
3. Write the face in `src/main.c`, then run `just build`.
