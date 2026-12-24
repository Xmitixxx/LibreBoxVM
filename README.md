# LibreBoxVM

LibreBoxVM is an independent, open-source fork of VirtualBox Open Source Edition, maintained by Xmitixxx. LibreBoxVM has no affiliation with Oracle. Its builds are maintained and supported by the fork. [Upstream VirtualBox source](https://github.com/VirtualBox/virtualbox)

[Website](https://xmitixxx.github.io/LibreBoxVM/) · [Windows and Linux x86-64 previews](https://github.com/Xmitixxx/LibreBoxVM/releases) · [Configuration and build guide](doc/manual/Xmitixxx.md)

## What LibreBoxVM adds

Open **Settings** for a powered-off virtual machine and select **Expert** mode.

| Location | Added options |
| --- | --- |
| **System → Processor** | Standard and Advanced x86 CPU profiles, custom CPU names, and Automatic, Dynamic, and Original vendor ID modes. The lightweight profile sets the CPU count, RAM, VRAM, and 3D settings. |
| **System → Motherboard** | [Libreboot](doc/manual/Xmitixxx.md#libreboot), the built-in BIOS, UEFI variants and custom ROM files. |
| **Display → Screen** | GPU profiles, a customizable SMBIOS GPU label, and QEMU graphics options. |
| **Storage** | VM disk, external image, and ISO selection for QEMU sessions, with VirtIO storage support. |

CPU profiles customize the name shown to the guest. Use **Original** vendor ID mode to keep a custom CPU name and restore the original vendor ID if an advanced profile prevents the guest from booting. GPU profiles set the SMBIOS label reported to the guest.

Use **QEMU session** to preview the command and start a separate session. Options include x86, Arm, and RISC-V emulation, an interactive serial console, and VirtIO devices. QEMU settings and disk writes are temporary by default.

The added menus, tooltips, and warnings follow the language selected under **File → Preferences → Language**. They are available in 39 languages, including English.

### Windows guest compatibility

Select the correct Windows version in the VM settings before starting the VM. LibreBoxVM uses the configured guest family, so mounting a Windows ISO on a VM configured for Linux does not activate these safeguards.

- On x86 and x64 Windows guests, the **Dynamic** mode retains the original CPUID vendor for advanced profiles and cross-vendor Intel/AMD profiles. The selected processor name and saved mode are preserved. **Automatic** and **Original** also keep the original vendor. CPU family, model, instructions and caches stay unchanged. Explicit low-level CPUID overrides take precedence.
- With a CPU or GPU label and the VMSVGA controller, Windows starts with 3D acceleration disabled for that session. VBoxSVGA keeps its configured acceleration setting. The GPU label does not change PCI IDs or install a driver.
- On Linux hosts using the KVM backend, Hyper-V paravirtualization is unavailable. When a Windows guest requests Hyper-V (including through Default), LibreBoxVM falls back to None to avoid Windows timing calibration failures seen with Minimal. This applies with or without a hardware label. Explicit Minimal and KVM settings are unchanged.
- Before upgrading, shut down Windows fully. If a VM is saved, resume it with the previous build and shut it down first. Saved states using the old paravirtualization provider may fail to resume.
- These safeguards apply at cold boot from the GUI or VBoxManage. They preserve saved settings, CPU count, memory and disk contents. They cannot repair a damaged Windows installation.

## Try the preview

### Windows x64

1. Enable hardware virtualization in the host firmware and uninstall any other VirtualBox installation. The two programs cannot be installed side by side.
2. Download and run `LibreBoxVM-Setup-x64.exe` from [GitHub Releases](https://github.com/Xmitixxx/LibreBoxVM/releases). The preview is unsigned, so Windows may show a warning. If **Smart App Control** is on, Windows 11 blocks it.
3. Leave **Turn on Windows Hypervisor Platform** selected if setup offers it, and restart Windows when asked.
4. Open **LibreBoxVM** from the Start menu, or press Windows+R and type `libreboxvm`.

To upgrade, shut down your VMs, close the manager and run the new setup. Uninstall LibreBoxVM from the Windows settings. Your VMs are kept in both cases.

This unsigned preview uses Windows Hypervisor Platform. Use NAT for networking. The package excludes USB filter and bridged networking drivers. For a new Windows 7 x64 VM, select **Windows 7 (64-bit)** and use the legacy BIOS, because Windows 7 can freeze at startup under UEFI. Keep the existing firmware type on installed systems that depend on it.

### Linux x86-64

1. Download `libreboxvm-linux-amd64.tar.gz` from the [GitHub releases page](https://github.com/Xmitixxx/LibreBoxVM/releases).
2. Extract the archive to a permanent folder and run `./install.sh` from it. This adds the `libreboxvm` command and a menu entry for your user. You can also run `./libreboxvm` without installing.

The package includes Qt and needs glibc 2.34 or later. It was tested on Debian 12 and 13, Ubuntu 22.04 and 24.04, Fedora 44 and Arch Linux. Native VM execution requires access to KVM. Optional QEMU sessions require Python 3 and the appropriate `qemu-system-*` executables.

Both previews exclude the Guest Additions ISO and host kernel drivers. 3D acceleration, physical PCI passthrough and macOS host support still need validation. Command-line tools and libraries keep their VBox names for compatibility.

## Documentation and contributions

- For commands, advanced settings, and preview build instructions, see the [LibreBoxVM guide](doc/manual/Xmitixxx.md).
- For inherited features, see the [VirtualBox User Guide](https://docs.oracle.com/en/virtualization/virtualbox/index.html) and the [upstream build instructions](https://www.virtualbox.org/wiki/Build_instructions).
- Propose changes through [LibreBoxVM pull requests](https://github.com/Xmitixxx/LibreBoxVM/pulls).

## License

The VirtualBox code is distributed under the [GNU GPL v3](COPYING). The project retains the original copyright notices, including Oracle's. Third-party components are covered by their [respective licenses](THIRD_PARTY_LICENSES.txt).
