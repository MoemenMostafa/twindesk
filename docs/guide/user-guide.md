# Twindesk rev D user guide

Version: rev D, firmware as of 2026-12-15

Twindesk lets one Bluetooth keyboard and mouse work two computers. Your keyboard and mouse pair with
the switch, not with the computers. The switch connects to both computers over Bluetooth LE at the
same time. Move the pointer past the edge of one screen, and it carries on onto the other computer.
The keyboard follows the pointer.

This guide is for the finished, assembled switch. To build the kit, see the build guide
([build-guide.md](build-guide.md)).

## Contents

- [About this guide](#about-this-guide)
- [What's in the box and what you need](#whats-in-the-box-and-what-you-need)
- [First power-up and the lights](#first-power-up-and-the-lights)
- [Pair your keyboard and mouse](#pair-your-keyboard-and-mouse)
- [Pair each PC](#pair-each-pc)
- [Tell the switch about your desk](#tell-the-switch-about-your-desk)
- [The helper apps](#the-helper-apps)
- [Everyday use](#everyday-use)
- [The console (advanced)](#the-console-advanced)
- [Updating the firmware](#updating-the-firmware)
- [Troubleshooting](#troubleshooting)
- [Forgetting pairings and factory reset](#forgetting-pairings-and-factory-reset)
- [Safety and privacy](#safety-and-privacy)

## About this guide

- "PC" means any computer: Windows, macOS or Linux.
- "PC 1" and "PC 2" are the two computers. You decide which is which when you pair them.
- "The switch" is your assembled Twindesk.
- Some points are marked "(to be confirmed)". They are not yet tested, or the firmware does not
  settle them. Expect changes there.

### What Twindesk cannot do

- Your keyboard does not work in a PC's BIOS, boot menu or disk-unlock screen. Bluetooth input needs
  the PC's operating system to be running.
- Each PC needs Bluetooth LE (Bluetooth 4.0 or later).
- Bluetooth adds a little delay compared with a USB cable.
- Windows pairs as a normal Bluetooth keyboard and mouse, but has not yet been tested in daily use
  (to be confirmed).

## What's in the box and what you need

### In the kit

The kit comes in two versions.

| Version | What you get |
|---|---|
| Solder kit | Bare carrier board, printed case (base, cover, button cap), and a bag of 12 through-hole parts: four header sockets, the button, a green LED (PC 1), a blue LED (PC 2), four resistors and a power diode. You solder them. |
| No-solder kit | The same carrier board with every part already soldered and tested, plus the printed case. |

The exact part list is in `hardware/revd-diy-kit/PACKING_LIST.md`. (To be confirmed for the first
batch: two parts on the carrier are still changing.)

### You also need

| Item | Notes |
|---|---|
| Espressif ESP32-DevKitC V4 | The 38-pin board with an ESP32-WROOM-32E module. Not in the kit. Clones differ in width and pinout, so buy this exact board. |
| Waveshare ESP32-C3-Zero | Not in the kit. |
| One USB-C cable and a USB power source | A phone charger or any USB port. Neither PC has to be on. Use a cable that carries data: the console and updates need it. (Whether a cable is included: to be confirmed.) |
| A Bluetooth keyboard and a Bluetooth mouse | Classic Bluetooth or Bluetooth LE. Up to 8 keyboards and mice in total. |
| Two computers with Bluetooth LE | Any mix of Windows, macOS and Linux. |
| A keyboard with a Right Ctrl key | For the hotkeys. Without one, use the button and the console instead. Many Apple keyboards have no Right Ctrl. |
| Google Chrome or Microsoft Edge | For the setup page on Windows and Linux, and for updating the firmware. |

## First power-up and the lights

### Power it up

1. Plug the USB-C cable into the switch. The only port is the C3-Zero's USB-C at the back of the case.
2. Plug the other end into a USB charger or a USB port.
3. Do not press the button while you plug it in. A button held at power-up starts the ESP32 in its
   update mode, and the switch does nothing. If that happens, unplug and plug in again.

Use only this one cable. Do not also plug a cable into the DevKit's own micro-USB port.

### The two lights

The cover has two light windows, marked PC 1 and PC 2.

| PC 1 light (green) | PC 2 light (blue) | Meaning |
|---|---|---|
| On | Off | PC 1 has the keyboard and mouse, and PC 1 is connected. |
| Off | On | PC 2 has the keyboard and mouse, and PC 2 is connected. |
| Both blink together, about twice a second | | The switch is looking for a keyboard or mouse to pair (about 10 seconds). |
| The light of the PC with the keyboard flickers fast for 3 seconds | | You pressed Right Ctrl + S, but the switch does not know that PC's system. It typed nothing. See [The quick way: Right Ctrl + S](#the-quick-way-right-ctrl--s). |
| A light blinks slowly: on for half a second, off for one and a half | | That PC is not connected. It is off, asleep, out of range, or its Bluetooth is off. The other light carries on as usual. |
| The light of the PC with the keyboard goes dark for a moment every 2 seconds | | A keyboard or mouse dropped while you were using it. It is switched off, its battery is flat, or it is out of range. The light goes back to steady once it reconnects. |
| Off | Off | The switch is still starting. Or the two boards inside are not talking to each other. See [Troubleshooting](#troubleshooting). |

A keyboard or mouse that goes to sleep after sitting idle does not make the light go dark. The switch
only reports one that drops while in use.

If the light keeps going dark for a keyboard or mouse you no longer use, or one you paired again,
forget the old one: in the console, `s` shows which slot is missing, then type `X` and that slot's
number. Unplugging the switch and plugging it in again also clears it.

A new switch with no keyboard or mouse stored looks for one by itself every 30 seconds. So on the
first power-up both lights blink for about 10 seconds. Then they show the PCs as usual, and the
light of the PC with the keyboard goes dark every 2 seconds, because there is no keyboard or mouse
yet. Then they blink again.

### Which PC it starts on

After power-up the keyboard and mouse go to PC 1. If PC 1 has not reconnected within about
5 seconds and PC 2 has, they go to PC 2 instead. A PC that reconnects later does not take them back:
switch with the edge, the button or a Right Ctrl double tap.

If the switch restarts by itself while powered (for example after a crash), it comes back on the PC
that had the keyboard.

## Pair your keyboard and mouse

Pair one device at a time. The switch picks the strongest keyboard or mouse it finds in pairing mode.

1. If the keyboard or mouse was paired with one of your PCs, remove it from that PC's Bluetooth
   settings first. Some mice refuse a new connection while a PC still holds them. If your device has
   several channels, you can pick a channel that no PC uses instead.
2. Put the keyboard or mouse into pairing mode. Its manual says how. Hold it close to the switch.
3. Start pairing on the switch. Use one of these:
   - A new switch with nothing stored: just wait. It looks by itself every 30 seconds.
   - Hold the button for 2 seconds. The lights start to blink. You can then let go.
   - On a keyboard that already works: press Right Ctrl + P.
4. The lights blink for about 10 seconds while the switch searches.
5. When the blinking stops, try the device.
6. If an older Classic keyboard asks for a code, type `0000` on it and press Enter.
7. If it did not work, put the device back into pairing mode and repeat from step 3.
8. Pair the next device the same way.

Paired devices reconnect by themselves when the switch starts. A Classic Bluetooth keyboard may need a
key press to wake it up and reconnect.

To keep typing without lag, the switch stops Classic Bluetooth keyboards and mice from using their
power-saving mode while you use them. After 10 seconds without input they may use it again. The first
key or movement after a pause can come slightly late. Their batteries may still run down faster than
when paired with a PC.

## Pair each PC

The switch shows up as two Bluetooth devices: **Twindesk PC 1** and **Twindesk PC 2**. The name you
pick on a PC decides whether that PC is PC 1 or PC 2. The order in which you pair them does not matter.

- Each name is only visible while no PC is connected to it.
- No code is needed. Pairing is automatic once you pick the name.
- A name that has never had a PC accepts the first PC that pairs. Once a PC has paired on a name,
  that name belongs to it. A different PC (or the same PC after it forgot the switch) can pair on it
  only after you press **Right Ctrl + P** on the switch, or hold its button for 2 seconds. Pairing
  then stays open for 2 minutes. This stops a stranger's computer from taking the name while your PC
  is off.
- The PC lists the switch as a keyboard.
- The PC 1 light is green, the PC 2 light is blue.

Do this on each PC:

1. Make sure the switch is powered.
2. Open the PC's Bluetooth settings (see below).
3. Pick **Twindesk PC 1** on the first PC, and **Twindesk PC 2** on the second.
4. Wait until the PC shows it as connected.

### Windows

1. Open Settings, then Bluetooth & devices.
2. Click Add device, then Bluetooth.
3. Pick Twindesk PC 1 or Twindesk PC 2.

Windows has not yet been tested in daily use (to be confirmed).

### macOS

1. Open System Settings, then Bluetooth.
2. Find Twindesk PC 1 or Twindesk PC 2 in the list of nearby devices.
3. Click Connect.

If you turned Bluetooth off and on again, macOS may need another click on Connect.

### Linux

1. Open your desktop's Bluetooth settings (for example GNOME Settings, then Bluetooth).
2. Pick Twindesk PC 1 or Twindesk PC 2.

Use the settings app. Pairing from a script with `bluetoothctl` failed in testing.

### Forget and pair again

Do this when a PC will not reconnect, or after a firmware update that asks for it.

1. On the PC, open its Bluetooth settings.
2. Remove the Twindesk device:
   - Windows: click the device's menu, then Remove device.
   - macOS: click the (i) next to the device, then Forget This Device.
   - Linux: open the device and choose Forget or Remove.
3. On the switch, press **Right Ctrl + P** (or hold the button for 2 seconds). This opens pairing
   for 2 minutes.
4. Pair it again as above, with the same name (PC 1 or PC 2) as before.

A PC that was paired with an older firmware may still show the old name "Twindesk". After you forget
it and pair again, it shows the new name.

If pairing still fails, also make the switch forget that PC. See
[Forgetting pairings and factory reset](#forgetting-pairings-and-factory-reset).

## Tell the switch about your desk

The switch works out of the box. But it needs a few facts about each PC to hand over the pointer at
the right moment.

| What | Why the switch needs it | How it gets it |
|---|---|---|
| Which side the other PC is on | Only the edge that faces the other PC switches. | Learned the first time you push past a left or right edge. Or set it in a helper app, the setup page or the console. |
| The PC's system (Windows, macOS, Linux) | To copy the PC's own pointer acceleration, and for the Cmd key on a Mac. | macOS and Linux are detected by themselves. Windows detection is not yet confirmed. A helper app, the setup page or the console can set it. |
| Screen size | To know where the screen edge is. | A helper app or the setup page measures it. Until then the switch assumes a very wide desktop (7680 × 1080). |
| Pointer speed | So the switch can tell where the pointer is. | The helper apps read it from the PC's settings. On Windows: console only. |
| Keyboard layout | So text the switch types comes out right. | The helper apps read it. US and German are supported. |
| Pointer mode (Mac) | macOS puts a placed pointer on the main screen only. | The Mac helper sets it for one or several screens. |

Screen size means the whole desktop: all screens of that PC together, as one rectangle. It is in the
units the pointer moves in: logical pixels on Windows and GNOME, points on a Mac. The helpers and the
setup page work this out for you.

The switch remembers these settings when you unplug it.

### The quick way: Right Ctrl + S

The switch can set up a PC by itself. It types on that PC as if it were you.

1. Move the pointer onto the PC you want to set up. That PC must have the keyboard.
2. Press **Right Ctrl + S**. If that PC uses a German keyboard layout, press
   **Right Ctrl + Shift + S** instead.
3. Take your hands off the keyboard and mouse until it has finished typing.
4. Follow the step for that PC's system in the table below.

| PC's system, as the switch knows it | What the switch does | What you do |
|---|---|---|
| macOS | Opens Spotlight, opens Terminal in a new window, and types the helper's install command. It does not press Enter. | Read the command, then press Enter. Allow Bluetooth when macOS asks. |
| Linux | Presses Ctrl + Alt + T to open a terminal and types the helper's install command. It does not press Enter. | Read the command, then press Enter. |
| Windows | Opens the setup page in Microsoft Edge. | Click **Set up** on the page. See [The setup page](#the-setup-page). |
| Not known | Types nothing. The PC's light flickers for 3 seconds, and the console says what to do. | Open the setup page yourself and pick the system (see below). Or set it in the console, for example `o1 win`. Then press Right Ctrl + S again. |

The install command is:

```sh
curl -fsSL https://moemenmostafa.github.io/twindesk-setup/install.sh | sh
```

Good to know:

- If the helper already runs on a Mac or Linux PC, Right Ctrl + S types nothing.
- Ctrl + Alt + T opens a terminal on GNOME, KDE, Cinnamon, Xfce and MATE. On other desktops, open a
  terminal yourself and type the command.
- The switch types in US or German layout only. With another layout, the command may come out wrong.
  Type it yourself then.
- The switch knows a PC's system when it detected it on the Bluetooth link (macOS and Linux), or
  when you chose it on the setup page, in a helper or in the console. Windows detection is not yet
  confirmed, so a Windows PC often shows as "not known" until you choose Windows once. The console
  `m` shows what the switch knows for each PC.
- Not on a Mac: Right Ctrl + S also makes a device called **Twindesk setup** visible for 3 minutes.
  The setup page connects to it.

### The setup page

Use the setup page on Windows, or on Linux if you do not want the helper. It does not work on a Mac:
use the Mac helper there.

Address: `https://moemenmostafa.github.io/twindesk-setup/`

1. On the PC you want to set up, press **Right Ctrl + S**. On Windows this opens the page for you.
   Otherwise open the address above in Chrome or Edge.
2. Within 3 minutes, click **Set up**.
3. Chrome or Edge shows a list of devices. Pick the **Twindesk** device (it may be called
   Twindesk setup).
4. If the browser asks to "Manage windows on all your displays", allow it. Otherwise the page only
   measures the screen it is on.
5. The page says "Done" when the PC is set up. You can close it.

If you opened the page yourself, check the details first. Click **Change details** and set:

- **This is**: PC 1 or PC 2. Your PC's Bluetooth settings show which name it paired with.
- **System**: Linux, macOS or Windows.
- **Other PC's screen is to my**: right or left. Leave it alone if you want the switch to learn it.

On Linux, Chrome keeps Bluetooth for web pages switched off. The page shows how to turn it on: open
`chrome://flags/#enable-experimental-web-platform-features`, set it to Enabled, and relaunch Chrome.

Browsers other than Chrome and Edge cannot talk to the switch.

## The helper apps

The helper is a small app for macOS and Linux. It tells the switch about the PC it runs on, and keeps
it up to date. There is no Windows helper yet: use the setup page there.

### What the helpers do

- They talk to the switch over the Bluetooth link the PC already has. They make no new connection and
  never pair or disconnect.
- They send the PC's system, the whole desktop size, the pointer speed, the keyboard layout (US or
  German), and which side the other PC is on, if you picked one.
- They send it again when something changes, for example when you plug in a screen.
- Every 30 seconds they tell the switch that a helper is running. Then Right Ctrl + S knows there is
  nothing to install.
- On a Mac with one screen, the switch places the pointer itself, without smoothing. To let the Mac move
  the pointer and the switch smooth over small gaps in the mouse's Bluetooth signal, turn **Smooth
  pointer** on in the helper's menu.
- On a Mac with several screens, the Mac always moves the pointer, and the switch smooths it. If you
  like it more direct, turn **Smooth pointer** off. The helper remembers this apart from your choice
  for one screen.
- On Linux, the PC moves the pointer and the switch smooths over small gaps in the mouse's Bluetooth
  signal. To let the switch place the pointer itself, without smoothing, turn **Smooth pointer** off
  in the helper's menu.
- The Linux helper reads the pointer speed on GNOME, Cinnamon and KDE. On other desktops it sends no
  speed.

### Install

Use Right Ctrl + S (see above), or open a terminal on the PC and run:

```sh
curl -fsSL https://moemenmostafa.github.io/twindesk-setup/install.sh | sh
```

You do not need administrator rights.

On a Mac:

- You need macOS 13 or later.
- The app goes into the Applications folder in your home folder and opens.
- A Twindesk icon appears in the menu bar.
- Allow Bluetooth when macOS asks.
- It starts at login. You can turn that off in its menu.

On Linux:

- The helper needs Python's GObject bindings and GTK. If they are missing, the installer prints the
  command to install them (it needs `sudo`). Run that command, then run the installer again.
- The helper goes to `~/.local/bin/twindesk-helper` and starts at every login.
- An icon appears in the top bar on desktops that show tray icons. The helper also works without it.
- To check it, run `python3 ~/.local/bin/twindesk-helper --once`. It prints what it sends to the
  switch.

### The helper's menu

| Menu item | Mac | Linux | What it does |
|---|---|---|---|
| Twindesk (version) | yes | yes | Shows the helper's version. |
| Update to (version) | yes | | Shows when a newer helper is out. Click it to update. |
| Status line | yes | yes | For example "Connected: PC 1 · 1920×1080, 1 screen", or "Looking for the switch…". |
| Mouse signal, Keyboard signal | yes | yes | How well the switch hears your mouse and keyboard: "good", or "weak, move the switch closer". Hidden while the device sleeps, for the first few minutes after you start using it or connect the PC, or when the switch's own software is too old to tell. |
| Open Bluetooth settings… | yes | | Shows when the Mac has not allowed Bluetooth for Twindesk. |
| Send setup now | yes | yes | Sends everything to the switch again. |
| Other PC is on the left / right | yes | yes | Tells the switch where the other PC's screen is. |
| Smooth pointer | yes | yes | On: the switch smooths the pointer's movement. Off: it places the pointer directly. On Linux it starts on. On a Mac it starts off with one screen and on with several, and each keeps its own choice. Try the other one if the pointer feels jumpy or overshoots. The pointer may jump to a screen edge once when you change it. |
| Start at login | yes | | Turns the start at login on or off. |
| Quit Twindesk | yes | yes | Stops the helper. |

If the mouse's signal stays weak for 5 minutes and its movement arrives late, the helper also shows a
notification, at most once a day. Put the switch near the mouse and keyboard, in the open: not behind a
PC, a screen or anything made of metal. On a Mac, allow notifications for Twindesk when macOS asks.

Pick the side on one PC only, or make both agree. PC 1 saying "Other PC is on the right" is the same as
PC 2 saying "Other PC is on the left".

### Updates

- Mac: the helper looks for a new version 10 minutes after it starts, then once a day. When one is out,
  its menu shows **Update to (version)**. It never updates by itself. After an update, macOS may ask
  for Bluetooth permission again.
- Linux: the helper looks 10 minutes after it starts, then once a day. It installs a new version by
  itself and restarts.
- On both, running the install command again also updates the helper.

### Remove a helper

- Mac: choose Quit Twindesk, then delete `Twindesk.app` from the Applications folder in your home
  folder.
- Linux: choose Quit Twindesk (or log out), then delete `~/.local/bin/twindesk-helper` and
  `~/.config/autostart/twindesk-helper.desktop`.

## Everyday use

### Switching at the screen edge

1. Move the pointer to the edge of the screen that faces the other PC. It stops there, however fast
   you move, so you can still use things at the edge, such as a scrollbar.
2. Push a little further, about 24 pixels past the edge. Pushes in the first moment (0.08 s) after
   the pointer reaches the edge don't count, so keeping on pushing also works.
3. The pointer appears on the other PC, at the same height, and the keyboard goes with it.

The first time, the switch does not know which side the other PC is on. Then a push past the left or
right edge switches, and the switch remembers that side. After that only that edge switches. The top
and bottom edges never switch.

If the PC with the keyboard and mouse disconnects (it goes to sleep or turns off), the switch moves to
the other PC if that one is connected.

When the switch changes PC, it first releases every key and button on the PC you leave. Keys you still
hold do not reach the new PC until you let go of them.

### What stops a crossing

| Situation | Why |
|---|---|
| A mouse button is held | So you can drag a window to the edge without changing PC. |
| Scroll Lock is on | Press Scroll Lock to keep the pointer on the current PC. Press it again to allow crossings. |
| The other PC is not connected | The switch never moves to a PC it cannot reach. |
| Game mode is on | Right Ctrl + G turns it on and off. See below. |
| You only touched the edge | You have to push about 24 pixels further. |
| It is the wrong edge | After the side is learned, only the edge facing the other PC switches. |

The button and the Right Ctrl double tap still switch PC while Scroll Lock or game mode is on.

### Hotkeys

All hotkeys use the **Right** Ctrl key. The left Ctrl key does nothing special.

| Keys | What it does |
|---|---|
| Right Ctrl, tapped twice quickly | Switch to the other PC. Tap it on its own, with no other key. |
| Right Ctrl + G | Game mode on or off. |
| Right Ctrl + P | Pair a keyboard or mouse. Also lets a new PC pair on a PC name that is not connected, for 2 minutes. |
| Right Ctrl + F12 | Forget all keyboards and mice. |
| Right Ctrl + S | Set up the PC that has the keyboard. |
| Right Ctrl + Shift + S | The same, and remember that this PC uses a German keyboard layout. |
| Scroll Lock | Lock the pointer to the current PC, or unlock it. |

The PC still sees the Right Ctrl key itself. The letter you press with it (G, P, S, F12) does not
reach the PC. Scroll Lock reaches the PC too.

Game mode and the Scroll Lock lock reset when the switch restarts.

### The button

| Action | What it does |
|---|---|
| Short press | Switch to the other PC. |
| Hold for 2 seconds | Pair a keyboard or mouse (the lights blink). Also lets a new PC pair, for 2 minutes. |

Do not hold the button while you plug in the power.

### Game mode

Some games read the raw mouse movement. In game mode the switch sends plain mouse movement, as a
normal mouse would, and edge switching is off. Press Right Ctrl + G to turn it on or off. To change PC
in game mode, use the button or tap Right Ctrl twice.

### On a Mac

When the switch knows a PC is a Mac, it swaps Alt and the Windows key for that PC. On a PC keyboard,
the key next to the space bar then works as Cmd. An Apple keyboard is left as it is: the switch
recognises it (by its maker's ID) and never swaps its keys, because Cmd is already next to its space
bar. With a PC keyboard and an Apple keyboard on one Mac, each works as printed. To turn the swap off
for all keyboards on that PC, use the console command `K1` or `K2`.

### Lock lights and media keys

The Caps Lock and Num Lock lights on your keyboard follow the PC that has the keyboard. Media keys
(volume, play) go to that PC as well.

## The console (advanced)

The console is a text window into the switch. You need it only for settings that the helpers and the
setup page do not cover, and for troubleshooting.

### Open the console

1. Plug the switch's USB-C cable into a computer instead of a charger. The switch keeps running from
   that computer's port.
2. Open a serial terminal program on the switch's port at 115200 baud.
   - macOS: `screen /dev/tty.usbmodem* 115200` (quit with Ctrl + A, then K, then Y).
   - Linux: `screen /dev/ttyACM0 115200`. You may need permission for the port (on many systems,
     membership of the `dialout` group).
   - Windows: a serial terminal such as PuTTY, on the switch's COM port.
   - Any system with Python: `python -m serial.tools.miniterm PORT 115200` (it comes with esptool).
3. Press `?` to see the list of commands.

You will see log lines from both boards mixed in. That is normal.

How to type commands:

- Single-letter commands (for example `s`, `m`, `1`) act at once. No Enter needed.
- Commands with a value (for example `o2 mac`) end with Enter. Type them quickly or paste them: a
  pause of about half a second also ends the command.
- `d` and `X` wait 3 seconds for the number that follows.
- Commands are case-sensitive: `s` and `S` are different.

Never type `~boot` at the start of a line unless you are updating the firmware. It stops the switch.
If you did, type `~run` and press Enter, or unplug the switch and plug it in again.

### Commands

`n` is the PC number, 1 or 2. Without it, most commands act on the PC that has the keyboard.

| Command | What it does |
|---|---|
| `?` or `h` | Show the list of commands. |
| `s` | Status: which PCs are connected, and each stored keyboard or mouse with its slot number: connected, asleep or missing. |
| `m` | Show each PC's settings, whether the switch knows its system, and whether a helper runs on it. |
| `1` / `2` | Switch to PC 1 / PC 2. |
| `P` | Pair a keyboard or mouse, and let a new PC pair for 2 minutes (like Right Ctrl + P). |
| `B` / `C` | Pair, but only a Bluetooth LE (`B`) or only a Classic (`C`) device. Useful for a mouse that does both. |
| `F` | Forget all keyboards and mice. |
| `X` then a number | Forget one keyboard or mouse slot. `s` lists the slot numbers. |
| `p` | List the PCs the switch is paired with (the C3-Zero's list; keyboards and mice are not in it). |
| `d` then a number | Forget PC pairing number n from the `p` list. |
| `f` | Forget both PCs. |
| `o` then `n` and a system | System for that PC: `linux`, `mac`, `macp`, `win` or `simple`. Example: `o2 win`. |
| `L` then `n` and a size | Whole-desktop size of that PC. Example: `L1 3840x1080`. |
| `L<` / `L>` | PC 2 is to the left / right of PC 1. |
| `L?` | Forget the side and learn it again from the next push. |
| `S` then `n` and a value | Exact pointer speed. Linux: -1 to 1. Mac: the number from `defaults read -g com.apple.mouse.scaling`. |
| `+` / `-` | Faster / slower pointer model for the PC that has the keyboard. |
| `K` then `n` | Swap Alt and the Windows/Cmd key on that PC, or swap back. |
| `R` then `n` and `rel` or `abs` | Pointer mode. `rel` (default): the PC moves the pointer. `abs`: the switch places it. |
| `W` then `n` | Send the scroll wheel in the other mouse report. Leave it alone unless told otherwise. |
| `Y` then `n` and `us` or `de` | That PC's keyboard layout, for what Right Ctrl + S types. |
| `u` | Same as Right Ctrl + S. |
| `N!` | Reset all PC settings (system, side, screens, pointer). Pairings stay. |
| `D` then a number | Smoothing of the relative pointer in milliseconds (the absolute pointer is never smoothed). 20 is the default, 0 is off. Lasts until the switch restarts. |
| `t`, `c`, `x`, `r`, `w`, `v`, `q`, `Q` | Tests. They type text, move the pointer, scroll or change the volume on the PC that has the keyboard. |

## Updating the firmware

The switch has two boards, each with its own firmware: the ESP32-DevKitC and the ESP32-C3-Zero.
Each firmware comes as two files. The full steps are in section 8 of the
[build guide](build-guide.md#8-flash-both-chips). New firmware files are on the
[releases page](https://github.com/MoemenMostafa/twindesk/releases/latest), and the
[browser flasher](https://moemenmostafa.github.io/twindesk/flash/) always has the latest.

| File | Use it for | Pairings and settings |
|---|---|---|
| `twindesk-c3-app.bin`, `twindesk-esp32-app.bin` | **Updates.** Written at address `0x10000`. | Kept. |
| `twindesk-c3.bin`, `twindesk-esp32.bin` | First flash, or to start over. Written at address `0x0`. | Wiped. |

### Before you update

- Update both boards to the same release. They talk to each other, and a new feature may need both.
- Use the update files (`-app.bin`) at `0x10000`. The full images at `0x0` wipe everything:
  - after a full flash of the **C3-Zero**, both PCs must forget the switch and pair again;
  - after a full flash of the **ESP32-DevKitC**, your keyboard and mouse must be paired again, and
    each PC must be set up again.
- In the browser flasher, use the **Update** buttons, and leave **Erase device** unticked.
- If a release says it needs a full flash, use the full images.
- Some updates also change how the switch presents itself to the PCs. If the pointer scrolls instead
  of moving after an update, forget the switch on that PC and pair again. See
  [Troubleshooting](#troubleshooting).

### Two ways to update

| | One cable, case closed | Browser, boards out |
|---|---|---|
| Tool | Python 3 and `esptool` on the command line | Chrome or Edge and the flash page (`firmware/flash/`) |
| Boards | Both stay in the switch. Only the switch's USB-C cable is used. | Each board on its own cable, taken out of the carrier |
| Steps | Build guide, section 8.3 | Build guide, section 8.2 |

In short, the one-cable way works like this:

1. Plug the switch's USB-C cable into your computer.
2. Flash the C3-Zero directly over that cable with esptool:
   `esptool.py --chip esp32c3 --port PORT write_flash 0x10000 twindesk-c3-app.bin`.
3. Open a serial terminal on the port, press Enter, type `~boot` and press Enter. The ESP32 goes into
   its update mode. Close the terminal.
4. Flash the ESP32 through the C3-Zero with esptool, at 115200 baud and with
   `--before no_reset --after no_reset`:
   `esptool.py --chip esp32 --port PORT --baud 115200 --before no_reset --after no_reset write_flash 0x10000 twindesk-esp32-app.bin`.
5. Open the terminal again, press Enter, type `~run` and press Enter. The ESP32 restarts. If nothing
   happens after 2 seconds, type `~run` and Enter again.

Do not flash the DevKit through its own micro-USB port while it sits in the carrier. It does not
work there.

If the C3-Zero does not start its update mode, push a thin pin through the small pinhole in the
cover. It presses the C3-Zero's BOOT button. Hold it while you plug in the cable, then let go.

### After you update

With the update files, nothing: the PCs, keyboard and mouse reconnect by themselves, and each PC
keeps its setup.

After a full flash:

1. On each PC: forget the Twindesk device and pair again (see [Pair each PC](#pair-each-pc)).
2. Pair your keyboard and mouse again.
3. Set up each PC again. With a helper, choose **Send setup now** in its menu.

## Troubleshooting

### The keyboard or mouse will not pair

- Remove it from every PC's Bluetooth list first. A mouse still paired with a PC may refuse the switch.
- Put only one device into pairing mode, and hold it close to the switch. The switch picks the
  strongest signal.
- Put the device into pairing mode *before* you start pairing on the switch. The search lasts about
  10 seconds.
- An older Classic keyboard may ask for a code: type `0000` and Enter on it.
- The switch remembers up to 8 keyboards and mice. With 8 stored, a new one fails. Forget one with the
  console (`X`), or forget all with Right Ctrl + F12.
- A mouse that does both Classic and LE: try the console command `B` (LE only) or `C` (Classic only).

### The keyboard or mouse does not come back after power-up

- Press a key on a Classic keyboard. It reconnects when it wakes up.
- Bluetooth LE devices are retried every second. Move the mouse or press a key to wake them up.
- Change the batteries.

### A PC does not see "Twindesk PC 1" or "Twindesk PC 2"

- A name is hidden while a PC is connected to it. If the other PC uses PC 1, pick PC 2.
- The PC sees the name, but pairing fails: that name already belongs to a PC. Press Right Ctrl + P
  on the switch (or hold its button for 2 seconds), then pair within 2 minutes.
- Check that the switch has power.
- If the PC paired with the switch before, it may list it under an old name such as "Twindesk".
  Forget that entry and search again.

### A PC does not reconnect, or keeps dropping

1. Forget the Twindesk device on the PC, press Right Ctrl + P on the switch, and pair again
   ([Forget and pair again](#forget-and-pair-again)).
2. If that fails, open the console. Type `p` to list the paired PCs, then `d` and the number of that
   PC. Pair again from the PC.
3. On a Mac, after Bluetooth was turned off and on, click Connect in the Bluetooth settings.
4. On Linux, the helper connects the switch again after a drop, unless you disconnected it yourself.
   This needs BlueZ 5.82 or newer (`bluetoothctl --version`). With an older one, click Connect in the
   Bluetooth settings when the switch does not come back.

### The mouse scrolls instead of moving after a firmware update

The update changed how the switch describes its mouse to the PC. The PC still uses the old
description. Forget the Twindesk device on that PC and pair again. Do this on each PC that shows the
problem.

### Nothing reaches any PC

- If the light of the PC you are on blinks slowly, that PC is not connected. Press the button once, or
  tap Right Ctrl twice, to go to the other PC.
- If that light goes dark for a moment every 2 seconds, a keyboard or mouse has dropped. Check that it
  is switched on and its battery is not flat, then press a key or move it.
- If both lights are off: after power-up, wait a moment for both PCs to reconnect. The switch waits
  up to 5 seconds for PC 1, then goes to PC 2 if only PC 2 is back.
- If you held the button while plugging in, unplug and plug in again without touching it.
- If it still does not work, open the console. If the log says "C3 link LOST", the two boards are not
  talking. Unplug the switch, check that both boards sit fully in their sockets, and try again.

### The pointer switches too early

The switch estimates where the pointer is. If its estimate runs ahead of the real pointer, it hands
over before you reach the edge.

- Set up the PC (helper app or setup page). The screen size or system may be wrong.
- If you change the PC's mouse speed, the helper sends the new speed. On Windows there is no helper:
  adjust the switch with the console `+` and `-` (or `S`).
- If something else moved the pointer (a touchpad on that PC, an app), the estimate drifts. Push the
  pointer against the edge away from the other PC once. The estimate and the real pointer meet again
  there.
- Very old firmware handed over early on fast flicks. Update the firmware.

### The pointer needs a long push, or does not switch at all

- Set up the PC. Until then the switch assumes a very wide desktop. You then have to push longer after
  you have been at the far edge.
- Check that the other PC is connected (its light does not blink slowly).
- Check that Scroll Lock and game mode are off.
- Let go of all mouse buttons.

### The pointer crosses at the wrong edge

The switch learned or was told the wrong side. Fix it in one of these ways:

- In a helper's menu, choose "Other PC is on the left" or "on the right".
- On the setup page, under Change details.
- In the console: `L<` (PC 2 is to the left of PC 1), `L>` (to the right), or `L?` to learn it again.

### Keys come out twice, or presses go missing

- The switch filters key chatter. If a key reports a second press within 30 ms of being released,
  the switch drops it. This fixes a worn key that types "thee" instead of "the".
- A double press more than 30 ms apart gets through. That comes from the keyboard itself.
- The filter never drops a normal press. A missing key comes from the keyboard, its battery, or its
  radio link. Change the batteries and move the keyboard closer.

### Right Ctrl + S typed in the wrong place, or did nothing

- The switch types on the PC that has the keyboard. Move the pointer onto the right PC first.
- If it typed a command into the wrong window, delete it. No Enter was pressed, so nothing ran.
- If the switch thinks a Windows PC or a Mac is Linux, set the system. Use the setup page (Change
  details, then System), or the console: `o1 win`, `o2 mac` and so on.
- If the PC's light flickered and nothing was typed, the switch does not know that PC's system. Set it
  as above, then press Right Ctrl + S again.
- On a Mac or Linux PC with the helper running, Right Ctrl + S does nothing. That is expected.
- With a keyboard layout other than US or German, type the install command yourself.

### The setup page cannot find the switch

- Press Right Ctrl + S on that PC first. The Twindesk setup device is visible for 3 minutes only.
- Use Chrome or Edge.
- On Linux, turn on Chrome's experimental web platform features (the page shows how).
- On a Mac, the page cannot reach the switch. Use the Mac helper.

### The Mac helper says "Bluetooth permission needed"

Choose **Open Bluetooth settings…** in its menu, and allow Twindesk.

### The Linux helper does not install

The installer prints the command for the missing packages (Python GObject and GTK). Run it, then run
the install command again. If the helper stops right after it starts, the installer prints a command
that shows why.

### Cmd and Option are swapped on a Mac

The switch swaps Alt and Cmd for PC keyboards on a Mac, and leaves Apple keyboards alone. A keyboard
that is not made by Apple but has a Mac layout gets swapped too. Type `K1` or `K2` in the console for
that Mac to turn the swap off for all keyboards there.

### The pointer stutters or lags

- The console command `m` shows how evenly the mouse reports arrive. "slow:" lines in the log mean
  reports arrived late from the mouse.
- Change the mouse's batteries and move it closer to the switch. The helper's menu shows whether the
  mouse's signal is good or weak.

## Forgetting pairings and factory reset

The switch keeps three kinds of memory. You can clear each one on its own.

| To forget | Do this | Then |
|---|---|---|
| All keyboards and mice | Right Ctrl + F12, or the console `F` | Pair them again. |
| One keyboard or mouse | Console `X` and its slot number | Pair it again if needed. |
| Both PCs | Console `f` | On each PC, forget the Twindesk device, then pair again. Any PC may pair now. |
| One PC | Console `p`, then `d` and its number | On that PC, forget the Twindesk device, then pair again. Any PC may pair on that name now. |
| PC settings (system, side, screens, pointer) | Console `N!` and Enter | Set up each PC again. Pairings stay. |

### Factory reset

There is no single reset button. To bring the switch back to new:

1. In the console, type `F` (forget keyboards and mice).
2. Type `f` (forget both PCs).
3. Type `N!` and press Enter (reset PC settings).
4. On each PC, forget the Twindesk device.

A full flash of both boards (the images at `0x0`) also clears everything, see
[Updating the firmware](#updating-the-firmware).

## Safety and privacy

### Power

- Power the switch only through the C3-Zero's USB-C port, from a USB port or a USB charger.
- Use one cable. Do not plug in the DevKit's micro-USB port while the switch runs.
- Do not hold the button while you plug in the power.

### What the switch sees

The switch sits between your keyboard and your PCs. It sees every key you press and every mouse
movement. This is how any keyboard switch works.

What the firmware does with it:

- Keys and mouse movement go to one place only: the PC that has the keyboard, over an encrypted
  Bluetooth link.
- The switch does not store your keystrokes and does not write them to its log.
- The firmware has no Wi-Fi code. Nothing goes to the internet from the switch.
- The switch sends your keyboard its lock lights (Caps Lock, Num Lock).
- The log on the USB-C console contains Bluetooth addresses, device names and setup settings, but no
  keystrokes.
- The switch stores, in its own memory: the pairings, the names and addresses of your keyboards and
  mice, and each PC's settings.

### Who can connect

- **PCs.** While a PC name (Twindesk PC 1 or PC 2) is not connected, the switch shows it so its PC
  can reconnect. Pairing needs no code. A name that has never had a PC (a new switch, or after you
  made the switch forget that PC) accepts any computer that pairs. A name that already belongs to a PC
  accepts a new computer only in the 2 minutes after Right Ctrl + P or a 2-second button hold. In
  those 2 minutes, a stranger nearby could pair first; a computer on a name gets your keystrokes when
  you switch to it. Now and then, check with the console `p` that only your PCs are paired.
- **Keyboards and mice.** Pairing needs no code, and the switch takes the strongest device in pairing
  mode. Pair when no unknown device nearby is in pairing mode.
- **Twindesk setup.** For 3 minutes after Right Ctrl + S, any nearby device can connect to Twindesk
  setup without a code. It can change setup settings (system, screen size, side) but receives no
  keystrokes.

### The helper apps and the setup page

- The helpers talk to the switch over the Bluetooth link the PC already has.
- Their only internet traffic is to the project's GitHub page: to look for updates once a day, and to
  download them. The Linux helper installs updates by itself. The Mac helper asks first.
- The setup page runs in your browser. It measures your screens on the PC and sends the result only to
  the switch over Bluetooth. Loading the page from GitHub Pages sends GitHub the page address. When the
  switch opens it, that address includes the PC number, the system and the side.
