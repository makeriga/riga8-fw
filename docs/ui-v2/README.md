# UI v2 mockup source

`stream.py` (with the helpers in `r8kit.py`) draws the UI v2 mockups at the console's real
320 x 240: the hero, the rows of cards, the light-line focus ring, the top bar with LV | EN,
the hint bar with the controller's buttons, the reader, the TV row and the PAUZE overlay.
The rendered frames are in riga8-games `docs/console/` (1-ident ... 7-pause, at 4x). Read
this code for exact positions, sizes and colours when implementing the screens.

It expects the hardware repo (brand pack logo PNGs) at `/home/user/riga-8` and the games
repo at `/home/user/riga8-games` (paths at the top of each file); the R8 font comes from
the brand pack too.
