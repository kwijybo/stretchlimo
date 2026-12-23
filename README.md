<h1 align="center"><img src="resources/logo.png" alt="logo" width="40"/> Stretch Limo - <i>Limo with additional features</i></h1>

<h2 style="text-align:center;">Ground Rules</h2>

- Remember the golden rule: you aren't my boss, you're not entitled to anything. Demands will be ignored. Polite requests will be entertained.
- Don't report any issues you encounter using this version to upstream ([SnazzyPanda](https://github.com/SnazzyPanda/limo) or [Limo](https://github.com/limo-app/limo), unless you have verified it affects those projects as well).
- You are free to open issues/pull-requests.
- I have zero interest or experience in C++. **All my changes are vibe coded.** If that's a problem for you, fork the original and do it yourself.
- I use the cathedral method of open source. Code changes will only be made available when a new version is released. This greatly helps me with debugging. Versions with showstopping bugs will not be made public (I'm currently well into the weeds of v2 internally, I'm expecting the first public release to be v2.3)
- I don't use Arch (btw). I don't intend to support installation via AUR.
- Your use of this software in conjunction with Nexus Mods services is subject to Nexus Mods' rules. This project doesn't knowingly breach their rules, and if a breach is brought to my attention, it'll be rectified promptly without argument or unnecessary discussion.

### Migrating from the io.github.limo_app.limo Flatpak

To copy your existing setup, you will want to copy the `Limo.conf` file from `~/.var/app/io.github.limo_app.limo/config/Limo.conf` to `~/.var/app/com.github.kwijybo.stretchlimo/config/Limo.conf`. Note: I said copy, not move. There are breaking changes in Stretch Limo, this is a one-way migration, you can't go back.

<hr>

