# VirtualBox Xmitixxx — préversion Linux x86-64

Cette préversion de VirtualBox OSE 7.2.97 comprend le gestionnaire Qt, VBoxManage, VBoxHeadless et le lanceur QEMU. Utiliser un compte ordinaire et des machines de test. L’archive alpha.1 reste limitée à la ligne de commande. Les Additions invité et les pilotes noyau ne sont pas inclus.

## Test ARM et affichage (alpha.6)

Dans **CPU et GPU**, cliquer sur **Tester un processeur ARM avec QEMU…**, puis sur **Modèles QEMU…** et **Tester le CPU ARM sans disque**. Le test démarre un petit programme ARM sur une machine QEMU virt avec TCG, lit le registre MIDR, puis s’arrête. Il utilise un cœur, 256 Mio, aucun réseau et aucun disque. Le résultat apparaît dans le journal. Le modèle générique `max` ne reproduit pas une puce commerciale précise.

En ligne de commande, utiliser `./vbox emulate --test-arm --arch aarch64 --cpu cortex-a72` ou `./vbox emulate --test-arm --arch arm --cpu cortex-a15`. Pour installer un système complet sur virt, choisir un noyau ou un firmware correspondant à l’architecture et un support ARM. Une installation Debian x86-64 reste liée à x86-64. En cas de démarrage bloqué après un changement de nom CPU, vider ce champ et enregistrer avant de redémarrer à froid.

Les profils graphiques renseignent désormais les identifiants PCI du sous-système. VMSVGA et VBoxVGA conservent leurs identifiants principaux pour le firmware et le pilote. Sous Linux, consulter la ligne Subsystem dans `lspci -nnv`. Les profils existants sont appliqués au prochain démarrage à froid.

## Catalogue complet et Vendor ID (alpha.5)

Les 6 437 profils fournis ont une correspondance. Pour les familles sans signature CPUID x86 native, le moteur emploie le nom du fabricant complété par des espaces sur 12 octets. Par exemple, « IBM Xenon (Xbox 360) » affiche `IBM`. Le profil commun Motorola/IBM affiche `Motorola/IBM` et Texas Instruments est abrégé en `Texas Instr.`. Ces identifiants sont synthétiques. La VM conserve son architecture x86 et ses instructions. Pour appliquer le correctif à une VM existante, éteindre complètement le système invité puis redémarrer la VM.

## Fabricant CPUID x86 (depuis alpha.4)

Au démarrage à froid, le moteur natif déduit le Vendor ID du nom configuré, y compris pour les profils déjà enregistrés. Intel et Celeron donnent `GenuineIntel`, AMD et Athlon donnent `AuthenticAMD`, Zhaoxin donne `  Shanghai  `, VIA donne `CentaurHauls`, Hygon donne `HygonGenuine`, Cyrix donne `CyrixInstead` et Transmeta donne `GenuineTMx86`. Les préfixes inconnus conservent le fabricant de base. Si la feuille CPUID 0 ou 80000000h est déjà configurée explicitement, elle garde la priorité et la déduction est désactivée.

La sélection ne change pas les instructions disponibles. Un système invité peut choisir du code spécifique à un fabricant incompatible avec le processeur réel. En cas de problème, vider le nom CPU puis redémarrer à froid. QEMU utilise son propre modèle.

Pour tester sur une VM x86 BIOS jetable, assembler `src/VBox/Frontends/VBoxManage/tstCpuVendor.asm` avec NASM au format binaire, compléter l’image à 8 Mio, puis la convertir en VDI avec `VBoxManage convertfromraw`. Démarrer sur ce disque avec COM1 redirigé vers un fichier. Vérifier les deux lignes de 12 caractères, puis éteindre la VM de test.

## Profils CPU et GPU (alpha.3)

Dans **Matériel et émulation → Processeur et carte graphique**, cliquer sur **Profils CPU** ou **Profils GPU**. Rechercher un nom ou un code PCI, sélectionner une ligne et cliquer sur **Choisir**, puis **Enregistrer dans la VM**. Les champs restent modifiables. Les vider restaure les valeurs par défaut. Les noms CPU sont limités à 48 caractères ASCII sur x86. Le profil GPU renseigne le code PCI, parfois commun à plusieurs modèles. Ces réglages ne changent ni les instructions du CPU ni le matériel graphique émulé.

Dans **Émulation QEMU**, **Modèles QEMU** interroge l’exécutable installé pour l’architecture sélectionnée. Changer d’architecture efface le modèle précédent.

