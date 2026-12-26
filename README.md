# Christmas tree, made of code

A 17.5-second animation generated entirely by code. Loose letters spin into a
3D fir under the northern lights; baubles, garland, fairy lights and gifts
follow, then the star comes on.

![Preview](preview.jpg)

## Build

Linux, with gcc, ffmpeg and Python 3:

```bash
pip install numpy pillow
bash build.sh                  # Arabic captions
LANG_CODE=en bash build.sh     # English (or: no)
```

The result is `christmas_tree.mp4`, 1080×1920 at 30 fps.

## Files

| File | What it does |
|---|---|
| `tree.c` | The renderer: branches, baubles, garland, star, gifts, snow, sky |
| `prep.py` | Letters, captions and the scrolling code panel |
| `music.py` | The music, synthesised with NumPy |
| `build.sh` | Compiles, renders and encodes |

Change the texts in `TEXTS` at the top of `prep.py`.

Music: "Silent Night" (F. X. Gruber, 1818, public domain), own arrangement.
Fonts: Aref Ruqaa (SIL Open Font License 1.1), DejaVu Sans Mono (DejaVu licence).
