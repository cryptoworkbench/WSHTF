# device-ui patches

Applied in order by `bin/apply-lib-patches.py` to device-ui (pinned in `platformio.ini`, now 71ec6f5).

**Reorganized on 2026-12-17** while moving to upstream firmware 2.8.4 (develop 85b7877) and device-ui 71ec6f5:
the 136 patches that had grown one change at a time (each fix-up its own patch, 0001-0137, no 0054) are now
51 patches, one per feature. Each holds the final code of its feature: every line of the old series' end result
went to the feature of the patch that last wrote it, so later fix-ups are folded into their feature and
code that was later removed is gone. Together they give exactly the same device-ui sources as the old
136 patches rebased onto 71ec6f5 (checked byte for byte with GNU patch).

Two old patches were pure upkeep and are folded into the features they touched: 0063 storage-api (its
lock-screen part is in screen-lock, `sdStorage()` in loved-ones) and 0105 app-state-in-psram (only its
Packet.h / qrencode parts are left in app-state-in-psram). 0065 was split into stopwatch and shamir.

A patch may use something a later patch defines (for example an app that a later patch puts in a
folder), so only the whole series is guaranteed to build, not every prefix of it.

Upstream device-ui 35f4e6d replaced LVGL's deprecated flag calls (`lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN)`
-> `lv_obj_set_hidden(o, true)` and so on). The old patches were moved onto that with
`tools/ui-patches/flags.py`, which also converted our own code in those files the same way.

New changes: add a new patch after the last one (0052, ...). To fold patches into features again, apply
the series as commits named `NNNN-name` in a device-ui git clone and run
`tools/ui-patches/regroup.py REPO BASE TIP GROUPS.py OUTDIR` with a groups file like
`tools/ui-patches/groups-2026-12-17.py`.

## New patch <- old patches

