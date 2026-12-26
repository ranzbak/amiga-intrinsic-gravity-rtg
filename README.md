# Intrinsic Gravity for the Amiga

An Amiga port of the PC demo **Intrinsic Gravity** (Still minus 2) by **Still**, released at Under Construction
2014: [the original on scene.org](https://files.scene.org/view/parties/2014/ghettoscene14/demo/stl-minus02-intrinic-gravity-v1.13.zip).

**The original is the work of its authors: design and programming by pixtur, soundtrack by hoffman.** The scenes, their
shapes, colours, movements and timing, and the music, are theirs.

**This port was made by Kloot (Claude, Anthropic's AI) in 2026**, for Ranzbak. The original authors did not make it and do not endorse it.
It is a new program: the PC demo ran on the graphics card with DirectX 11, this one draws everything on the CPU.

It is made for a 68080 (it uses AMMX when it is there) with a Picasso96 graphics card.

    Intrinsic [HIRES] [STATS] [FROM seconds] [TIME seconds] [NOAMMX]

| Option | |
|---|---|
| `HIRES` | a picture of 1280x720 instead of 640x360 |
| `STATS` | at the end: pictures a second for each scene, and the milliseconds a picture takes to draw, to copy and to show |
| `FROM 60` | starts there, without the start screen |
| `TIME 30` | ends after 30 seconds, without the start screen |
| `NOAMMX` | the loops in C, also when the CPU has AMMX |

A key or a mouse button starts it. **F1** shows the pictures a second in the top right corner, or hides them; **Esc or
F10 ends it**. It lasts 3 minutes and 35 seconds.

It needs: a 68080 (a 68060, or a 68040 with its 68040.library, works, slowly); Kickstart 3.0; Picasso96 with a mode of 640x480,
or 1280x720 for `HIRES`, in 16 bits (R5G6B5); 1.2 MB of free chip RAM in one piece for the music, and 8 MB of fast RAM.
AmigaOS does not save the AMMX registers at a task switch: run no other AMMX program at the same time.

## Build

On Linux (Debian or Ubuntu), for the tools and the PC version:

    sudo apt install build-essential python3-numpy python3-scipy python3-pil python3-contourpy ffmpeg zip unzip

The Amiga compiler (GCC) comes with the VS Code extension "Amiga C/C++ Compile, Debug & Profile" by BartmanAbyss:

    code --install-extension BartmanAbyss.amiga-debug
    chmod +x ~/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux/elf2hunk \
             ~/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux/opt/bin/*

Then, in this directory:

    make                 # Intrinsic and Intrinsic.info
    make test            # the checks on the PC: six lines with "ok"
    make preview         # build/intrinsic.mp4, the whole show with its music; HIRES=1 make preview: 1280x720
    make dist            # Intrinsic.zip

`make` stops when the program has an instruction that a 68060 or 68080 leaves to software.

Two generated files are in the repository: `src/data.h`, the original's curves, shapes and letters, and
`music/intrinsic.mod`. To make them again, download the PC demo from the link above
(`stl-minus02-intrinic-gravity-v1.13.zip`), and:

    mkdir -p build/pc && unzip -q stl-minus02-intrinic-gravity-v1.13.zip -d build/pc
    python3 tools/mkdata.py build/pc
    ffmpeg -i "$(find build/pc -name '*.mp3' | head -1)" build/pc/soundtrack.wav
    python3 music/mkmod.py build/pc/soundtrack.wav

How it works, and how the speed is measured: [docs/design.md](docs/design.md).

## Licence

The original is under [Creative Commons Attribution 2.5](https://creativecommons.org/licenses/by/2.5/); its text file is
[orig/readme.txt](orig/readme.txt). This port, with its module, is under the same licence: name pixtur and hoffman of Still for the
original, and Kloot for the Amiga port. See [LICENSE](LICENSE).
