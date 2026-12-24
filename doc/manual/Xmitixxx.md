# LibreBoxVM Linux x86-64 preview guide

This preview is based on VirtualBox OSE 7.2.97 and includes the Qt Manager, VBoxManage, VBoxHeadless, and the QEMU launcher. Run it from a regular user account with test VMs. Alpha.1 was command-line only. The archives exclude Guest Additions and kernel drivers.

## Interface language

In the Manager, go to **File → Preferences → Language**. The CPU, GPU, BIOS, EFI, storage, and QEMU options follow the interface language, including in an open Settings window. Model names, technical identifiers, commands, and output from external tools appear in their original form.

## CPU and GPU profiles

Select a powered-off VM and open **Settings** in **Expert** mode. In **System → Processor** or **Display → Screen**, choose a profile or type a name. Save with **OK**. Clear the name field to restore the default.

On x86, **CPU profiles** groups Intel and AMD x86 profiles under **Standard**. The **Advanced** category includes less common vendors and models such as IBM Espresso (Nintendo Wii U), Arm, and Itanium. Profiles change how the CPU is identified while keeping the VM's architecture and available instructions.

- **Automatic** follows the vendor of standard profiles and keeps the base vendor for an existing advanced profile. Choosing an advanced profile in Automatic mode proposes switching to Dynamic mode and prompts for confirmation when saving.
- **Dynamic** applies the vendor associated with the selected profile. Non-x86 CPU profiles use synthetic vendor identifiers. Some guests may fail to boot with these identifiers. Debian 13 Live encountered a kernel panic with the Wii U profile and the IBM vendor identifier.
- **Original** keeps the base vendor and applies the selected name. If the guest fails to boot, power off the VM, choose this mode, save, and restart the VM.

Windows guests retain the original vendor for advanced profiles and cross-vendor Intel/AMD profiles, including in Dynamic mode. Unknown names retain the base vendor behavior. Manually configured CPUID vendor leaves take precedence. CPU names are limited to 48 ASCII characters. Each VM stores its own vendor mode.

The GPU name is an SMBIOS Type 41 label on x86 VMs running with BIOS or EFI. Guest drivers use the controller's existing PCI IDs and may display the virtual GPU model. On Linux, run `sudo dmidecode -t 41` or read the PCI device's `label` file when available. To convert a legacy GPU ID that the catalog recognizes into a name, reopen Settings and save.

In **System → Processor → QEMU**, **QEMU models** queries the installed emulator for the selected architecture. Changing the architecture clears the selected QEMU CPU model.

