# VirtualBox Xmitixxx — préversion Linux x86-64

Cette préversion de VirtualBox OSE 7.2.97 comprend le gestionnaire Qt, VBoxManage, VBoxHeadless et le lanceur QEMU. Utiliser un compte ordinaire et des machines de test. L’archive alpha.1 reste limitée à la ligne de commande. Les Additions invité et les pilotes noyau ne sont pas inclus.

## Langue de l’interface (alpha.10)

Dans le gestionnaire, choisir **Fichier → Préférences → Langue**. Les options CPU, GPU, BIOS, EFI, stockage et QEMU suivent la langue de VirtualBox, y compris dans une fenêtre de configuration ouverte. Les noms de modèles, les identifiants techniques, les commandes et les sorties des outils externes gardent leur forme d’origine.

## Profils CPU et GPU

Sélectionner une VM éteinte et ouvrir **Configuration** en mode **Expert**. Dans **Système → Processeur** ou **Affichage → Écran**, choisir un profil ou taper un nom. Valider avec **OK**. Vider le champ pour rétablir la valeur d’origine.

Sur x86, **Profils CPU** propose deux catégories. **Standard** regroupe les profils x86 Intel et AMD courants. **Avancé** regroupe les fabricants moins courants et les modèles atypiques, dont IBM Espresso (Nintendo Wii U), ARM et Itanium. Ce classement est une précaution de compatibilité. Aucun profil ne change l’architecture ou les instructions disponibles.

Le réglage **Vendor ID** propose trois modes.

- **Automatique** suit le fabricant des profils standard. Pour un ancien profil avancé, il conserve le fabricant de base. Choisir un profil avancé dans la liste depuis ce mode propose le mode dynamique avec confirmation à l’enregistrement.
- **Dynamique** applique le fabricant associé au profil. Les identifiants des CPU non x86 sont des libellés synthétiques. Certains systèmes ne démarrent pas avec ces identifiants. Le profil Wii U avec le fabricant IBM a provoqué un kernel panic sous Debian 13 Live.
- **D’origine** conserve le fabricant de base et modifie uniquement le nom. En cas de blocage, éteindre la VM, choisir ce mode, enregistrer et redémarrer à froid.

Les noms inconnus et les feuilles CPUID de fabricant déjà configurées manuellement gardent leur comportement d’origine. La chaîne de marque est limitée à 48 caractères ASCII. Le mode est propre à chaque VM.

Le nom GPU est une étiquette SMBIOS de type 41 sur les VM x86 avec BIOS ou EFI. Les pilotes conservent leurs identifiants PCI et peuvent toujours indiquer le modèle virtuel. Sous Linux, consulter `sudo dmidecode -t 41` ou le fichier `label` du périphérique PCI lorsqu’il est exposé. Les anciens codes graphiques sont ignorés par le moteur. Rouvrir les réglages et enregistrer pour convertir un ancien code connu en nom.

Dans **Système → Processeur → QEMU**, **Modèles QEMU** interroge l’exécutable installé pour l’architecture sélectionnée. Changer d’architecture efface le modèle précédent.

- Data from TechAPI — [catalogue](https://github.com/GetTechAPI/TechAPI), noms adaptés et triés dans `cpu-models.txt`, sous [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- [PCI ID Project](https://pci-ids.ucw.cz/), version 2026.10.01, sélection de périphériques graphiques dans `gpu-models.txt` sous GPL-2.0 ou ultérieure. Les listes ne sont pas exhaustives.

## Interface graphique Linux (depuis alpha.2)

Décompresser `virtualbox-gui-linux-amd64.tar.gz` et exécuter `./vbox gui` dans le dossier extrait. Installer les bibliothèques Qt 6 compatibles avec la compilation 6.12, notamment Qt Help et Qt State Machine (paquets Arch `qt6-base`, `qt6-tools` et `qt6-scxml`). En cas de dépendance manquante, vérifier `LD_LIBRARY_PATH="$PWD/bin" ldd bin/UICommon.so`. Pour l’émulation, installer Python 3 et les exécutables `qemu-system-*` des architectures souhaitées dans le PATH.

Dans **Configuration**, les réglages permanents sont regroupés par composant. **OK** les enregistre ensemble. **Annuler** permet de les abandonner.

- **Système → Carte mère** regroupe la case UEFI, la version UEFI et les fichiers ROM BIOS et EFI. Vider le chemin pour restaurer le firmware intégré.
- **Système → Processeur** regroupe les profils CPU, le Vendor ID et le profil léger. Ce dernier règle aussi la RAM, la mémoire vidéo et la 3D.
- **Affichage → Écran** contient le nom et les profils GPU.
- **Ports séries** permet de configurer COM1 avec un canal hôte.

Pour QEMU, enregistrer d’abord les changements permanents et rouvrir **Configuration**. Déplier les sections **QEMU**. Ces valeurs sont temporaires et disparaissent à la fermeture de la configuration.

- **Système → Carte mère** contient l’architecture, la carte, le firmware, le noyau et, sous Linux avec KVM, le passthrough PCI.
- **Système → Processeur** contient le modèle, l’accélération, le profil léger et l’affinité sous Linux.
- **Affichage → Écran** permet de choisir le GPU QEMU ou le mode sans fenêtre.
- **Stockage → QEMU** permet de choisir une image externe ou une copie temporaire d’un disque de la VM, le format et une ISO. Prévoir l’espace nécessaire à la copie complète du disque.
- **Session QEMU** en bas de la fenêtre permet d’activer le réseau et la console série. **Vérifier la commande** affiche les arguments sans lancer QEMU ni exporter le disque. Ce contrôle ne teste ni la présence de l’émulateur ni la compatibilité matérielle. **Démarrer QEMU** ouvre la session. Les modifications de disque sont temporaires. Privilégier un arrêt normal dans le système invité.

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
| `--x86-vendor-mode auto` | Choix du fabricant sur x86. Valeurs possibles `auto`, `dynamic` et `original` |
| `--x86-cpu-brand "CPU de test"` | Remplace les 48 octets de marque CPUID sur x86 sans modifier les instructions disponibles |
| `--gpu-name "GPU de test"` | Ajoute une étiquette SMBIOS de 192 octets UTF-8 maximum sans changer les identifiants PCI |
| `--serial-console "$PWD/machines/com1.sock"` | Active COM1 sur un socket serveur. Configurer la console série dans l'invité et protéger le répertoire |
| `--lean` | 1 vCPU, 512 Mio de RAM, 16 Mio de VRAM et 3D désactivée. Les arguments suivants peuvent ajuster ces valeurs |

Utiliser uniquement des ROM de confiance adaptées à la VM. Le nom du GPU est purement descriptif. Les anciens réglages CPUID des feuilles 0x80000002 à 0x80000004 sont remplacés. Pour effacer les surcharges et désactiver COM1, exécuter la commande suivante.

```sh
./vbox modifyvm Essai --bios-rom default --efi-rom default --gpu-name default --x86-cpu-brand default --serial-console off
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
