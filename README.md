# ZoneFlash

An app for the Radtel RT-950 Pro with the CEC Dock firmware by KD8CEC: pick a memory zone, see its channels with name and
frequency, and jump to one. It only reads the channels: it never writes, deletes or transmits.

Keys: 1-9 / 0 open a zone, the arrows move, MENU opens a zone or goes to the channel, EXIT goes back.
Press # once on the zones screen and PF1 opens ZoneFlash from the main screen (it replaces Band Up on PF1; change it back in
Setup > Keys). After an update press # again: the radio drops the binding when a package is replaced.

## Build

Needs the CEC Dock SDK (https://github.com/phdlee/RT950-DockSDK) and the Arm GNU toolchain. Set the path of the SDK in the last
line of the `Makefile`, then run `make`: the package is `build/zone.cpk`.

## Licence

GNU General Public License version 3, see `LICENSE`.

IZ8UYT Sandro
