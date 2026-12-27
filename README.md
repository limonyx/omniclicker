# omniclicker

A native Linux autoclicker with support for X11 and modern Wayland desktops.

omniclicker aims to provide a simple, clean, and intuitive autoclicking experience while supporting desktop environments where many other autoclickers don't work.

![OmniClicker main window](data/app_screenshot.png)

## Why omniclicker?

Many Linux autoclickers only support X11 or require manual setup for specific Wayland compositors.

omniclicker is designed to work out of the box. It automatically uses the most appropriate backend for your desktop environment, providing native support for X11, KDE Plasma, GNOME, Sway, and Hyprland through desktop-specific integrations where available.

The goal is simple: install it, choose your settings, and start clicking.
## Features

* Native Linux application written in C++
* Supports X11
* Supports Wayland:
    * KDE Plasma
    * GNOME
    * Hyprland
    * Niri
    * Sway
* Configurable click interval and randomization(optional)
* Left, right and scroll wheel mouse click support + custom keys 
* Global shortcut/hotkey support
* Run in background support
* Multiple clicking profiles
* Optional overlay when clicking
* Hold click/key option
* Clean and simple Qt6 interface
* No Electron or web technologies

## Installation

### Install from AUR for Arch linux

yay -S omniclicker

#### or 

paru -S omniclicker

### Build from source

#### Dependencies

You need:

* CMake
* A C++17 compiler
* Qt 6
* X11 libraries
* libXtst
* layer-shell-qt
* uinput Linux module

On **Debian / Ubuntu** based distributions:

```bash
sudo apt install cmake build-essential qt6-base-dev libx11-dev libxtst-dev
```

On **Arch**:

```bash
sudo pacman -S cmake gcc qt6-base libx11 libxtst layer-shell-qt
```

Optional KDE Plasma support:

```bash
sudo pacman -S kglobalaccel
```

On **Fedora**:

```bash
sudo dnf install cmake gcc-c++ qt6-qtbase-devel libX11-devel libXtst-devel layer-shell-qt
```

On **openSUSE**:

```bash
sudo zypper install cmake gcc-c++ libqt6-qtbase-devel libX11-devel libXtst-devel layer-shell-qt
```

### Build

Clone the repository:

```bash
git clone https://github.com/limonyx/omniclicker.git
cd omniclicker
```

Ensure that you have uinput module built for your Linux kernel
(If you don't know what that means, it is likely you do not have to check if uinput is enabled)

Configure and build:

```bash
cmake -B build -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
```

### Install

```bash
cmake --install build
```

## Contributing

Contributions, bug reports, and suggestions are welcome.

If omniclicker doesn't work correctly on your desktop environment, please open an issue and include:

* Your desktop environment/compositor
* Your session type (X11 or Wayland)
* Any error messages

## License

omniclicker is licensed under the GNU General Public License v3.0 or later.
