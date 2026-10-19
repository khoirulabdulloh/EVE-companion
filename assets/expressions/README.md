# Expression images

One folder per expression (max 10), each holding up to 5 frames:

```
assets/expressions/
  happy/   1.png 2.png 3.png
  sad/     1.png
  ...
```

- Final frames are **320x240** (landscape, as shown on the display). The web converter resizes any image; the Python script requires exactly 320x240.
- Folder name = expression name (max 15 ASCII chars). Frames play in file-name order.
- Easiest: open `tools/expression-converter.html` in a browser, add your images (any size, it fits them to 320x240), and download `expr.bin`. Nothing to install.
- Or from the command line: `tools/make_expr_bin.py` (needs Pillow). Both produce the same file.
- The ESP32-S3 build stores `expr.bin` in the `expr` flash partition; the flash command is shown on the web page.