- `0001-shtf-layout.patch` <- 0001 shtf-layout, 0012 control-row-side-setting, 0013 wshtf-title, 0038 home-no-frame
- `0002-themes.patch` <- 0002 custom-theme-colors, 0005 saved-themes, 0006 military-theme
- `0003-loved-ones.patch` <- 0003 loved-ones, 0007 loved-ones-touch-and-icon, 0074 loved-ones-zoom, 0075 loved-ones-fullscreen
- `0004-boot-screen.patch` <- 0004 cross-logo, 0010 rounded-cross, 0041 bigger-boot-cross, 0062 logo-choice, 0076 boot-subtitle-setting, 0109 logo-files, 0111 boot-sound-setting
- `0005-screen-lock.patch` <- 0008 screen-lock-fixes, 0009 pin-keypad-and-messages-lock, 0011 text-password-lock, 0017 swipe-pattern-lock, 0056 confirm-new-lock, 0129 lock-screen-clock-and-lock-key
- `0006-calculator.patch` <- 0014 calculator
- `0007-currency.patch` <- 0015 currency-conversion, 0035 currency-fractions
- `0008-keys-and-focus.patch` <- 0016 tdeck-shift-microphone-zero, 0057 ws-focus-keys, 0064 sim-x11-keyboard, 0094 keyboard-ok-goes-away, 0097 keyboard-light-in-text-fields, 0126 trackball-enter-once
- `0009-screen-timeouts.patch` <- 0018 screen-timeout-switch, 0066 screen-timeout-knobs, 0091 device-timeout, 0092 device-timeout-labels
- `0010-units.patch` <- 0019 unit-conversion, 0021 unit-pair-names, 0029 kj-kwh
- `0011-timer.patch` <- 0020 timer
- `0012-mod-exp.patch` <- 0022 modular-exponentiation
- `0013-date-time-clock.patch` <- 0023 date-and-time, 0025 clock-set-back, 0055 clock-in-ui
- `0014-alarms.patch` <- 0024 alarms
- `0015-app-tiles-and-folders.patch` <- 0026 app-tiles, 0039 apps-tab, 0043 app-folders, 0103 folder-keys-mouse-wheel, 0104 app-tile-name-in-view, 0106 folder-drag-scroll, 0131 utilities-folder, 0136 calculators-folder, 0137 time-folder
- `0016-gps-logger.patch` <- 0027 gps-logger, 0049 gps-point-timestamp, 0050 gps-note-above-list, 0127 gps-tracks-gpx
- `0017-chess.patch` <- 0028 chess
- `0018-tictactoe.patch` <- 0030 tictactoe
- `0019-minesweeper.patch` <- 0031 minesweeper
- `0020-snake.patch` <- 0032 snake
- `0021-connect4.patch` <- 0033 connect4
- `0022-ecdh.patch` <- 0034 ecdh, 0036 ecdh-generators
- `0023-dh.patch` <- 0037 dh, 0040 dh-icon
- `0024-rsa.patch` <- 0042 rsa, 0045 rsa-key-pairs, 0067 rsa-prime-reels
- `0025-mod-inverse.patch` <- 0044 mod-inverse
- `0026-sudoku.patch` <- 0046 sudoku
- `0027-map.patch` <- 0047 map-pin-fixed-position, 0048 fixed-position-on-off, 0068 jpeg-map-tiles, 0069 map-url-wifi-only, 0070 map-letter-keys, 0071 map-buttons-clear-blue, 0072 map-m-key-map-list, 0073 map-foreground-layer, 0077 map-transparent-colour, 0078 map-colour-picker, 0079 map-three-transparent-colours, 0080 map-colour-suggestions, 0081 map-eight-transparent-colours, 0082 map-colour-list-keeps-transparent, 0083 map-colour-list-two-columns, 0084 map-halo-colour-table-fit, 0085 map-colour-list-live-right-column, 0086 map-halo-colours-editor, 0087 map-halo-colour-field, 0088 map-halo-note-without-cards, 0095 map-foreground-opaque, 0096 map-picker-slow-keys-awake
- `0028-phone.patch` <- 0051 bluetooth-beside-mui, 0052 bluetooth-pin-while-connected, 0053 phone-messages-in-mui, 0058 phone-time-sync, 0061 phone-location-sync
- `0029-trex.patch` <- 0059 trex, 0060 trex-levels
- `0030-stopwatch.patch` <- 0065 stopwatch-and-shamir (its stopwatch part)
- `0031-shamir.patch` <- 0065 stopwatch-and-shamir (its Shamir part)
- `0032-key-copier.patch` <- 0089 key-copier, 0090 key-copier-wasd-hjkl
- `0033-bip39.patch` <- 0093 bip39
- `0034-notes-vim.patch` <- 0098 notes-vim
- `0035-usb.patch` <- 0099 usb-copy, 0117 sd-to-usb, 0118 usb-copy-in-file-transfer, 0123 file-transfer-icons
- `0036-photos.patch` <- 0100 photos-app-data, 0107 photos-icon
- `0037-qr-code.patch` <- 0101 qr-code
- `0038-game-modes-solitaire-halma.patch` <- 0102 games-1p-2p-solitaire-halma
- `0039-app-state-in-psram.patch` <- 0105 app-state-in-psram
- `0040-wui.patch` <- 0108 wui, 0110 wui-open-mode, 0120 wui-firmware-update-crc-log, 0121 wui-update-no-old-names, 0122 wui-devices-logo-old-rename
- `0041-piano.patch` <- 0112 piano
- `0042-blocks.patch` <- 0113 blocks
- `0043-bluetooth-files.patch` <- 0114 bluetooth-files, 0115 bluetooth-files-no-code
- `0044-firmware-data-folder.patch` <- 0116 firmware-data-folder
- `0045-warships.patch` <- 0119 warships
- `0046-checkers.patch` <- 0124 checkers, 0125 checkers-enter-to-capturer
- `0047-tangram.patch` <- 0128 tangram
- `0048-bluetooth-keyboard.patch` <- 0130 tdeck-bluetooth-keyboard
- `0049-trig.patch` <- 0132 trig
- `0050-compass.patch` <- 0133 compass
- `0051-map-direction.patch` <- 0134 map-direction, 0135 map-direction-compass

Patches added after the reorganization (new features, one patch each):

