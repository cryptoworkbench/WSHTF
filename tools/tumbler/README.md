# Tumbler level tools

- `levels.txt`: the built-in levels (the same text patch 0068 writes to the SD card as
  `/.WSHTF-firmware-data/.WSHTF-app-data/Tumbler/levels.txt` when it is missing).
- `solve.py levels.txt`: checks every level in a level file and prints the fewest moves and one solution
  (R L U D), or UNSOLVABLE. Use it on your own levels.
- `gen.py W H iterations seed "{features}"`: makes a level by changing squares at random and keeping what makes
  the shortest solution longer; features: `'frag':1` thin floor, `'sw':n` switches, `'hard':n` hard switches.
  The built-in levels were made with it and picked by hand.
