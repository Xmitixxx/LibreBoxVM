# LibreBoxVM

LibreBoxVM is an independent, open-source fork of VirtualBox Open Source Edition, maintained by Xmitixxx. LibreBoxVM has no affiliation with Oracle. Its builds are maintained and supported by the fork. [Upstream VirtualBox source](https://github.com/VirtualBox/virtualbox)

[Linux x86-64 previews](https://github.com/Xmitixxx/LibreBoxVM/releases) · [Configuration and build guide](doc/manual/Xmitixxx.md)

## What LibreBoxVM adds

Open **Settings** for a powered-off virtual machine and select **Expert** mode.

| Location | Added options |
| --- | --- |
| **System → Processor** | Standard and Advanced x86 CPU profiles, custom CPU names, and Automatic, Dynamic, and Original vendor ID modes. The lightweight profile sets the CPU count, RAM, VRAM, and 3D settings. |
| **System → Motherboard** | UEFI variant selection and custom BIOS or EFI ROM files. |
| **Display → Screen** | GPU profiles, a customizable SMBIOS GPU label, and QEMU graphics options. |
| **Storage** | VM disk, external image, and ISO selection for QEMU sessions, with VirtIO storage support. |

CPU profiles customize the name shown to the guest. Use **Original** vendor ID mode to keep a custom CPU name and restore the original vendor ID if an advanced profile prevents the guest from booting. GPU profiles set the SMBIOS label reported to the guest.

Use **QEMU session** to preview the command and start a separate session. Options include x86, Arm, and RISC-V emulation, an interactive serial console, and VirtIO devices. QEMU settings and disk writes are temporary by default.

The added menus, tooltips, and warnings follow the language selected under **File → Preferences → Language**. They are available in 39 languages, including English.

## Try the preview

1. Download `virtualbox-gui-linux-amd64.tar.gz` from the [GitHub releases page](https://github.com/Xmitixxx/LibreBoxVM/releases).
2. Extract the archive and run `./vbox gui` from the extracted directory.

The package requires Qt 6.12, including Qt Help and Qt State Machine. Native VM execution requires access to KVM. Optional QEMU sessions require Python 3 and the appropriate `qemu-system-*` executables.

The preview targets Linux x86-64 hosts. 3D acceleration, physical PCI passthrough, and execution on Windows and macOS hosts still need validation. The archive excludes Guest Additions and kernel drivers. Existing archive and executable names use VirtualBox and VBox.

## Documentation and contributions

- For commands, advanced settings, and preview build instructions, see the [LibreBoxVM guide](doc/manual/Xmitixxx.md).
- For inherited features, see the [VirtualBox User Guide](https://docs.oracle.com/en/virtualization/virtualbox/index.html) and the [upstream build instructions](https://www.virtualbox.org/wiki/Build_instructions).
- Propose changes through [LibreBoxVM pull requests](https://github.com/Xmitixxx/LibreBoxVM/pulls).

## License

The VirtualBox code is distributed under the [GNU GPL v3](COPYING). The project retains the original copyright notices, including Oracle's. Third-party components are covered by their [respective licenses](THIRD_PARTY_LICENSES.txt).