- Data from TechAPI — [catalogue](https://github.com/GetTechAPI/TechAPI), noms adaptés et triés dans `cpu-models.txt`, sous [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- [PCI ID Project](https://pci-ids.ucw.cz/), version 2026.10.01, sélection de périphériques graphiques dans `gpu-models.txt` sous GPL-2.0 ou ultérieure. Les listes ne sont pas exhaustives.

## Interface graphique Linux (depuis alpha.2)

Décompresser `virtualbox-gui-linux-amd64.tar.gz` et exécuter `./vbox gui` dans le dossier extrait. Installer les bibliothèques Qt 6 compatibles avec la compilation 6.12, notamment Qt Help et Qt State Machine (paquets Arch `qt6-base`, `qt6-tools` et `qt6-scxml`). En cas de dépendance manquante, vérifier `LD_LIBRARY_PATH="$PWD/bin" ldd bin/UICommon.so`. Pour l’émulation, installer Python 3 et les exécutables `qemu-system-*` des architectures souhaitées dans le PATH.

Sélectionner une VM locale éteinte. Ouvrir le menu **Matériel et émulation**, également accessible depuis les paramètres de la machine.

- **BIOS et EFI**, **Processeur et carte graphique** et **Console série** modifient la VM avec **Enregistrer dans la VM**. Vider les champs des ROM ou des identifiants pour restaurer les valeurs d’origine.
- **Émulation QEMU** (Ctrl+Alt+E) reprend la RAM et le nombre de CPU enregistrés. Configurer l’architecture, l’accélération, le noyau ou la console. L’affinité de ce panneau s’applique uniquement à QEMU sous Linux.
- **Disques et périphériques VirtIO** permet de choisir une image externe ou une copie temporaire d’un disque de la VM, une ISO, le GPU et le réseau. Prévoir l’espace nécessaire à la copie complète du disque. Le passthrough PCI nécessite KVM et un périphérique dédié.
- **Vérifier la commande** affiche les arguments sans lancer QEMU ni exporter le disque. Ce contrôle ne teste ni la présence de l’émulateur ni la compatibilité matérielle. **Démarrer QEMU** ouvre la session. Les modifications de disque sont temporaires. Privilégier un arrêt normal dans le système invité.

## Démarrer

Décompresser l'archive dans un dossier privé. Le lanceur utilise un registre de VM séparé dans `$XDG_CONFIG_HOME/VirtualBox-Xmitixxx-Preview` ou `~/.config/VirtualBox-Xmitixxx-Preview`. Le moteur natif nécessite l'accès à KVM. Le paquet a été compilé sur EndeavourOS avec GCC 16. Les distributions plus anciennes peuvent nécessiter une recompilation.

```sh
./vbox --version
./vbox createvm --name Essai --ostype Other_64 --basefolder "$PWD/machines" --register
./vbox modifyvm Essai --lean --memory 1024 --nic1 none
./vbox showvminfo Essai
./vbox emulate --help
```

Une nouvelle VM vide a besoin d'un disque ou d'un support de démarrage. Pour le lancement natif, utiliser `./vbox headless --startvm Essai --vrde off`. Les écritures natives sont persistantes.

## Réglages natifs

Appliquer les options avec `./vbox modifyvm Essai` lorsque la VM est éteinte.

| Option | Effet |
| --- | --- |
| `--firmware bios --bios-rom /chemin/bios.bin` | BIOS système x86 personnalisé |
| `--firmware efi64 --efi-rom /chemin/efi.fd` | Firmware EFI compatible avec le format VirtualBox, selon l'architecture |
| `--x86-cpu-brand "CPU de test"` | Remplace les 48 octets de marque CPUID sur x86 sans modifier les instructions disponibles |
| `--gpu-pci-id 1234:abcd` | Renseigne le sous-système PCI du contrôleur VGA en conservant ses identifiants principaux |
| `--serial-console "$PWD/machines/com1.sock"` | Active COM1 sur un socket serveur. Configurer la console série dans l'invité et protéger le répertoire |
| `--lean` | 1 vCPU, 512 Mio de RAM, 16 Mio de VRAM et 3D désactivée. Les arguments suivants peuvent ajuster ces valeurs |

Utiliser uniquement des ROM de confiance adaptées à la VM. Changer les identifiants PCI ne transforme pas le GPU émulé en carte physique. Les anciens réglages CPUID des feuilles 0x80000002 à 0x80000004 sont remplacés. Pour effacer les surcharges et désactiver COM1, exécuter la commande suivante.

```sh
./vbox modifyvm Essai --bios-rom default --efi-rom default --gpu-pci-id default --x86-cpu-brand default --serial-console off
```

## Sessions QEMU

Il faut Python 3 et les exécutables `qemu-system-*` de son choix dans le PATH. QEMU est un processus séparé. Il ne fait pas partie de l'archive. Le mode TCG est activé par défaut. Le réseau est coupé par défaut.

```sh
./vbox emulate --disk test.vdi --lean --serial --headless
./vbox emulate --arch aarch64 --kernel Image --append 'console=ttyAMA0' --serial --headless
./vbox emulate --arch x86_64 --accel kvm --disk test.qcow2 --gpu virtio --virtio-net
./vbox emulate --arch ppc64 --machine pseries --dry-run
./vbox showvminfo Essai --machinereadable
./vbox emulate --vm Essai --medium UUID_DU_DISQUE --serial --headless
```

- `--vm` lit la mémoire et le nombre de processeurs d'une VM éteinte. `--medium` demande son UUID de disque attaché, affiché sous ImageUUID. Le lanceur utilise VBoxManage mediumio pour en faire une copie temporaire brute. Prévoir l'espace correspondant à la capacité virtuelle entière. Garder la VM éteinte pendant la copie. Les périphériques, états sauvegardés et paramètres firmware ne sont pas importés.
- `--disk` accepte une image autonome fiable, hors utilisation, aux formats VDI, VMDK, QCOW2, VHD, VHDX, QED ou brut selon les modules installés. Les écritures QEMU sont temporaires sauf avec `--persist`. Réserver ce dernier aux copies indépendantes. `--iso` utilise un lecteur VirtIO SCSI en lecture seule.
- Le stockage VirtIO, le réseau `--virtio-net` et les GPU `--gpu virtio` ou `--gpu virtio-gl` nécessitent des pilotes dans l'invité. Le mode GL requiert GTK, OpenGL et les modules QEMU adaptés.
- Les cartes prédéfinies couvrent x86, Arm et RISC-V. Pour une autre cible QEMU, indiquer `--arch` et `--machine`. Le firmware, les périphériques PCI et les accélérateurs doivent correspondre à la carte. La prise en charge universelle des cibles n'est pas garantie.
- `--accel hvf` sur macOS et `--accel whpx` sur Windows sélectionnent des accélérateurs QEMU si disponibles. Le lancement sur ces hôtes, macOS invité, la 3D et les performances Hyper-V restent à valider. Aucun nouveau pilote macOS ou Windows n'est fourni.
- Sous Linux, `--affinity shared-l3` sélectionne le plus grand groupe autorisé partageant un cache L3, utile pour tester la localité sur Ryzen. `performance` et `efficiency` utilisent les listes cpu_core et cpu_atom des processeurs hybrides. Une liste explicite comme `0-3,6` est également acceptée. Pour le moteur natif, utiliser `./vbox emulate --native --vm Essai --affinity shared-l3`. Aucun gain de performances n'est garanti.
- `--accel kvm --vfio 0000:01:00.0` demande une fonction PCI Linux déjà liée à vfio-pci, seule dans son groupe IOMMU. Le lanceur ne détache aucun pilote. Réserver cette option expérimentale aux périphériques dédiés. L'invité obtient le contrôle du matériel. Aucune validation physique de VFIO n'a été effectuée.
- `--dry-run` affiche les arguments JSON sans lancer la VM ni copier le disque.

## Recompiler et tester

Utiliser le dépôt Git avec son sous-module kBuild et les dépendances décrites dans le README. Les commandes ci-dessous correspondent au paquet Linux sur GCC 16. La révision de référence est celle de Config.kmk.

```sh
git submodule update --init kBuild
export KBUILD_PATH="$PWD/kBuild/kBuild"
export PATH="$KBUILD_PATH/bin/linux.amd64:$PATH"
python3 configure.py --disable-qt --disable-openwatcom --disable-makeself --with-libstdc++-path=/usr/include/c++/16
. ./env.sh
kmk -j8 VBOX_GCC_WERR=-Wno-error=maybe-uninitialized VBOX_YASM_Wno-segreg-in-64bit= VBOX_SVN_REV=115404 KBUILD_TYPE=release VBOX_WITH_DRIVERLESS_FORCED=1 VBOX_WITHOUT_ADDITIONS=1 VBOX_WITHOUT_DOCS=1 VBOX_WITHOUT_TESTCASES=1 VBoxManage VBoxEmulate VBoxSVC VBoxC VBoxDD VBoxHeadless VBoxXPCOMIPCD VBoxXPCOMIPCC VBoxXPCOMBase-xpt-inst VBoxXPCOM-autoreg VBoxSVCM VBoxDD2 VBoxVMM VBoxSharedClipboard VBoxSharedFolders VBoxGuestPropSvc VBoxGuestControlSvc VBoxHostChannel VBoxDragAndDropSvc
export PATH="$PWD/out/linux.amd64/release/bin:$PATH"
export LD_LIBRARY_PATH="$PWD/out/linux.amd64/release/bin"
python3 -B src/VBox/Frontends/VBoxManage/tstVBoxEmulate.py
python3 -B src/VBox/Frontends/VBoxManage/tstVBoxModifyProfiles.py
src/VBox/Installer/linux/package-headless-preview.sh dist
```

Pour valider manuellement une nouvelle plateforme, démarrer une VM jetable avec une image connue, vérifier les identifiants PCI et CPUID depuis l'invité, tester la sortie COM1, puis revenir aux valeurs par défaut. Vérifier séparément le démarrage BIOS et EFI et l'absence de modification du disque après une session QEMU temporaire.


Pour produire l’archive graphique, activer Qt 6 à la configuration, compiler également les cibles `VirtualBox`, `VirtualBoxVM`, `UICommon`, `VBoxKeyboard`, `VirtualBox-inst-nls` et `VirtualBoxProfiles`, puis lancer `src/VBox/Installer/linux/package-headless-preview.sh dist --gui`. Avec Qt 6.12, certains fichiers du gestionnaire nécessitent des inclusions explicites supplémentaires à la compilation.
