# TPFanCtrl2 <img src="https://raw.githubusercontent.com/Shuzhengz/TPFanCtrl2/main/fancontrol/res/app.ico" alt = "App Icon" width = "30"/>

ThinkPad Fan Control 2, a fan control utility for ThinkPad users running Windows 10/11

## About

This is a fork of the [original TPFC](https://github.com/ThinkPad-Forum/TPFanControl/tree/master/fancontrol), and is based on 
[byrnes' dual fan mod](https://github.com/byrnes/TPFanControl).
It's updated it to work with two fan devices. The default fan profile prioritizes fan noise, with fans only turning on at 60C. This can be changed by editing 
`tpfancontrol.ini`.

Visual Studio 2022 Community was used to build and debug.

<p align="center">
  <img src="https://raw.githubusercontent.com/Shuzhengz/TPFanCtrl2/master/fancontrol/res/TPFC2.png" alt="Example Photo" width="750"/>
</p>

**Important: This software is released as a public domain software, there is no warranty or promise of bug fixes. The binaries and its source code are provided "as is", 
and should be used at your own risk. For more information, please refer to <http://unlicense.org/>.**

Please note that I'm very busy with other work for the time being so it'll take a while for me to get to new issues, however please feel free to create pull requests,
I will review those as soon as possible.

Also check out scorpion421's plugin [here](https://github.com/scorpion421/TPFanCtrl2---Fan-Control-Plugin)

## Requirements

Install [PawnIO](https://pawnio.eu/) (signed kernel driver used for low-level embedded controller access). The required PawnIO modules (`LpcThinkpadEC` and `LpcACPIEC`) are embedded in the executable.

Administration permission is required for the program to be able to control system fan speed.

Windows 10 or 11 is required to run the program. Windows XP, Vista, 7, and 8 may work, but are untested and should not be expected to.


## Configuring

Most options can also be edited in the GUI: right-click the tray icon and choose **Settings...**. The settings dialog covers modes and timing, Smart Fan profiles (with a level editor), sensors and offsets, interface/logging options and hotkeys. It saves changes back to `TPFanControl.ini` and applies them immediately; `Start minimized` and `Slim dialog` take effect after a restart.

Enable **Settings → Interface → Sensor peaks in tooltip** to show the highest reading for each sensor used by fan control in the tray tooltip. The option is off by default. Turning it off clears the peaks and stops tracking them without affecting normal fan control. Peaks also reset when the program restarts or the sensor configuration changes.

If no usable temperature readings remain (including when all active sensors are ignored), Smart and Manual modes return fan control to the BIOS. Select Smart or Manual again after checking the sensors.

You can configure the behaviour of the program by editing the values inside the `TPFanControl.ini` file that comes with the program,

The `TPFanControl.ini` file should always be in the same directory as the `fancontrol.exe` executable file.

Example of configurable parameters:

- Temperature refresh cycle time
- Start minimized in the taskbar tray
- Max read errors before the program auto shuts down
- Log program log to file & log data to CSV file
- Configure the fan curve in smart mode
- Configure a second smart mode that is accessable in the tray
- Temperature threshold to exit the manual mode

### Manual Fan Levels

| Normal: | Advanced:|
| --- | ----------- |
| 0 - Off | 0 - Off |
| 1 - 30% | 50 - 40% |
| 2 - 40% | 60 - 60% |
| 3 - 45% | 70 - 100% |
| 4 - 50% | 80 - 100% |
| 5 - 60% |
| 6 - 65% |
| 7 - 65% |

<h5>Advanced level value is converted into hex before being read by the EC, the value above is a rough estimate of what to expect</h5>

<h5>The 0-7 range is intended to be used as the fan levels intended by the manufacture (7 being the highest that the laptop BIOS can go), and to take full advantage of 
the fan you'll need to enter 0-128 in hex (for example, 128 in hex is 0x80, which is entered as 80).</h5>

### Additional Information

You can find additional information here on the ThinkPad Wiki: [https://thinkwiki.de/TPFanControl](https://thinkwiki.de/TPFanControl).


## Publishing a GitHub release

Push a new tag on a commit from `main`. Use `vX.Y.Z-beta.N` for a pre-release (N starts at 1) or `vX.Y.Z` for a stable release. Each numeric component must fit in 16 bits. Ordinary branch pushes do not publish anything.

```sh
# Example: publish a beta from main
git fetch origin
git tag v2.4.0-beta.3 origin/main
git push origin refs/tags/v2.4.0-beta.3
```

For a stable release, use a new stable tag in both commands above. Check **Actions → Publish release** for build errors. The workflow uses the built-in GitHub token and publishes the Win32 ZIP, `SHA256SUMS.txt`, generated release notes and the corresponding [PawnIO.Modules sources](https://github.com/namazso/PawnIO.Modules/tree/0.2.12). Install the PawnIO driver separately.

## Building Instructions

Building this program requires Microsoft Visual Studio 2022 Community

The build copies `TPFanControl.ini` to the output folder only if it is missing. Rebuilding preserves settings saved next to the executable.

The project currently builds with the configuration: `Debug` `Win32` (You will need admin permission to run the built program)

Do not build the project without TPFCIcon and TPFCIcon_noballons, they are necessary parts of the application and the main fan control software will not function without 
them

The source code of spinoff releases of the program (i.e. 2.1.5 B) for different machines are stored within the archive direcotry, you can build them by subsituting the 
main fancontrol directory with the fancontrol directory of the desiered version. Note that TPFCIcon and TPFCIcon_noballons should stay the same for every release.

### Note

If you get Linker Tools Error LNK2026: module unsafe for SAFESEH image when building:

- Go to Project properties -> Configuration Properties -> Linker -> Advanced
- Disable option `Image has Safe Exception Handlers` (No (/SAFESEH:NO)

## Running at startup

Run TPFanControl as administrator, open **Settings → General**, check **Start with Windows**, and click **OK**. TPFanControl will start at your next Windows sign-in, using the administrator rights required by PawnIO. The option is off by default and applies only to the account running TPFanControl.

If you previously made a `shell:startup` shortcut, remove it to avoid a second launch. Keep the executable in a folder that other users cannot modify. Before moving it, turn the option off, then turn it back on from the new location.

## Uninstall

If enabled, uncheck **Start with Windows** in settings and click **OK** before deleting the program folder and INI file. Remove any startup shortcut you created manually.

## Known Issues

On single-fan devices, the fan speed will sometimes fail to show up. The problem is in the process of being fixed

Sometimes the fans will fail to sync, with one ramping up and the other not.
This will usually fix itself, but to fix it manually, switch to BIOS mode, then switch back to the desired mode

It will also sometimes take a longer time for the speed to update and the fans to spin up.
This is caused by EC management for the newer ThinkPad BIOS. There is currently no way around it.

### ThinkPad P50

P50 Laptop users should use the 2.1.5B release as the fan control parameters are different, but the temperature is currently broken in the build, so it is recommended to 
use it in manual mode only

### Thinkbooks

Some thinkbook models have different EC address, so the program might not work

## Bleeding Edge Releases

FanDjango is currently refactoring, streamlining and cleaning up TPFanControl2, clarifying messages and log texts and
also adding some enhancements as requested by users in the issues here in this repo. These are **early beta** released under
FanDjango's [V2.3.9 release](https://github.com/FanDjango/TPFanCtrl2/releases/tag/V2.3.9). When sufficient feedback is
received these may be incorporated into the main trunk here.

Confirmed support for: P53, Z13, Z16 Gen 1, Z16 Gen 2, P16 Gen1 AMD, T16 Gen1 AMD, X1 carbon gen12, X230T, P1 Gen7

### Contributing

Please open a pull request and have at lease one review to merge it into main

By doing so, you agree to dedicate your contribution to the public domain. In compliance with the Unlicense license, you must agree to the following:

> I dedicate any and all copyright interest in this software to the
public domain. I make this dedication for the benefit of the public at
large and to the detriment of my heirs and successors. I intend this
dedication to be an overt act of relinquishment in perpetuity of all
present and future rights to this software under copyright law.

For more information, please refer to <http://unlicense.org/>

## Licensing
This program is under the Unlicense "license"

This means that the software is released into the public domain, and therefore does not technically have a license

The author claims no copyright, copyleft, license or whatsoever for the program itself. You may use, reuse or distribute its binaries or source code in any desired way 
or form, Useage of binaries or source shall be entirely and without exception at your own risk.