General purpose mod manager primarily developed for Linux with support for the [NexusMods](https://www.nexusmods.com/) API and [LOOT](https://loot.github.io/).

<p align="center">
<img src="resources/showcase.png" alt="logo" width="800"/>
</p>

## Features

- Multiple target directories per application
- Automatic adaptation of mod file names to prevent issues with case mismatches
- Auto-Tagging system for filtering
- FOMOD support
- Sort load order according to conflicts
- Import installed games from Steam
- Simple backup system
- LOOT integration:
    - Manage installed plugins
    - Automatically sort the load order
    - Check for issues with installed plugins
- Nexus Mods API support:
    - Check for mod updates
    - View description, changelogs and available files
    - Download mods through Limo
	- **v2** *Premium users only*: Add mod links directly within the program to automagically download a mod and its dependencies (free users will receive an error message in accordance with Nexus Mods TOS but can still use nxm:// links)
- OpenMW support:
    - Manages plugin and archive (.bsa) files
    - Supports LOOT
- **v2** Basic dependency management
- **v2** Download queue (click the Log button in the bottom-right)
- **v2** Automatic resume for interrupted downloads
- **v2** Mod grouping
- **v2** Assisted 50/50 debugging

## How Stretch Limo works
There are two basic concepts you should know in order to understand how Stretch Limo works: The *Staging Directory* and *Deployers*.

### Staging Directory
Whenever you install a mod, Limo does not change any file of the game you wish to mod immediately. It instead stores all of the mod's files inside of the so called *Staging Directory*. This has the advantage of allowing you to quickly change which mods should be enabled or win conflicts, should there be any.

### Deployers
In order to actually change the game you are trying to mod, there needs to be a mechanism which takes mods from the *Staging Directory* and puts them into the game's directory. This is what *Deployers* do. Each *Deployer* manages however many mods you assign to it and then links them into its *Target Directory*, which is the game's directory.
If there are any conflicts between mods, the mod lower in the *Deployer's* load order will win. Should any files in the *Target Directory* need to be overwritten, a backup is automatically created and restored when the mod is no longer active.

***For a guide on how to use Limo, refer to the [wiki](https://github.com/limo-app/limo/wiki).***

## Installation

### Flatpak

The intended installation method is via Flatpak: Grab the latest file from the [releases page](https://github.com/kwijybo/stretchlimo/releases). Once downloaded, you can install the file by running:
```
flatpak install filename.flatpak
```

### Flathub

Not currently available. Perhaps someday.
~~<https://flathub.org/apps/io.github.limo_app.limo>~~


### Build from source

####  Install the dependencies

 - [Qt5](https://doc.qt.io/qt-5/index.html)
 - [JsonCpp](https://github.com/open-source-parsers/jsoncpp)
 - [libarchive](https://github.com/libarchive/libarchive)
 - [pugixml](https://github.com/zeux/pugixml)
 - [OpenSSL](https://github.com/openssl/openssl)
 - [cpr](https://github.com/libcpr/cpr)
 - [libloot](https://github.com/loot/libloot)
 - (Optional, for tests) [Catch2](https://github.com/catchorg/Catch2)
 - (Optional, for docs) [doxygen](https://github.com/doxygen/doxygen)

On Debian based systems most dependencies, with the exception of cpr and libloot, can be installed with the following command:

```
sudo apt install \
		build-essential \
		cmake \
		git \
		libpugixml-dev \
		libjsoncpp-dev \
		libarchive-dev \
		pkg-config \
		libssl-dev \
		qtbase5-dev \
		qtchooser \
		qt5-qmake \
		qtbase5-dev-tools \
		libqt5svg5-dev \
		libboost-all-dev \
		libtbb-dev \
		cargo \
		cbindgen \
		catch2 \
		doxygen
```

#### Clone this repository:Nexus Mods

```
git clone https://github.com/SnazzyPanda/limo.git
cd limo
```

#### Build libunrar:

```
git clone https://github.com/aawc/unrar.git
cd unrar
make lib
cd ..
```

#### Build Limo:

```
mkdir build
cmake -DCMAKE_BUILD_TYPE=Release -S . -B build
cmake --build build
```

#### (Optional) Run the tests:

```
cmake -DCMAKE_BUILD_TYPE=Release -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build
```

#### (Optional) Build the documentation:

```
doxygen src/lmm_Doxyfile
```

### Building a Flatpak Locally

To simplify the process, there is a `build-flatpak.sh` script to create a `.flatpak` file locally. To build the flatpak, you will need to have `flatpak` and `flatpak-builder` installed, as well as the following flatpak packages:

- `org.kde.Sdk/x86_64/5.15-25.08`
- `org.kde.Platform/x86_64/5.15-25.08`
- `org.freedesktop.Sdk.Extension.llvm20/x86_64/25.08`
- `org.freedesktop.Sdk.Extension.rust-stable/x86_64/25.08`

You can use this command to get them all:
```
flatpak install flathub org.kde.Sdk/x86_64/5.15-25.08 org.kde.Platform/x86_64/5.15-25.08 org.freedesktop.Sdk.Extension.llvm20/x86_64/25.08 org.freedesktop.Sdk.Extension.rust-stable/x86_64/25.08
```

When successfully built, there should be a `.flatpak` under the `build/` directory, currently configured to be `build/com.github.snazzypanda.limo.flatpak`.

## Usage Notes

### Flatpak version of Limo

From version 1.0.7 onwards, Limo supports specialized deployer and auto tag imports for Steam games. Currently it only supports Bethesda Games on Steam such as Skyrim, Skyrim SE, and Skyrim VR. ***Flatpak users who want to mod these games using Limo are automatically configured, but it is still recommended to read Limo's [Wiki](https://github.com/limo-app/limo/wiki) even if you are modding these games or not.***

#### To add tools and run the executable directly to Limo, use:

```
--directory="/tool/directory/" protontricks-launch --appid [steamappid i.e., 489830 for Skyrim SE] tool.exe
```

#### Here's a quick glance of what deployer you should create and where it should point to.

| Name    |     Deployer Type      |                                                       Target Directory                                            | Deployment Method |
| ------- | ---------------------- | ----------------------------------------------------------------------------------------------------------------- | ----------------- |
| Bin     | Case Matching Deployer | ~/.local/share/Steam/steamapps/common/Skyrim Special Edition                                                      | Anything          |
| Data    | Case Matching Deployer | ~/.local/share/Steam/steamapps/common/Skyrim Special Edition/Data                                                 | Anything          |
| Plugins | Loot Deployer          | ~/.local/share/Steam/steamapps/compatdata/489830/pfx/drive_c/users/steamuser/AppData/Local/Skyrim Special Edition | Anything          |

For GOG users of these games, just find the game's folder. It should be almost similar, except the prefix folder.

## Contributing configurations

From version 1.0.7 onwards, Limo supports specialized deployer and auto tag imports for Steam games. Each configuration is stored in a file named *<STEAM_APP_ID>.json* in the *steam_app_configs* directory of this repository. If you are using Limo to mod a Steam game for which for no configuration file exists or if you want to improve an existing configuration, please consider open a Pull Request.

You can export your existing configuration by clicking on the *Export* button in the *App* tab. This will generate the file *exported_config.json*
in the app's staging directory. Before creating a Pull Request, rename this file to *<STEAM_APP_ID>.json*, e.g. *489830.json* for Skyrim SE, and move it to the *steam_app_configs* directory.

**Note**: Deploy modes in this file will default to *hard link*, even if you are using sym links. When your configuration is imported by others, symlinks will automatically used instead if hard links do not work.

## Major new features
**Mod grouping**
Currently split mods and mod patches are treated as completely separate from each other. This makes it hard to see which mods belong together and also makes it harder to uninstall them all at once. Grouping them together in a tree view under the base mod will resolve this.

**50/50 debugging assistance**
Sometimes a combination of mods breaks the game through no fault of the user's. They might interact in some unpredictable way or something. The usual debugging process is to disable half the mods, try it again, then disable another half, try it again, and so on and so on until eventually the game works with just one or two mods left disabled. Stretch Limo will assist with the process, keeping track of which mods are known good and which ones are suspect.

## Planned new features
**Installation rules**
Adds user defined rules that can be toggled during mod installation. These rules allow moving or deleting files/ directories that match a certain pattern. This is intended to remove unnecessary files like screenshots and to resolve issues where parts of a mod would have to be moved manually, like *Nemesis* files when using *Pandora* in the case of Skyrim.

**Config file detection**
Many mods and games allow tweaking some settings via config files (often ending in *.ini*). This feature will add a new tab that lists all such files and offers a button to open them in the default editor. Rules for detecting these files will be set by users, like those for auto tags.

**NexusMods collections**
Adds support for installing collections from NexusMods. This will fetch the collection's mod list through the NexusMods API and automatically install all required mods in the correct order. Optional mods will be selectable, so only the ones you actually want are installed. Automatic downloads will only be possible for users with a premium account, since attempting to download automatically otherwise would violate the NexusMods terms of service.

For users without a premium account, a semi-automated workflow will be used instead: going down the list of mods one by one, the user's default browser will be opened at the correct download page (with the mod manager parameter set to 1). Limo then waits for the user to click through and initiate the download, and continues from there once that mod is downloaded and installed, moving on to the next mod and repeating the process. There will also be a way to stop the installation and remember the progress so far, so it can be resumed later.

## Deployers for other games
If a game requires more specialized actions, like the current *LOOT Deployer* for Skyrim, in order to be modded, a deployer can be added if there is demand for it.

## AI disclosure (again)
As I said at the top, Stretch Limo is made possible by AI. If that's a problem for you, fork the original and do it yourself.
