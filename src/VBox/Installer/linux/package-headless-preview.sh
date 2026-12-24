#!/bin/bash
# $Id$
# Assemble the unprivileged x86-64 preview after building the driverless targets.
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
src=out/linux.amd64/release/bin
name=libreboxvm-cli-linux-amd64
dest=${1:?Pass an output directory}
if [[ ${2:-} == --gui ]]; then
    name=libreboxvm-linux-amd64
    # Without VBOX_WITH_QTGUI, VBoxSVC rejects every start that opens a window.
    if ! grep -aq 'GUI/Qt/separate' "$src/VBoxSVC"; then
        echo "$src/VBoxSVC cannot open VM windows. Rebuild it with VBOX_WITH_QTGUI=1." >&2
        exit 1
    fi
fi
mkdir -p "$dest"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
base=$work/$name
mkdir -p "$base/bin/components"
cp COPYING COPYING.CDDL COPYING.LIB LICENSE.txt THIRD_PARTY_LICENSES.txt doc/manual/Xmitixxx.md "$base/"
cp -r doc/manual/en_US/dita/licensing/vbox-base "$base/licenses"
cp "$src"/{VBoxManage,VBoxSVC,VBoxHeadless,VBoxEmulate.py,.autoreg} "$base/bin/"
cp "$src"/{VBoxDD,VBoxDD2,VBoxDDU,VBoxDxVk,VBoxRT,VBoxVMM,VBoxXPCOM,VBoxXPCOMIPCD,VBoxSharedClipboard,VBoxSharedFolders,VBoxGuestPropSvc,VBoxGuestControlSvc,VBoxHostChannel,VBoxDragAndDropSvc}.so "$base/bin/"
cp "$src"/Libreboot-amd64.rom "$src"/VBoxEFI-{amd64,x86}.fd "$base/bin/"
# Used by "VBoxManage unattended" and, by default, by the New VM wizard.
cp -r "$src/UnattendedTemplates" "$base/bin/"
cp "$src"/components/{VBoxC.so,VBoxSVCM.so,VBoxXPCOMIPCC.so,VirtualBox_XPCOM.xpt,VBoxXPCOMBase.xpt} "$base/bin/components/"
if [[ ${2:-} == --gui ]]; then
    cp "$src"/{VirtualBox,VirtualBoxVM,UICommon.so,VBoxKeyboard.so,cpu-models.txt,gpu-models.txt} "$base/bin/"
    cp -r "$src/nls" "$base/bin/"
    strip --strip-debug "$base/bin"/{VirtualBox,VirtualBoxVM}
fi
strip --strip-debug "$base/bin"/{VBoxManage,VBoxHeadless,VBoxSVC,*.so,components/*.so}
cat > "$base/libreboxvm" <<'LAUNCH'
#!/bin/sh
set -eu
bin=$(dirname -- "$(readlink -f -- "$0")")/bin
config=${XDG_CONFIG_HOME:-$HOME/.config}
home=$config/LibreBoxVM
# Keep using the VMs registered by the releases before alpha.15.
if [ ! -e "$home" ] && [ -d "$config/VirtualBox-Xmitixxx-Preview" ]; then
    home=$config/VirtualBox-Xmitixxx-Preview
fi
export PATH="$bin:$PATH"
export LD_LIBRARY_PATH="$bin${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export VBOX_APP_HOME="$bin"
export VBOX_USER_HOME="$home"
export VBOX_IPC_SOCKETID="libreboxvm-$(id -u)"
case "${1:-gui}" in
    gui) [ $# -eq 0 ] || shift; exec "$bin/VirtualBox" "$@" ;;
    emulate) shift; exec "$bin/VBoxEmulate.py" "$@" ;;
    headless) shift; exec "$bin/VBoxHeadless" "$@" ;;
    *) exec "$bin/VBoxManage" "$@" ;;
esac
LAUNCH
chmod 755 "$base/libreboxvm"
if [[ ${2:-} == --gui ]]; then
    cp src/VBox/Artwork/LibreBoxVM/libreboxvm.svg "$base/"
    cat > "$base/install.sh" <<'INSTALL'
#!/bin/sh
# Adds the libreboxvm command and a menu entry for the current user.
# The files stay in this folder. Pass --remove to undo.
set -eu
here=$(dirname -- "$(readlink -f -- "$0")")
command=$HOME/.local/bin/libreboxvm
data=${XDG_DATA_HOME:-$HOME/.local/share}
entry=$data/applications/libreboxvm.desktop
icon=$data/icons/hicolor/scalable/apps/libreboxvm.svg
if [ "${1:-}" = --remove ]; then
    [ ! -L "$command" ] || rm -- "$command"
    rm -f -- "$entry" "$icon"
    echo "Removed. Your virtual machines were not changed."
    exit 0
fi
if [ -e "$command" ] && [ ! -L "$command" ]; then
    echo "$command exists and is not a link. Move it first." >&2
    exit 1
fi
mkdir -p "$(dirname -- "$command")" "$(dirname -- "$entry")" "$(dirname -- "$icon")"
ln -sfn "$here/libreboxvm" "$command"
cp "$here/libreboxvm.svg" "$icon"
cat > "$entry" <<ENTRY
[Desktop Entry]
Type=Application
Name=LibreBoxVM
GenericName=Virtualization Software
Comment=Run several virtual systems on a single host computer
Exec=$command
TryExec=$command
Icon=libreboxvm
StartupWMClass=VirtualBox Manager
Categories=Emulator;System;
Keywords=virtualization;vm;
ENTRY
echo "Installed. Run libreboxvm or open LibreBoxVM from the menu."
case ":$PATH:" in *":$HOME/.local/bin:"*) ;; *) echo "Add $HOME/.local/bin to your PATH to use the command." ;; esac
INSTALL
    chmod 755 "$base/install.sh"
fi
tar -C "$work" -czf "$dest/$name.tar.gz" "$name"
