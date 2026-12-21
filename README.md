# ZoneFlash

An app for the Radtel RT-950 Pro with the CEC Dock firmware by KD8CEC: pick a memory zone, see its channels with name and
frequency, and jump to one. It only reads the channels: it never writes, deletes or transmits.

Keys: 1-9 / 0 open a zone, the arrows move, MENU opens a zone or goes to the channel, EXIT or PF2 goes back one step.
Opened from a memory channel it starts at the channels of that zone, in VFO mode at the zones.

One key for everything: bind PF2 to ZoneFlash in Setup > Keys. PF2 then goes from the frequency back to the channels, the zones
and out. Or press # once on the zones screen and PF1 opens ZoneFlash from the main screen (it replaces Band Up on PF1; change it
back in Setup > Keys). After an update bind the key again: the radio drops the binding when a package is replaced.

## Changes

* 1.5: PF2 goes back one step like EXIT; opened from a memory channel ZoneFlash starts at the channels of its zone; the current
  zone is also found when the zones are off in the radio's menu.
* 1.3: first release.

## Build

Needs the CEC Dock SDK (https://github.com/phdlee/RT950-DockSDK) and the Arm GNU toolchain. Set the path of the SDK in the last
line of the `Makefile`, then run `make`: the package is `build/zone.cpk`.

## Licence

GNU General Public License version 3, see `LICENSE`.

IZ8UYT Sandro
