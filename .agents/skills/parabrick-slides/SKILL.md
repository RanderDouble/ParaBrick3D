---
name: parabrick-slides
description: Rebuild, edit, and visually verify ParaBrick 3D's 8-slide 16:9 course presentation PPTX from repository screenshots. Use when updating slide copy, swapping showcase screenshots, changing slide fonts for another OS, or exporting PDF/PNG previews for visual review.
---

# ParaBrick 3D Slides Workflow

Single source of truth for the presentation deck:
- Generator script: `docs/scripts/build_slides.py`
- Source screenshots (all `1024×768` 4:3): `docs/showcase/raw/`
- Deliverable deck: `docs/ParaBrick3D_课堂汇报.pptx`

## Prerequisites

Install `python-pptx` in Python 3.9+:

```bash
pip install python-pptx
```

Optional verification tools:
- `libreoffice` + `pdftoppm` to render every slide to PNG for visual inspection.
- `officecli` to run schema and projection-contrast checks (`validate` / `view ... issues`).

## Steps

### 1. Edit slides or refresh screenshots

- To update copy, speaker notes, metrics, or layout: edit `docs/scripts/build_slides.py` directly. Keep every embedded screenshot strictly 4:3 (`add_framed_image` enforces `h = w * 0.75`) so frames never stretch.
- To replace a screenshot with a newer capture from the engine: run `./ParaBrick3D/build/parabrick3d`, press `P` to save `ParaBrick3D/exports/shot_NNN.png`, and overwrite the matching filename under `docs/showcase/raw/` (losslessly re-encode with Pillow `optimize=True` if committing to Git).
- When preparing the deck for a Windows classroom PC without `Sarasa UI SC`, pass `--font "Microsoft YaHei"` (or `"Noto Sans CJK SC"` on standard Linux).

**Done when:** all target edits in `docs/scripts/build_slides.py` and `docs/showcase/raw/` are saved and use repository-relative paths only.

### 2. Rebuild the PPTX

```bash
python3 docs/scripts/build_slides.py
```

Optional overrides:

```bash
python3 docs/scripts/build_slides.py --font "Microsoft YaHei" --out docs/ParaBrick3D_课堂汇报.pptx
```

**Done when:** the script exits 0 and writes the updated `.pptx`.

### 3. Verify structure and inspect rendered slides

Run structural validation (when `officecli` is installed):

```bash
officecli validate docs/ParaBrick3D_课堂汇报.pptx
officecli view docs/ParaBrick3D_课堂汇报.pptx issues
```

Render all 8 slides to PNG via LibreOffice and inspect every changed slide visually:

```bash
mkdir -p /tmp/parabrick-slide-check
libreoffice --headless --convert-to pdf --outdir /tmp/parabrick-slide-check docs/ParaBrick3D_课堂汇报.pptx
pdftoppm -png -r 150 /tmp/parabrick-slide-check/ParaBrick3D_课堂汇报.pdf /tmp/parabrick-slide-check/slide
```

Check every rendered slide for:
- Zero text overflow, box collision, or single-character orphan wrap;
- Crisp contrast on dark pill badges and captions;
- Undistorted 4:3 engine frames with readable HUD.

Delete `/tmp/parabrick-slide-check` after inspection.

**Done when:** `officecli validate` reports zero errors, `issues` reports zero projection-contrast issues, and every changed slide PNG passes visual inspection.
