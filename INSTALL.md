# Installation

Linux only. The game runs through Steam Play (Proton).

## 1. Install the game

Install **ROB RUN** from Steam.

## 2. Enable Proton

In Steam: **Library** -> right-click **ROB RUN** -> **Properties** -> **Compatibility**.

- Check **Force the use of a specific Steam Play compatibility tool**.
- Select the latest Proton version. Tested with **Proton 10.0-4**.

## 3. Run the game once

Launch the game and wait until it reaches the main menu (or finishes its first
launch setup), then close it completely.

This makes the game create/verify the files we need and creates the Proton
prefix. The shim needs the MinGW-w64 cross compiler; if it is missing, the
installer prints the command for your distro.

## 4. Install the shim

From the repository root:

```sh
./install
```

The installer:

- checks for `x86_64-w64-mingw32-g++`/`-gcc` and says how to install them;
- builds `shim/bin/EOSSDK-Win64-Shipping.dll` with `./build.sh`;
- runs the host suite when a host C++ compiler is present (`--no-tests` skips it);
- finds Steam's roots and every library in `libraryfolders.vdf`, picks the
  ROB RUN plugin folder, and reads its appid, Proton build and prefix;
- refuses to touch the folder while the game is running;
- backs up the game's original DLL once as `EOSSDK-Win64-Shipping.dll.original`,
  then copies the shim and, when absent, a default `eosshim-ac.txt` (`off`);
- verifies the installed copy and that the anti-cheat badge is compiled in.

The badge sits in the **top-right corner** of the work area: grey `NO SESSION`,
amber `WAITING`/`UNPROTECTED`/`NO CHALLENGE`, red `DETECTED` (the host's kick
countdown). Silence is not proof of safety: a host can 403 without ever
challenging. It is always on top; run the game **borderless or windowed**,
because a topmost window cannot cover exclusive fullscreen.

If the game lives outside the detected libraries:

```sh
./install --game-dir "$HOME/.local/share/Steam/steamapps/common/Rob Run/ROB RUN_Data/Plugins/x86_64"
```

Other flags: `--print` (discover and report only), `--build-only`,
`--no-build`, `--yes`, `--steam-root DIR`, `--uninstall`. See `./install --help`.

If the game is updated, Steam restores its own DLL; run `./install` again. Your
`eosshim-ac.txt` choice is kept.

### Manual install

Back up the original:

```sh
cd "$HOME/.local/share/Steam/steamapps/common/Rob Run/ROB RUN_Data/Plugins/x86_64"
mv EOSSDK-Win64-Shipping.dll EOSSDK-Win64-Shipping.dll.original
```

Build and copy:

```sh
./build.sh
cp shim/bin/EOSSDK-Win64-Shipping.dll \
   "$HOME/.local/share/Steam/steamapps/common/Rob Run/ROB RUN_Data/Plugins/x86_64/"
```

## Uninstall

Automated:

```sh
./install --uninstall
```

Manual: delete the installed DLL and restore the backup:

```sh
cd "$HOME/.local/share/Steam/steamapps/common/Rob Run/ROB RUN_Data/Plugins/x86_64"
rm EOSSDK-Win64-Shipping.dll
mv EOSSDK-Win64-Shipping.dll.original EOSSDK-Win64-Shipping.dll
```

Alternatively, delete the folder's DLL and use Steam's **Verify integrity of
game files**.
