# USBODE: the USB Optical Drive Emulator

Ever wanted a GoTek for CDs? If you have a Raspberry Pi Zero W or 2 W, USBODE turns it into a virtual optical drive. It allows you to store many disk images on a MicroSD card and mount them through a web interface. This project was featured on [Phil's Computer Lab](https://www.youtube.com/watch?v=Is3ULD0ZXnI), and his video provides an excellent demo.

## Features

- Acts as an optical drive on retro computers equipped with USB.
- Switch images whithout rebooting or ejecting.
- Install and run optical disc-based programs, including multi-disc titles.
- Supports ISO images, and with [some caveats](#BIN/CUE-Limitations), BIN/CUE images.
- Use the [Waveshare OLED HAT](https://www.waveshare.com/wiki/1.3inch_OLED_HAT) to swap images without the need for a web interface.
- Or, use the [Pirate Audio Line Out/LCD HAT](https://shop.pimoroni.com/products/pirate-audio-line-out) (`PIM483`), which also has a Line Out, enabling CD audio.
- Ability to use PWM audio for CD Audio (low quality, but works in a pinch), needs to be configured in the settings menu through the web UI.
- Some users have reported success with the IQaudio DAC+, however this would have to be used with a zero without headers since the headers on this device are backwards.
- Audio via the HDMI port (this might be the most expensive option though). Read details below.


Note: Some forms of CD-ROM copy protection won’t work with USBODE.

## Requirements:

1.  A supported Raspberry Pi SBC, please review the following table for details:
    
    | Model                          | Support status | Notes |
    |--------------------------------|----------------|-------|
    | Raspberry Pi A/A+ (2014)       | Unsupported    | Requires USB Host mode to operate |
    | Raspberry Pi 2 B (2015)        | Unsupported    | Requires USB Host mode to operate |
    | Raspberry Pi Zero (2015)       | Supported      | As of 2.9.2 now supported |
    | Raspberry Pi Zero W (2017)     | Supported      | If purchasing a new Pi, try to get WH model (this has headers) |
    | Raspberry Pi Zero 2 W / WH (2021)| Supported      | If purchasing a new Pi, try to get WH model (this has headers). Has multi-processor support, which may be used in the future by USBODE |
    | Raspberry Pi 3 Model A+ (2018)       | Supported      | Requires USB-A-to-USB-A cable. |
    | Raspberry Pi 3 Model B (2016) / B+    | Unsupported   | No USB host mode on this model (2018) |
    | Raspberry Pi 4 (2019)/4B (2019)   | Supported    | Use USB-C power port for gadget mode. All RAM configurations supported |
    | Raspberry Pi 400               | Unknown Support     | I'm unsure if this model works |
    | Raspberry Pi 5 (2023)                | Unsupported    | USB host-mode stack not supported by current dependencies. |

2.  A target computer (i.e. the computer you want to emulate optical drives on) that supports USB.
3.  A computer to perform the initial setup on. Needs to be running any modern OS and have a MicroSD card reader/adapter.
4.  (Optional) A 2.4 GHz Wi-Fi network. The Pi will connect to this network and will then be controllable through a web browser. Any device that is connected to that same network can then be used to control the USBODE. This includes mobile devices and even retro computers running IE 6 or above.
5.  A MicroSD card. Previous limitations of 256 GB have been resolved and has been tested with SDCards up to 1TB. Cards marked A1 or A2 will perform better.
6.  A [Micro USB](https://en.wikipedia.org/wiki/USB_hardware#/media/File:MicroB_USB_Plug.jpg) cable (not [Mini USB](https://en.wikipedia.org/wiki/USB_hardware#/media/File:Cable_Mini_USB.jpg)) that can transfer data along with power.
7.  The latest [USBODE Circle Release](https://github.com/danifunker/usbode-circle/releases).

### Optional Stuff

- USBODE supports the Waveshare OLED HAT and the PirateAudio Line Out/LCD HAT. The Pirate Audio HAT requires no configuration. The Waveshare requires that you change one line in the `config.txt` file. See Initial Setup below. There are some new considerations for the Waveshare OLED HAT, please see details below.
- The PirateAudio HAT also enables CD audio. An aux cable going into your sound card's Line In port will play that audio over your computer's speakers. Additionally, enterprising users have created 8mm-to-4-pin converter cables, allowing them to connect their Pi to their sound card's internal Line In port. You'll need to know your sound card's pinout to make one for yourself, as they vary between models.
- For Audio setup via HDMI, a number of additional components (~$30 USD) is required in order for it to work, read below for further details
- If using a Raspberry Pi 4, USB Audio might work, but this is untested (please provide comments in a new github issue!)

## Initial Setup

1.  Download the [latest release](https://github.com/danifunker/usbode-circle/releases) `.img` file. For Raspberry Pi Zero W (not 2) use the 32-bit build, all other supported Raspberry Pis can use either builds, but be aware 32-bit is tested more thoroughly.
2.  Mount the MicroSD card on the setup computer. Using the Raspberry Pi Imager, flash the latest release image to the MicroSD card. To perform this:
    - Open the Raspberry Pi Imager.
    - Under Raspberry Pi Device, choose No Filtering
    - Under Operating System, choose `Use Custom`
    - Select the `.img` file that was downloaded in step 1
    - Under Storage, select the SD card to flash
    - Click Next. If the Imager gives you an error, try using diskpart's Clean command, then try again, or check out our [Discord](https://discord.gg/UWdcyzXetG).

    Alternatively, you can skip step 1 entirely and have the Imager download and verify the release for you. Every USBODE release ships an Imager OS list at
    <https://github.com/danifunker/usbode-circle/releases/latest/download/os-sublist.json>, which always points at the current stable release. Start the Imager with that list as its repository:

    - macOS: `"/Applications/Raspberry Pi Imager.app/Contents/MacOS/rpi-imager" --repo https://github.com/danifunker/usbode-circle/releases/latest/download/os-sublist.json`
    - Windows: `"C:\Program Files (x86)\Raspberry Pi Imager\rpi-imager.exe" --repo https://github.com/danifunker/usbode-circle/releases/latest/download/os-sublist.json`
    - Linux: `rpi-imager --repo https://github.com/danifunker/usbode-circle/releases/latest/download/os-sublist.json`

    "USBODE 32-bit" and "USBODE 64-bit" then appear directly under Operating System, and the Imager checks the download against the checksums published with the release. The URL always resolves to the current release, so it never needs updating, but the Imager does not remember `--repo` between launches — it has to be passed every time. If you use it often, make a shortcut for it, for example on macOS or Linux:

    ```
    alias usbode-imager='rpi-imager --repo https://github.com/danifunker/usbode-circle/releases/latest/download/os-sublist.json'
    ```

    On Windows, create a desktop shortcut to `rpi-imager.exe` and append the `--repo ...` argument to the Target field.

    Note that this list tracks stable releases only; the `build-NNN` prereleases are not included, so grab those `.img.xz` files by hand as in step 1.
3.  If required, re-insert the MicroSD card if a `bootfs` volume is not listed. Open the `bootfs` volume on the MicroSD card, open the file labeled “wpa_supplicant.conf”.
4.  Under `country=GB`, replace “GB” with the [two digit code for your country](https://en.wikipedia.org/wiki/ISO_3166-1_alpha-2#Officially_assigned_code_elements) if needed. Different countries use different WiFi frequencies; if you are in the US, the device will not connect to US wifi unless you change this line to `country=US`.
5.  Under `ssid=”MySSID”`, type in the name of your WiFi network between the quotes. Keep in mind that the Pi supports only 2.4 GHz wifi signals.
6.  Under `psk=”WirelessPassword”`, type in your WiFi’s password between the quotes.
7.  The other lines in this file likely don’t need to be changed. However, if your network uses different key management or other security configurations, this file can be modified to comply with those settings.
8. Safely remove the MicroSD Card from the computer as to reduce the likelyhood of corrupt files.
8. Plug the MicroSD card into the Raspberry Pi and connect the Raspberry Pi to a computer to complete setup. If using a pirateaudiolineout (PIM483) screen, a setup screen will appear. The device will reboot itself automatically within 60 seconds once setup has completed. Be aware, no networking is available during this phase.
9. Once the initial setup has completed, remove the MicroSD card from the Raspberry Pi and copy image files to the IMGSTORE volume on the SDCard. Remember to always Safely remove the MicroSD card from the computer, however it is safe to just pull the power from the Pi in most instances.

Setup is now complete. See the instructions below to learn how to use the USBODE.

## Upgrading USBODE Versions
To upgrade USBODE without losing any of your disc images or settings, first make sure the version is at least 2.14.0 for PirateAudio, or 2.18.3 for Waveshare. ***Alternatively, you can set the screen to pirateaudio screen during the upgrade if you are on a version higher than 2.14.0 and are using the waveshare screen, but be aware the upgrade messages will not appear on the screen***. 

Next, download the following files from the release you are trying to ugprade to:
- sysupgrade.tar
- sysupgrade.crc
- sysupgrade64.tar
- sysupgrade64.crc

Place all of those files onto the root of the bootfs SDCard partition, and reboot the Pi. If you know which architecutre you are using, only copy that set of architecture files over. The update-service will detect which file should be extracted. Be aware the .crc file is not optional and is used to do a quick verification the of the tarball prior to installing the version.

The update process should start and usually takes less than 5 minutes to complete. Some screen messages should appear, however failure messages don't seem to work properly so if you see it hanging after about 10 minutes, that probably means the update failed.

It is also possible there might be additional files that have been added by Mac, if USBODE isn't starting correctly and the sdcard has recently been connected to a Mac, plug the SDCard back into the mac, then open a terminal on that mac and run the following command `find /Volumes/bootfs -iname '*._*' -exec rm -f {} \;` to cleanup any remnants of it. Be sure to eject the SDcard correctly by either using the eject button in finder, or if still in the shell `diskutil eject /Volumes/bootfs`. As long as no errors appear the disk will be ejected sucessfully so you can take it out from the Mac.

Worst case, take a backup of the SDCard and re-flash the image using the Raspbery Pi Imager.

## Using USBODE

1.  Connect the Pi to the target computer.
	-   Zero W/Zero 2W: Connect the MicroUSB end to the Pi's "USB" port, not the “PWR” or “PWR IN” port. Connect the USB-A end into your target computer. Do not connect any other power to the Raspberry Pi 3A+ as it can cause a power loop.
	-   3a +: Connect one of the USB-A ends into the Pi's USB-A port and the other into your target computer. Do not connect any other power to the Raspberry Pi 3A+ as it can cause a power loop.
	-   4b +: Connect the USB-C end to the "Power In" port, and the USB-A end into your target computer.
2.  The Pi should immediately turn on. It will then boot into the Circle environment, which takes about 7 seconds on a Pi Zero W 2 and an A1-class card. If the target computer is set up to use USB devices, it should quickly see the Pi as an optical drive.
    - Drivers may need to be installed under Windows 98, such as [nUSB](https://www.philscomputerlab.com/windows-98-usb-storage-driver.html). For DOS, we recommend the [USBASPI community driver](https://web.archive.org/web/20170907161705/https://www.mdgx.com/files/USBASPI.EXE).
    - **Windows 98 QuickInstall users — analog CD audio is fixed.** On QuickInstall v1.0.0 and later, analog CD audio (the built-in Windows CD Player) did not work: those versions replaced Windows' native USB storage stack with the SweetLow USB 2.0 stack, and the PLAY AUDIO command never reached the drive. It affected any USB CD-ROM drive, not just USBODE. **SweetLow** (also known as [LordOfMice](https://github.com/LordOfMice)) diagnosed it and wrote `USBCDHLP.VXD`, a small IOSUBSYS helper that restores the ATAPI command path for USB CD-ROM drives while leaving ordinary USB storage alone. It is confirmed working with USBODE. Download it from:

      `http://sweetlow.orgfree.com/download/usbcdhlp.zip`

      **Copy that address and paste it into your browser's address bar rather than clicking it.** The site can reject requests that arrive from another page, in which case clicking returns an error instead of the download.

      To install, copy `USBCDHLP.VXD` into `C:\WINDOWS\SYSTEM\IOSUBSYS\` and reboot. Leave QuickInstall's patched `USBNTMAP.SYS` exactly as it is — the helper is designed to sit alongside it, not to replace it. If you used an earlier build of the helper, open Device Manager once and remove any leftover CD-ROM entry belonging to a device that is not a CD drive, then reconnect it; that entry is cached in the registry and will otherwise persist. Should you ever want to disable the helper, delete or move the file — renaming it has no effect, because Windows loads every driver in that folder regardless of its name.

      Our thanks to SweetLow for tracking this down, writing the fix, and releasing the binaries into the public domain. The original report is [win98-quickinstall#151](https://github.com/oerg866/win98-quickinstall/issues/151). Data discs and digital audio playback (e.g. Winamp) were never affected.
3.  If the “wpa_supplicant.conf” file is configured correctly, it should automatically connect to your wifi network within 10 to 15 seconds of startup.

If you have any difficulties, help is available on [Discord](https://discord.gg/na2qNrvdFY).

### Configuring USBODE for DOS / Windows 3.X
1. Update `config.sys` file to use one of the USBASPI drivers, the one the developers recommend is the one like the one referred to in the previous section.
2. Update `config.sys` file to use a `usbcd1.sys` file. The developers recommend the panasonic one (`Panasonic USB CD-ROM Driver v1.0`).
3. Update `autoexec` to use `mscdex.exe` or `SHSUCDX.exe` with the switch `/d:usbcd001` since that is the default CDROM device name provided by usbcd1.sys.

### Configuring WiFi from the connected computer

If the Pi is already plugged in, WiFi can be set up without taking the MicroSD card out. Edit a `wpa_supplicant.conf` on the connected computer using the same format described in Initial Setup, then send it with the SCSI Toolbox client:

```
scsitb put <device> wpa_supplicant.conf
```

`WIFI.CFG` is also accepted, for systems limited to 8.3 filenames. Either name replaces USBODE's `wpa_supplicant.conf`; the contents are used exactly as if you had edited the file on the card. The upload is limited to 8 KiB, which is far more than a WiFi configuration needs.

Once the transfer completes, USBODE installs the file and reboots by itself to pick up the new settings. An upload that fails or is interrupted never reboots, and USBODE preserves your previous configuration: normally it stays exactly where it was, and in the rare case where it cannot be put back under its own name it is kept alongside as `wpa_supplicant.bak`.

Only those two destination names are accepted. This is not a general file upload, and no other file on the card can be written this way.

## Using the USBODE Web Interface

The browser interface is used to load images, shutdown/reboot the device, configure settings, and view logs.To access the interface, you’ll need the IP address of the Pi. Once it connects to your WiFi, this address can be viewed from your router’s configuration page. It should appear as “usbode” in the list of connected devices. If you use a display HAT, the display will also show the IP address. Use that IP address preceded by “http://” (not “https://”). For example, if your Pi’s IP address is 192.168.0.4, you would enter `http://192.168.0.4` into your browser’s address bar. The address http://usbode or http://usbode.local should also work as well.

### Loading an Image via the Browser Interface:

The Web Interface displays a list of available images, and denotes the currently loaded image. Images can be switched at any time by clicking on them.

### Ejecting a Disc

USBODE can present an empty drive, the same as a real drive with no disc in it. Click *Eject Disc* on the homepage and the drive stays empty until you click *Insert Disc* or load another image. Ejecting also works from the host itself, so the operating system's own eject command does what you would expect.

**Tip: your HAT can eject too.** From the home screen, the same control both ejects and re-inserts:

| HAT | Control |
|-----|---------|
| Waveshare OLED (SH1106 / SSD1306) | Push the joystick **down** |
| Pirate Audio (ST7789) | Press the **B** button |

Press it once to eject, again to insert. It only does this on the home screen — on any other page, down still moves the cursor. It also works even when the host has locked the drive, so it doubles as an emergency eject in the way a real drive's pinhole does. If you have set up a custom button mapping, this follows whichever button you assigned to *Down* rather than the defaults above.

The eject state survives a power cycle: if you power the USBODE off while ejected, it comes back up as an empty drive, and the image you had loaded is remembered so Insert brings it straight back.

**macOS users: eject from Finder, not from USBODE.** macOS locks the drive while a disc is mounted and then stops checking it, on the assumption that a locked disc cannot go anywhere. If you eject from the web interface or the HAT button instead, macOS keeps showing the disc until you click it in Finder, at which point it disappears and you get a "Disk Not Ejected Properly" warning. This is not a USBODE bug; it is what macOS does with any drive whose disc leaves without its permission. DOS, Windows and Linux all notice the eject on their own, so this only affects macOS.

### Configuration
- The Configuration page can be used to change HAT settings, configure audio output, USB speed, and whether logging is enabled and how verbose it is.
- The Display Configuration section lets you change what kind of HAT you have connected, if any. It also lets you change the screen's timeout, brightness when in use, brightness when asleep, and how long the sleep timeout is.
- Audio Configuration is used to choose what mode your audio output HAT uses, as well as the volume.
- USB Configuration can be used to change the Pi's USB mode. If your retro PC has issues with High Speed (USB 2.0), it may work with Full Speed (USB 1.1).
- Logging Configuration determines if logging is on, what file the logs get written to, and how much detail is included via Log Level.

An Audio Test function is also available on this page. Click "Execute Sound Test", and the USBODE will send a sound out the Line Out port. If your speakers, Line In port, etc. are configured correctly, you should hear it over your speakers.

### Shutting Down USBODE:

On the USBODE homepage, click *Shutdown USBODE*. The LED indicator on the Pi will flash for several seconds and turn off. Or if there is a HAT connected to the Pi, navigate through the menu to choose Shutdown. Be aware that removing power from this version of USBODE has not adversly affected developers in the same way the previous linux based version has.

## Copying Images onto USBODE

USBODE stores images on the MicroSD partition labeled IMGSTORE. You'll need to put .ISO and .BIN/.CUE files directly onto this volume. This can be done by connecting the SD card to the setup computer and copying files, or by connecting to the Pi via FTP (see [Using FTP](#Using-FTP)). Mounting the card to the setup computer is the fastest method by a significant margin. As of 2.19.0 USBODE also supports folder structures, see the Folder Support section below for further details.

If adding DVD images, (and the system needs to read the disc as "DVD"), add `.dvd` to the filename, so a file named MyMovie.iso would be named `MyMovie.dvd.iso`

**DVD Support is still a work in progress, but mostly stable now**

## Using USBODE with a HAT

1.  With the Pi off, plug the HAT onto the Pi's GPIO pins.
2.  PirateAudio HAT users can move to step 3. Waveshare users first need to edit the file `config.txt` on the SD card. Under `[usbode]`, note the line reading `“displayhat=pirateaudiolineout”`. Change this to `“displayhat=waveshare”`. This can also be set in the web interface once USBODE is up and running. When using the waveshare HAT, be aware there are some GPIO PIN conflicts with the I2S audio, so in order to resolve this conflict, either completely disable audio by editing `cmdline.txt` and removing the `sounddev=sndi2s` block, OR set it to HDMI either in the web interface or set `sounddev=sndhdmi`. Another option, if you actually have an i2s HAT with the waveshare is to override the default button layout for the waveshare. Look in [addon/displayservice/README.md](addon/displayservice/README.md) for specific instructions on how-to wire up your own SH1106 or ST7889 displays. Finally be aware that there is also an issue with PWM audio and the Waveshare, since the center button is shared with one of the PWM ones (GPIO 13). Remapping this button by setting a custom display should resolve the PWM issue.
3.  Plug the SD card into the Pi, and the Pi into the target computer. The screen on the HAT should turn on.
4.  The display will turn on a second or two after plugging in the Pi. The display will say “Not connected yet” until it connects to your wifi network, then that line will display the device’s IP address. On the PirateAudio display, the bottom will indicate what the buttons do. On the Waveshare HAT, Key 1 enters Browsing Mode, where you can see what images are on your SD card. The directional stick on the left side can then be moved up and down to traverse the list of images. Moving it left or right skips 5 images, making it easier to get to the bottom of a long list. Pressing the directional stick or Key 1 here will select that image and load it. Key 2 will back out of that screen without changing the image, and Key 3 is not currently implemented.

### Supported FileTypes
* ISO files
* BIN/CUE files (the files must have the same name, aside from extension)
* MDS/MDF files (Unsure if SafeDisc rips are supported, files must have the same name aside from extension)
* CHD but be aware performance is about half of what bin/cue is. It is possible to convert with a special arm compression by adding `-f -c cdzs,cdfl -hs 9792` to the chdman conversion (this requires MAME 280+). This is commonly recommended in the misterFPGA community

Other filetypes may be added in the future.

### BIN/CUE Limitations

BIN/CUE images with multiple .BIN files do not yet work correctly. There is a workaround, however: use chdman to convert the multi-bin file to chd, then convert
it back to a bin/cue. Example command lines:

`chdman createcd -i MultiBin.cue -o MultiBin.chd` 
Note CHD files are compatible with USBODE, but performance isn't perfect yet. So to convert back to .bin/cue use:
`chdman extractcd -i MultiBin.chd -o SingleBin.cue -ob SingleBin.bin`

If there are issues with CD playback, please try this first. The previous recommendation was to use an old unsupported software which does not properly support conversion.

### Using FTP:

1.  Open the FTP client of your choice.
2.  Select FTP as the protocol, not SFTP.
3.  Enter the USBODE's IP address (see the [Web Interface instructions](#Using-the-USBODE-Web-Interface)) into the Host Name field.
4.  Ensure the Port number is 21.
5.  If available, check the "Anonymous login" box. Otherwise, enter "anonymous" as the username.
6.  Navigate to `1:/` aka `USB` (`1:/` is the internal name for the second partition, USB is the incorrectly labeled drive name available through the FTP server), and drop image files into it.

## HDMI Audio Support
USBODE version 2.6.0 introduces HDMI audio support. Testing & development revealed some quirks about getting this configuration setup. In order to support HDMI audio out, the following components are required:

- HDMI Cable: Pi Zero W / Zero 2 W uses Mini HDMI, Pi 3A+ Uses Standard HDMI and Pi4B uses MicroHDMI. For reference, the Pi5 also uses MicroHDMI. It is also possible to use adapter to switch the connector types, but be aware there isn't much space on much of these Pis!
- HDMI Audio Splitter. One of the developers had purchased this specific [HDMI Audio Extractor, HDMI Audio Splitter](https://www.amazon.com/dp/B017B6WFP8) however it should work with most / all HDMI audio splitters
- HDMI Dummy Dummy Plug: One of the developers purchased this specific [Pack of 3 HDMI 4K Dummy plugs](https://www.amazon.com/dp/B0CKKLTWMN)
- Sound Cable to connect 3.5" sound cable into sound card (same audio aux cable would work from the PirateAudioLineOut solution)
*Keep in mind that the HDMI audio splitter will probably require it's own power as well.

The developer believes other sound outputs would work fine, however the above configuration replicates behavior of a traditional CDROM drive best, as it runs directly through the soundcard.

## Custom USB PID / VID
To set a custom USB PID/VID add the following lines into the `[usbode]` section of config.txt
```
usbcdrom_vid=0x0e8d
usbcdrom_pid=0x1887
```
be sure to include the preceeding `0x` to instruct USBODE this is a hex number, not a decimal number.

## Folder Support
Folder support was added in version 2.19.0. The max path is 512 characters, although this has not been full tested yet. I believe the max filename size is still 256 characters as well. 

There is a toggle to enable flattened folders, which lists all of the available disc images on one screen. This might be helpful if you've forgotten where you put a disc image. Toggling this does not require a restart of USBODE. I have implemented this in lieu of search functionality.

## 2-Stage Sleep Mode
Some new functionality has been added in verion 2.20.0 where there is a 2 stage dimming mode for the Pirate Audio/ST7889 screen. The first stage is low-power mode, which will automatically set the screen to a brightness of 32 (so fairly dim), then the second phase is sleep mode, which turns off the display altogether.

## Disc Artwork
The disc art, if present, is shown:

* on the web interface,
* on the ST7889 screen after about 2 seconds from being on the homepage,
* on the ST7889 screen just before entering low-power mode.

This is not configurable yet, but please open an issue if this should get adjusted.

The picture must be in a very specific format, otherwise the artwork won't be displayed:

* 240x240 pixels
* Baseline JPEG image (i.e. not progressive)
    * Although progressive JPEG is supported by web browsers, it is not yet supported by USBODE and won't be displayed on the ST7889 screen.
* Same folder as the disc image
* Same basename as the disc image, but with `jpg` extension (e.g. the disc art for `mygame.iso` must be `mygame.jpg`) 

Existing JPEG images can be losslessly converted between baseline and progressive using `jpegtran`. The following command will convert all `*.jpg` files in the current directory to baseline, keeping a copy of the original:

```bash
for f in *.jpg ; do mv "${f}" "${f}.bak" && jpegtran -outfile "${f}" "${f}.bak" ; done
```

To convert to progressive (unsupported in USBODE), just add `-progressive`. To convert to baseline, just omit that flag.

To delete the original copies of the images: `rm *.jpg.bak`

## Classic MacOS 9.2.1 Mixed-Mode Disc Support
To use USBODE with MacOS9, USBODE must be in "Classic Mac" mode. This is set either in `config.txt` with `usbtargetos=apple` or by going into the Web Interface configuration and selecting "Classic Mac" mode, which will set the `config.txt` manually for you.

This mode enables a couple of quirks for MacOS9, and sets the emulation mode to a Sony Spressa CD-ROM drive, which uses the USBAuthoring extension, and allows for Digital Audio Extraction over USB, and the ability to mount mixed-mode discs over USB. 

To switch discs when USBODE is in Classic Mode, eject the disc from the OS first, then mount a new disc and macos9 should detect it.

Current requirements are as follows:
* OS 9.2.1
* iTunes 1.1
* USBAuthoring Extension 1.1.2 (1.1 doesn't work)

I tried initially to get this to work in OS 9.1, however CD Audio games weren't playing the music correctly.
Feel free to test different combinations, and please report back earlier MacOS version support for mixed-mode discs!

Current known-good working games:
Age of Empires (Requires Patch 1.3) -- sometimes CD Audio doesn't start, restart the game to fix this
MechWarrior 2

Current known-bad games: (CD Audio doesn't work correctly):
Quake 2

I have not been able to get Quake 2 CD Audio working on a physical USB CDROM drive either.

If experiencing issues with games not listed on this list, please try to update to the latest patch version.

I have been doing some deep research, it seems that many games use the AppleCD driver/API directly, and this might be a limiting factor for this implementation. If you have a SCSI to USB bridge adapter (particular one of interest to me is the Ratoc one) please reach out to me directly so maybe you can help me explore this option!

Currently the CDROM drive we are emulating in classic mac mode is not compatible with MacOS 10.4 (possibly other MacOS versions as well) so I am also evaluating on how that works.

The detection mechanism for many classic MacOS games assumes a single CDROM drive installed in the Mac. This causes an issue with USBODE, so I have created a patch which disables the internal CDROM drive (SCSI or IDE) and allows easy switching between USBODE as the default and re-enabling the existing physical drives, though it does require a reboot. This is the patch, named  [USBCDExtensionPatcher](https://github.com/danifunker/USBCDExtensionPatcher).


## Notes about version

- The Stable version of this project is available under the [Main branch](https://github.com/danifunker/usbode-circle/tree/main). This project also has a [pipeline](https://github.com/danifunker/usbode-circle/actions) set up to facilitate rapid deployment of new features. The pipeline builds are cutting edge and are not guaranteed to be stable.
- If you’re using USBODE 1.99 or before, you need to re-image your SDcard with the [Raspberry Pi Imager](https://www.raspberrypi.com/software/) application. That project and its instructions are located [here](https://github.com/danifunker/usbode/releases). Be aware USBODE 1.99 currently supports booting better than this project.

## Other Limitations / Known Bugs
- ITX-Llama is not able to boot from USBODE-circle at this time, it is currently being investigated but no ETA for resolution
- Some modern OSes have a hard time picking up USBODE-circle, this device is designed for retro computers and has been tested in almost all cases up to Windows 7, it is currently being investigated but no ETA for resolution
- Raspberry Pi 5 is not supported yet due to the dependency chain not supporting USB host mode on pi5s. This may change in the future
- Network Initialization can be a little bit slow, please give the device 10-15 seconds to initialize, this should be resolved in the future with a dependency chain update* This may be resolved but we are awaiting user feedback

## CD Audio Cable Creation to Soundcard
One of the developers purchased [3.5mm Female Plug to 3Pin Bare Wire Open End Cable](https://www.amazon.com/dp/B0BZWHVK4B).

And used an existing 4-pin CD Audio Cable similar to [Computer Internal 3/4 Pin Sound Blaster to CD-ROM DVD-ROM Audio Cable](https://www.amazon.com/Kentek-Computer-Internal-Blaster-DVD-ROM/dp/B07KVF1DY1).

Be sure the audio connector fits your sound card correctly

For an R-G-G-L CD Audio cable: 

1) Connect the Yellow cable from the TRS3  to the white cable on the CD Audio (L signal)

2) Connect the Red Cable from the TRS3 to the Red Cable on the CD Audio  (R signal)

3) Connect the Black Cable from the TRS3 to the Black Cable(s) of the CD Audio (These are the grounds). In my case the grounds were surrounding the White and Red cables from my CD audio cable.

It's also possible to use dupont headers to chain these audio cables together, which is how one of the developers has their device setup.

## Other notes

- Do not delete “image.iso” on the IMGSTORE partition. It is required as a fallback.
- The image "usb-audio-sampler" can be used to test your Line-In settings and USBODE's audio settings. It can be safely deleted if space is at a premium. To test, use Windows 98 CD Player and play track 2. Be aware this audio test has a section near the begining of the track where only audio should come from "L", and when audio should only come from "R". This is to help troubleshoot stereo related issues with custom built cables. The track starts in stereo until around 11 seconds, then goes to "L" only from 11-18.5 seconds, then goes to "R" only from 19 seconds until about 25 seconds, at which point the track stays at stereo for the rest of the time. 

## CD-ROM / DVD-ROM Command Debugging
To enable verbose CD-ROM/DVD-ROM command debugging, in the `config.txt` under the `[usbode]` section add a new line containing `debug_cdrom=1`. Setting this to 0 or removing the line will disable the feature. Only enable debugging if required, since it does impact performance.

## USBODE Trace Lab (experimental)
Trace Lab is a compact binary event tracer for diagnosing timing-sensitive USB/SCSI issues without the overhead of text logging. The easiest way to use it is the web UI: open `http://<usbode-ip>/trace`, press Start, reproduce the problem, press Stop, and download the capture — no configuration or reboot needed. "Start (Deep, stop on error)" arms an error trigger that stops the capture automatically shortly after a command fails, so the interesting events are guaranteed to be in the buffer.

Standard mode records SCSI commands, completions, sense data, and USB bus state changes (suspend, activate, negotiated speed); deep mode additionally records image/SD read and USB data transfer start/complete pairs so READ latency can be broken down by phase. To capture from boot instead, set `trace_mode=standard` or `trace_mode=deep` in `config.txt` under `[usbode]` (or on the Config page); `debug_cdrom=1` also enables standard tracing for compatibility, and `trace_trigger=error` arms the error trigger at boot. `trace_buffer_kb=<n>` sets the RAM buffer size (default 128 KB; use 1024 for long deep captures — recording stops, with a drop count, when the buffer fills). Captures can also be downloaded directly at `http://<usbode-ip>/usbode.utrace`, written to the SD boot partition via `http://<usbode-ip>/api/trace/save`, and controlled programmatically via `/api/trace`, `/api/trace/start?mode=deep&trigger=error`, and `/api/trace/stop`. Decode a capture on a PC with `tools/usbode-trace/usbode_trace.py decode usbode.utrace`, or get per-opcode latency statistics (and, for deep captures, the storage/USB/firmware phase breakdown) with `tools/usbode-trace/usbode_trace.py stats usbode.utrace`.

## Discord Server

For updates on this project please visit the discord server here: [https://discord.gg/8qfuuUPBts](https://discord.gg/8qfuuUPBts)

Feel free to contribute to the project.

## Donations

Support me on ko-fi!  
(https://ko-fi.com/danifunker)

Readme updated by danifunker, [Zarf](https://github.com/Zarf-42) and wayneknight_rider.