- `0052-browser.patch`: the Browser app in the main overview, a text browser in the way of Lynx (comms/WebBrowser.h, WebRender.cpp, WebFetch.cpp)
- `0053-hedgehog.patch`: Hedgehog in the Games folder after Snake, an original maze chase (a hedgehog eats berries in a garden while four foxes hunt it; a mushroom makes it prickly and the foxes flee); state in PSRAM, made on first open
- `0054-pingpong.patch`: Ping-pong in the Games folder after Hedgehog, table tennis seen from above against the device (1P; Easy, Normal, Hard; first to 11, two ahead); state in PSRAM, made on first open
- `0055-drones.patch`: Drones in the Games folder after Ping-pong, an original fixed shooter (a rover shoots a sweeping formation of crystal drones, three rocks as cover); state in PSRAM, made on first open
- `0056-cavebat.patch`: Cave bat in the Games folder after Drones, an original flap-through-the-gaps game (a bat flies through a cave between stalactites and stalagmites); state in PSRAM, made on first open
- `0057-ftp.patch`: FTP in the File transfer folder after WUI: the SD card over FTP (port 21, passive mode only), the WUI's hotspot (Bluetooth off, restart on close) and its two modes, secure (the password for WiFi and the FTP login, any user name) or no passwords at all; its own small server (`comms/FtpdServer.*`) that works in slices on the UI task like the WUI's
- `0058-map-picker-one-pixel.patch`: the map's colour picker moves 1 pixel per keystroke on the T-Deck too (its keyboard repeats a held key, so the same movement key again within 150 ms counts as the same keystroke)
- `0059-dont-get-angry.patch`: Don't get angry in the Games folder after Halma, the Dutch board game "Mens erger je niet" (both sides of the board: the cross for up to four players with 40 fields, the star for up to six with 48; a new game asks the side, how many human and how many computer players, and whether the game's own die is rolled or a real die's results are typed in); state in PSRAM, made on first open
- `0060-photo-puzzle.patch`: Photo puzzle in the Games folder after Don't get angry: a photo from the SD card (a JPEG or PNG in the Photos app's folder, decoded as the Photos app does, cut square from its middle) as a sliding puzzle of 3 x 3, 4 x 4 or 5 x 5 tiles; a new puzzle asks the photo (or one at random) and the size; state in PSRAM, made on first open
- `0061-sea-shells.patch`: Sea Shells in the Games folder after Photo puzzle, an original swap-and-match game: a beach of 8 x 8, 9 x 9 or 10 x 10 places with shells of six kinds; two shells beside each other are swapped so that three or more of a kind lie in a row or a column, those are washed away, the shells above slide down and new ones come in from the top; a new game asks the size; state in PSRAM, made on first open
- `0062-gcd-lcm.patch`: GCD and LCM in the Calculators folder after Mod inverse: the greatest common divisor and the least common multiple of two whole numbers of up to 19 digits (the least common multiple worked out in 128 bits)
- `0063-firecrackers.patch`: Firecrackers in the Games folder after Sea Shells, an original game of laying firecrackers in a courtyard of stone posts and crates against one to three players of the device (a firecracker's fire shoots along the row and the column, burns crates and sets off other firecrackers; crates leave a longer reach, one more firecracker or quicker feet; the last one standing wins); state in PSRAM, made on first open
- `0064-bubbles.patch`: Bubbles in the Games folder after Firecrackers, an original game of shooting bubbles: rows of coloured bubbles hang from the top, a bubble shot up from the bottom sticks where it touches, three or more of a colour burst and what then hangs loose falls; a new row comes after a few shots that burst nothing, and the game is over when the bubbles reach the line above the shooter; state in PSRAM, made on first open
- `0065-maze.patch`: Maze in the Games folder after Bubbles: a maze with one way through, new every time, from the top left to the flag at the bottom right; a step runs on along the passage until it bends, forks or ends; four sizes (small, medium, large, huge, each as many squares as fit the screen); the time runs from the first step and the best time of each size is kept; a hint shows the way for a moment, and then that maze's time does not count as a best; state in PSRAM, made on first open
- `0066-track-runner.patch`: Track runner in the Games folder after Maze: you run along three railway tracks seen from behind, the way comes at you faster and faster; step to the track beside you to pass a wagon, jump over a low barrier, duck under a high one, pick up coins; running into anything ends the run; the score is the metres run and ten for every coin, the best score is kept; state in PSRAM, made on first open (prefix rn)
- `0067-crossing.patch`: Crossing in the Games folder after Track runner: a hen crosses one field after another, from the grass at the bottom to the meadow at the top, over roads where a car or a lorry must not touch her and over streams on the logs floating by, which carry her along; every field is laid out anew and they get quicker; ten points for every strip reached and fifty times the field's number for getting across, three lives, the best score is kept; state in PSRAM, made on first open (prefix crs)
- `0068-tumbler.patch`: Tumbler in the Games folder after Crossing, an original block-rolling puzzle: a block of 1 x 1 x 2 squares is tipped over floating squares (standing up, lying down, rolling over its long side) until it stands up on the goal and drops through it; over the edge it falls and the level starts again; thin floor breaks under the block standing up, switches bring and take bridges (a hard switch only under the block standing on it); 13 built-in levels, read from `/.WSHTF-firmware-data/.WSHTF-app-data/Tumbler/levels.txt` on the SD card (written with the built-in levels when it is missing, read again every time the game opens, so levels can be changed and added there; its notes at the top explain the squares); the fewest moves of every level (by its name) and the level played last are kept; state in PSRAM, made on first open (prefix tmb)