- The adapted CPU names in `cpu-models.txt` come from [TechAPI](https://github.com/GetTechAPI/TechAPI) under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- The selection of graphics devices in `gpu-models.txt` comes from version 2026.10.01 of the [PCI ID Project](https://pci-ids.ucw.cz/) under GPL-2.0-or-later. Both catalogs cover a selection of devices.

## Libreboot

On Linux, the new VM wizard selects Libreboot 25.06 for manual x86-64 Linux installations with legacy BIOS, PIIX3, I/O APIC, one virtual CPU, at least 2 GiB of RAM and no reused disk. The ROM must be installed beside the manager. Existing VMs, Windows guests, UEFI and unattended installations keep their previous defaults.

With the VM powered off, open **Settings → System → Motherboard** in Expert mode. Disable UEFI, select the PIIX3 chipset, enable I/O APIC, and check **Libreboot**. To return to the built-in BIOS, uncheck **Libreboot** and clear the BIOS ROM path. Keep UEFI enabled for disks that require it.

SeaBIOS boots local media first. Press **Esc** at the Libreboot prompt to select the DVD, GRUB, Memtest or U-Boot. Select the DVD directly if GRUB cannot find the ISO. Libreboot supplies its own ACPI and SMBIOS tables, so custom GPU labels may be absent. The session uses VMSVGA for the framebuffer without changing the saved graphics controller.

**Experimental support.** Libreboot supports up to four virtual CPUs. The bundled ROM is built with that limit, and a guest with more vCPUs only sees one. LibreBoxVM shows a warning in that case. On Linux/KVM, Libreboot uses the KVM APIC, like the built-in BIOS. If the host kernel does not provide it, the userspace APIC is used instead, and SMP guests then use native timers. With Windows guest types, or if a disc is inserted when the VM starts, LibreBoxVM loads its VGA option ROM into a private copy of the bundled Libreboot 25.06 image. SeaBIOS remains active and the file on disk stays unchanged. This allows Windows, installers and live systems to switch video modes, but makes the GRUB menu of Libreboot unreadable. To use that menu with a Linux guest, start the VM without a disc. The same private copy adds the missing ACPI power-off state, so guests can shut down. On Windows with WHPX, Windows 7 SP1 x64 was fully installed with two virtual CPUs. The 32-bit edition remains unverified. If the bundled image has been replaced, restore the original image or select the built-in BIOS. For other Windows guests using the Libreboot VMSVGA controller, 3D acceleration is disabled for the session. On Linux/KVM, Tiny10 x64 was installed entirely under Libreboot with four virtual CPUs, up to the first-run setup. Shutdown and saved states were tested with Tiny10 and Debian 13. Windows 11 requires UEFI, TPM 2.0 and Secure Boot, so use the built-in UEFI for it.

On the tested Linux host, the Tiny10 installer stalled while reading an IDE optical drive. Moving the same ISO to a SATA optical drive let file extraction complete. Use SATA for the installation media when troubleshooting this symptom.

### Firmware provenance

The PC BIOS, VGA, ACPI and fw_cfg changes adapt the [HyperBox firmware port](https://github.com/cpuY-team/HyperBox/blob/aea066919a20ff410baccada6bf2d3daa5b52057/docs/FIRMWARE.md). The 12 MiB [source ROM](https://github.com/cpuY-team/HyperBox/blob/aea066919a20ff410baccada6bf2d3daa5b52057/src/VBox/Devices/EFI/FirmwareBin/HyperBox-Libreboot-amd64.rom) is Libreboot 25.06 for QEMU i440fx. See [Libreboot releases and source archives](https://libreboot.org/download.html) for the upstream project and component licenses.

The only ROM change is the CBFS `bootorder` payload at offset `0x15ece4`. Replace the 15 bytes `/rom@img/grub2\n` with 15 LF bytes to remove the forced GRUB priority and preserve the CBFS layout. GRUB remains available from the menu.

| ROM | SHA-256 |
| --- | --- |
| HyperBox original | `c4bee8e970e8979fe21bfe8e5c90ecd2f68fb2da91fe7be80edda314424de3bc` |
| LibreBoxVM | `ddfb79cde961ac34ea62d4d2f5f487a0f5e55ee7e7b43d53be5c41225d050863` |

## Linux graphical interface

Extract `libreboxvm-linux-amd64.tar.gz` and run `./libreboxvm` inside the extracted directory. Run `./install.sh` to add the `libreboxvm` command and a menu entry for your user, and `./install.sh --remove` to undo it. The archive includes Qt 6.8 in `bin/qt` and needs glibc 2.34 or later. To inspect missing libraries, run `LD_LIBRARY_PATH="$PWD/bin" ldd bin/UICommon.so`. For QEMU sessions, install Python 3 and put the desired `qemu-system-*` executables on your PATH.

In **Settings**, **OK** saves the permanent settings together and **Cancel** discards your edits.

- **System → Motherboard** has the UEFI toggle, UEFI variant, and BIOS and EFI ROM paths. Clear a path to restore built-in firmware.
- **System → Processor** has the CPU profiles, vendor ID, and lightweight profile. The lightweight profile also adjusts RAM, VRAM, and 3D acceleration.
- **Display → Screen** has the GPU name and profiles.
- **Serial Ports** lets you configure COM1 with a host channel.

Save permanent settings and reopen **Settings** before configuring QEMU. Expand the **QEMU** sections to configure the session. These settings last until you close the Settings window.

- **System → Motherboard** has architecture, board, firmware, kernel, and PCI passthrough with KVM on Linux.
- **System → Processor** has the CPU model, acceleration, lightweight profile, and CPU affinity on Linux.
- **Display → Screen** lets you select the QEMU GPU or run without a graphical window.
- **Storage → QEMU** lets you select an external disk image or a temporary copy of a VM disk, an image format, and an ISO. Allow enough space for a full copy of the virtual disk.
- **QEMU session** opens the networking and serial console controls. **Check command** displays arguments without starting QEMU or exporting the disk. Use it to inspect arguments. Emulator availability and hardware compatibility need separate checks. **Start QEMU** launches the temporary session. In the GUI, disk writes are temporary. Shut the guest down normally when possible.

## Getting started

Extract the archive into a private directory. The launcher uses a separate VM registry under `$XDG_CONFIG_HOME/LibreBoxVM` or `~/.config/LibreBoxVM`. If only the `VirtualBox-Xmitixxx-Preview` directory of an earlier release exists, the launcher keeps using it. Native execution requires access to KVM. The package was built on EndeavourOS with GCC 16. Older distributions may require a local build.

```sh
./libreboxvm --version
./libreboxvm createvm --name TestVM --ostype Other_64 --basefolder "$PWD/machines" --register
./libreboxvm modifyvm TestVM --lean --memory 1024 --nic1 none
./libreboxvm showvminfo TestVM
./libreboxvm emulate --help
```

A new empty VM needs a disk or boot medium. For native execution, run `./libreboxvm headless --startvm TestVM --vrde off`. Native disk writes persist.

## Native VM settings

Apply these options with `./libreboxvm modifyvm TestVM` while the VM is powered off.

| Option | Effect |
| --- | --- |
| `--firmware bios --bios-rom libreboot` | Select bundled Libreboot. Use `--bios-rom default` to restore the built-in BIOS. |
| `--firmware bios --bios-rom /path/bios.bin` | Select a custom x86 system BIOS. |
| `--firmware efi64 --efi-rom /path/efi.fd` | Select EFI firmware compatible with VirtualBox and the guest architecture. |
| `--x86-vendor-mode auto` | Select the x86 vendor mode. Values are `auto`, `dynamic`, and `original`. |
| `--x86-cpu-brand "Test CPU"` | Replace the 48-byte x86 CPUID brand string. |
| `--gpu-name "Test GPU"` | Set an SMBIOS label of up to 192 UTF-8 bytes. |
| `--serial-console "$PWD/machines/com1.sock"` | Enable COM1 on a server socket. Configure the serial console in the guest and secure the socket directory. |
| `--lean` | Set 1 vCPU, 512 MiB RAM, 16 MiB VRAM, and disable 3D. Later arguments can override these values. |

Use trusted ROMs suited to the VM. Changing the CPU name replaces the configured CPUID leaves from 0x80000002 through 0x80000004. Run the following command to clear the overrides and disable COM1.

```sh
./libreboxvm modifyvm TestVM --bios-rom default --efi-rom default --gpu-name default --x86-cpu-brand default --serial-console off
```

## QEMU sessions

Install Python 3 and put the desired `qemu-system-*` executables on your PATH. QEMU runs as a separate process and is installed separately from the preview. The launcher defaults to TCG acceleration with networking disabled.

```sh
./libreboxvm emulate --disk test.vdi --lean --serial --headless
./libreboxvm emulate --arch aarch64 --kernel Image --append 'console=ttyAMA0' --serial --headless
./libreboxvm emulate --arch x86_64 --accel kvm --disk test.qcow2 --gpu virtio --virtio-net
./libreboxvm emulate --arch ppc64 --machine pseries --dry-run
./libreboxvm showvminfo TestVM --machinereadable
./libreboxvm emulate --vm TestVM --medium DISK_UUID --serial --headless
```

- `--vm` reads the memory size and CPU count of a powered-off VM. For `--medium`, use the attached disk UUID shown as ImageUUID. The launcher uses VBoxManage mediumio to make a temporary raw copy. Allow enough space for the full virtual capacity and keep the VM powered off during the copy. This imports the disk and the basic VM resource settings. QEMU configures its own devices and firmware and starts without the VirtualBox saved state.
- `--disk` accepts a trusted standalone image that is currently unused. Depending on the modules installed, formats include VDI, VMDK, QCOW2, VHD, VHDX, QED, and raw. Writes are temporary by default. Use `--persist` with independent copies. `--iso` attaches the image through a read-only VirtIO SCSI drive.
- VirtIO storage, `--virtio-net`, `--gpu virtio`, and `--gpu virtio-gl` require guest drivers. GL mode requires GTK, OpenGL, and compatible QEMU modules.
- The built-in board presets cover x86, Arm, and RISC-V. Use `--arch` and `--machine` for another QEMU target. Select firmware, PCI devices, and acceleration that the board supports.
- `--accel hvf` on macOS and `--accel whpx` on Windows select the corresponding QEMU accelerators when available. These host platforms, macOS guests, 3D, and Hyper-V performance still need validation. Windows and macOS use the existing drivers.
- On Linux, `--affinity shared-l3` selects the largest allowed group of cores sharing an L3 cache. Use it to test cache locality on processors such as Ryzen. `performance` and `efficiency` use the cpu_core and cpu_atom lists on hybrid CPUs. You can also specify a list such as `0-3,6`. For native execution, use `./libreboxvm emulate --native --vm TestVM --affinity shared-l3`. Performance depends on the system and workload.
- `--accel kvm --vfio 0000:01:00.0` requires a Linux PCI function already bound to vfio-pci and alone in its IOMMU group. Configure the device binding before starting the launcher. Use a dedicated device for this experimental option because the guest gains control of the hardware. Physical VFIO still needs validation.
- `--dry-run` prints the arguments as JSON without starting the VM or copying a disk.

## Build and test

Use the Git repository with its kBuild submodule and the dependencies described in the README. These commands build the Linux command-line preview with GCC 16. See `Config.kmk` for the upstream base revision.

```sh
git submodule update --init kBuild
export KBUILD_PATH="$PWD/kBuild/kBuild"
export PATH="$KBUILD_PATH/bin/linux.amd64:$PATH"
python3 configure.py --disable-qt --disable-openwatcom --disable-makeself --with-libstdc++-path=/usr/include/c++/16
. ./env.sh
kmk -j8 VBOX_GCC_WERR=-Wno-error=maybe-uninitialized VBOX_YASM_Wno-segreg-in-64bit= VBOX_SVN_REV=115404 KBUILD_TYPE=release VBOX_WITH_DRIVERLESS_FORCED=1 VBOX_WITHOUT_ADDITIONS=1 VBOX_WITHOUT_DOCS=1 VBOX_WITHOUT_TESTCASES=1 LibrebootFirmware VBoxManage VBoxEmulate VBoxSVC VBoxC VBoxDD VBoxDxVk VBoxHeadless VBoxXPCOMIPCD VBoxXPCOMIPCC VBoxXPCOMBase-xpt-inst VBoxXPCOM-autoreg VBoxSVCM VBoxDD2 VBoxVMM VBoxSharedClipboard VBoxSharedFolders VBoxGuestPropSvc VBoxGuestControlSvc VBoxHostChannel VBoxDragAndDropSvc VBoxUnattendedTemplates
export PATH="$PWD/out/linux.amd64/release/bin:$PATH"
export LD_LIBRARY_PATH="$PWD/out/linux.amd64/release/bin"
python3 -B src/VBox/Frontends/VBoxManage/tstVBoxEmulate.py
python3 -B src/VBox/Frontends/VBoxManage/tstVBoxModifyProfiles.py
src/VBox/Installer/linux/package-headless-preview.sh dist
```

To verify a new platform manually, start a disposable VM from a known image, check PCI and CPUID identifiers in the guest, test COM1 output, and restore the defaults. Test BIOS and EFI boot separately and verify that the source disk is unchanged after a temporary QEMU session.

For the graphical archive, enable Qt 6 during configuration and also build `VirtualBox`, `VirtualBoxVM`, `UICommon`, `VBoxKeyboard`, `VirtualBox-inst-nls`, and `VirtualBoxProfiles`. `VBoxSVC` must be built with `VBOX_WITH_QTGUI=1`, or it refuses to start a VM in a window. Then run `src/VBox/Installer/linux/package-headless-preview.sh dist --gui`. The released archive is built on Ubuntu 22.04 with GCC 12 and the official Qt 6.8.3 binaries. To include them, install `patchelf` and set `LB_QT` to their `gcc_64` folder when you run the script. When building with Qt 6.12, some Manager sources may require additional explicit includes.
