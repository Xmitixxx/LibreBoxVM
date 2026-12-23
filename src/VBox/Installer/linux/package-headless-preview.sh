#!/bin/bash
# $Id$
# Assemble the unprivileged x86-64 preview after building the driverless targets.
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
src=out/linux.amd64/release/bin
name=virtualbox-xmitixxx-linux-amd64
dest=${1:?Pass an output directory}
if [[ ${2:-} == --gui ]]; then
    name=virtualbox-gui-linux-amd64
fi
mkdir -p "$dest"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
base=$work/$name
mkdir -p "$base/bin/components"
cp COPYING COPYING.CDDL COPYING.LIB LICENSE.txt doc/manual/Xmitixxx.md "$base/"
cp -r doc/manual/en_US/dita/licensing/vbox-base "$base/licenses"
cp "$src"/{VBoxManage,VBoxSVC,VBoxHeadless,VBoxEmulate.py,.autoreg} "$base/bin/"
cp "$src"/{VBoxDD,VBoxDD2,VBoxDDU,VBoxDxVk,VBoxRT,VBoxVMM,VBoxXPCOM,VBoxXPCOMIPCD,VBoxSharedClipboard,VBoxSharedFolders,VBoxGuestPropSvc,VBoxGuestControlSvc,VBoxHostChannel,VBoxDragAndDropSvc}.so "$base/bin/"
cp "$src"/Libreboot-amd64.rom "$src"/VBoxEFI-{amd64,x86}.fd "$base/bin/"
cp "$src"/components/{VBoxC.so,VBoxSVCM.so,VBoxXPCOMIPCC.so,VirtualBox_XPCOM.xpt,VBoxXPCOMBase.xpt} "$base/bin/components/"
if [[ ${2:-} == --gui ]]; then
    cp "$src"/{VirtualBox,VirtualBoxVM,UICommon.so,VBoxKeyboard.so,cpu-models.txt,gpu-models.txt} "$base/bin/"
    cp -r "$src/nls" "$base/bin/"
    strip --strip-debug "$base/bin"/{VirtualBox,VirtualBoxVM}
fi
strip --strip-debug "$base/bin"/{VBoxManage,VBoxHeadless,VBoxSVC,*.so,components/*.so}
cat > "$base/vbox" <<'LAUNCH'
#!/bin/sh
set -eu
bin=$(CDPATH= cd -- "$(dirname -- "$0")/bin" && pwd)
export PATH="$bin:$PATH"
export LD_LIBRARY_PATH="$bin${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export VBOX_APP_HOME="$bin"
export VBOX_USER_HOME="${XDG_CONFIG_HOME:-$HOME/.config}/VirtualBox-Xmitixxx-Preview"
export VBOX_IPC_SOCKETID="xmitixxx-preview-$(id -u)"
case "${1:-}" in
    gui) shift; exec "$bin/VirtualBox" "$@" ;;
    emulate) shift; exec "$bin/VBoxEmulate.py" "$@" ;;
    headless) shift; exec "$bin/VBoxHeadless" "$@" ;;
    *) exec "$bin/VBoxManage" "$@" ;;
esac
LAUNCH
chmod 755 "$base/vbox"
tar -C "$work" -czf "$dest/$name.tar.gz" "$name"
