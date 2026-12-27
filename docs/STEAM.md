[← SugarboxV2](../README.md)

# Steam, Steam Deck and gamescope

With the SDL frontend (**SugarboxV2SDL**), added to Steam as a non-Steam game.

## Steam mode

It starts by itself inside gamescope (so in the Game Mode of the Steam Deck), and with `--steam` everywhere else:

- full screen, with everything in one window, and texts sized for the screen;
- joystick 1 on the first gamepad, even if the settings give it nothing;
- the files are chosen, and the questions asked, in the window of Sugarbox, not in the dialogs of the system;
- without a media in the launch options, the gamepad menu opens at start.

## Gamepad

Everything can be done without mouse or keyboard.

| Button | In the game | In the menu | While a text is typed |
|--------|-------------|-------------|-----------------------|
| D-pad, left stick | Joystick | Move | Choose a letter |
| A | Fire 1 | Choose | Type it |
| B | Fire 2 | Back | Cancel |
| X | Fire 1 | | Delete |
| Y | Fire 2 | Parent folder (files), OK (settings) | Space |
| L1, R1 | | Other tab | Move in the text |
| L2 | | Right button of the pointer | Capitals |
| Right stick, R2 | | Pointer, and its left button | |
| Start, or Back (View, Select) | Open the menu | Back to the game | Start: OK |

The game waits while the menu is open, and runs behind the CPC keyboard and the tape recorder.

- **Media browser**: A on a disk or a tape switches the CPC off and on, and starts it. To change disks in the middle of a
  game, go right and choose *Insert in A*. *Places* goes to the other drives and to the SD cards.
- **All the menus**: the ones of the menu bar (machine, disks, speed, snapshots, display, sound, peripherals...).
- **Save / load the state**: one snapshot per media, in the `States` folder beside `Sugarbox.ini`.

### The gamepad does nothing

- *No gamepad found* at start: in Steam, **Properties > Controller** of the shortcut, enable **Steam Input**.
- In the controller layout of the shortcut, choose a **Gamepad** template: with a keyboard and mouse one, Sugarbox only
  sees keys.
- On Windows, the shortcut needs `--steam` in its launch options (see below). Without it, Start and Back still open the
  menu.

## Linux and Steam Deck

1. Extract `SugarboxV2SDL-Linux-x86_64.tar.gz` in your home folder. The AppImage works too, but not in the Steam Linux
   Runtime containers, where it cannot be mounted.
2. In Steam (Desktop Mode on the Steam Deck): **Games > Add a Non-Steam Game to My Library > Browse**, and choose
   `Sugarbox`.
3. For a shortcut that starts a game, put its path in the **Launch options** of the shortcut:

   ```
   "/home/deck/cpc/game.dsk"
   ```

In Game Mode, gamescope is already there. On a desktop, run Sugarbox in it with these launch options:

```
gamescope -f -r 50 -- %command% "/home/me/cpc/game.dsk"
```

The binary needs glibc 2.38 or later. If Steam starts it in an older runtime, choose another one in **Properties >
Compatibility**.

## Windows

gamescope does not exist on Windows. Add `Sugarbox.exe` as a non-Steam game, with these launch options:

```
--steam "D:\CPC\game.dsk"
```

## 50 Hz

A CPC draws 50 frames per second: on a 60 Hz screen, scrolling is not regular. Set the screen to 50 Hz (on the Steam
Deck, in the performance menu), or use a variable refresh rate: see [Display](DISPLAY.md).
