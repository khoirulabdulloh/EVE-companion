# Expression images

One folder per expression (max 10), each holding up to 5 frames:

```
assets/expressions/
  happy/   1.png 2.png 3.png
  sad/     1.png
  ...
```

- Every image must be exactly **320x240** (landscape, as shown on the display).
- Folder name = expression name (max 15 ASCII chars). Frames play in file-name order.
- Convert and flash with `tools/make_expr_bin.py` (see the script's docstring). The ESP32-S3 build stores them in the `expr` flash partition.
