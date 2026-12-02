# OpenAM-SP editor

The editor draws at 1858 x 512 (1:1 scale) and resizes in the host at a fixed aspect ratio. The window opens at
0.75. These pictures come from `OpenAmSpShot`, which draws the editor without a window.

![OpenAM-SP FRONT page with preset 01](screenshots/preview.png)

![FRONT page lit: a parameter selected in each section, the toggles on, and the touched CUTOFF on the LCD](screenshots/lit.png)

![EDIT page: every parameter with its own control and readout](screenshots/edit.png)

To make them again, run these from the repository root:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPENAMSP_SNAPSHOT=ON
cmake --build build --config Release --target OpenAmSpShot
s=build/OpenAmSpShot_artefacts/Release/OpenAmSpShot
$s docs/screenshots/preview.png 1 1
$s docs/screenshots/lit.png 1 1 lit
$s docs/screenshots/edit.png 1 1 edit
```

The arguments are the file, the scale (0.75 is the default window, 2 a Retina screen) and the program. Then `lit`
lights the panel and `edit` shows the EDIT page. Each run also runs the host check, and exits with 1 when a check
fails.
