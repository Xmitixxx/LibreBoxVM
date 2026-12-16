/* $Id$ */
/** @file
 * VBox Qt GUI - Per-machine hardware overrides and external emulation.
 * @page pg_gui_hardware_options Hardware settings and QEMU sessions
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "UIHardwareOptions.h"
#include "UIGlobalSession.h"
#include "CMachine.h"
#include "CFirmwareSettings.h"
#include "CGraphicsAdapter.h"
#include "CMedium.h"
#include "CMediumAttachment.h"
#include "CPlatform.h"
#include "CPlatformX86.h"
#include "CSerialPort.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDialogButtonBox>
#include <QFile>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QStringListModel>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTextCursor>
#include <QTabWidget>
#include <QTabBar>
#include <VBox/vmm/cpumbrand.h>
#include <QVBoxLayout>

namespace
{
/** Only reconstruct a brand if all three override leaves are printable. */
static QString readBrand(CPlatformX86 cpu)
{
    QByteArray bytes;
    for (ULONG i = 0; i < 3; ++i)
    {
        ULONG aRegs[4] = {};
        cpu.GetCPUIDLeaf(0x80000002U + i, 0, aRegs[0], aRegs[1], aRegs[2], aRegs[3]);
        if (!cpu.isOk())
            return QString();
        for (ULONG uReg : aRegs)
            for (int j = 0; j < 4; ++j)
                bytes.append(char(uReg >> (8 * j)));
    }
    while (bytes.endsWith(char(0)))
        bytes.chop(1);
    for (char ch : bytes)
        if (ch < 32 || ch > 126)
            return QString();
    return QString::fromLatin1(bytes);
}

/** A form with aligned fields and a short explanatory note. */
static QFormLayout *addPage(QTabWidget *pTabs, const QString &strName, const QString &strNote)
{
    QWidget *pPage = new QWidget;
    QVBoxLayout *pLayout = new QVBoxLayout(pPage);
    pLayout->setContentsMargins(18, 18, 18, 18);
    QLabel *pNote = new QLabel(strNote);
    pNote->setWordWrap(true);
    pLayout->addWidget(pNote);
    pLayout->addSpacing(8);
    QFormLayout *pForm = new QFormLayout;
    pForm->setVerticalSpacing(10);
    pForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    pLayout->addLayout(pForm);
    pLayout->addStretch();
    pTabs->addTab(pPage, strName);
    return pForm;
}

static QLineEdit *addField(QFormLayout *pForm, const QString &strName, const QString &strHint, bool fFile = false)
{
    QLineEdit *pEdit = new QLineEdit;
    pEdit->setAccessibleName(strName);
    pEdit->setClearButtonEnabled(true);
    pEdit->setPlaceholderText(strHint);
    if (!fFile)
        pForm->addRow(strName, pEdit);
    else
    {
        QHBoxLayout *pLine = new QHBoxLayout;
        pLine->addWidget(pEdit);
        QPushButton *pBrowse = new QPushButton(QObject::tr("Parcourir…"));
        pLine->addWidget(pBrowse);
        QObject::connect(pBrowse, &QPushButton::clicked, pEdit, [pEdit, strName]()
        {
            const QString strPath = QFileDialog::getOpenFileName(pEdit, strName, pEdit->text());
            if (!strPath.isEmpty())
                pEdit->setText(strPath);
        });
        pForm->addRow(strName, pLine);
    }
    return pEdit;
}

/** The catalogues are separate data files installed beside the manager. */
static QStringList readModels(const QString &strFile)
{
    QFile file(QCoreApplication::applicationDirPath() + "/" + strFile);
    QStringList models;
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!file.atEnd())
        {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (!line.isEmpty() && !line.startsWith('#'))
                models << line;
        }
    return models;
}

/** Use the same manufacturer classification as the virtual CPU. */
static QString vendorFor(const QString &name, bool &fAdvanced)
{
    const char *psz = CPUMBrandVendor(name.toLatin1().constData(), &fAdvanced);
    return psz ? QString::fromLatin1(psz).trimmed() : QString();
}

/** Filter names without changing the editable field until accepted. */
static bool chooseModel(QLineEdit *pEdit, const QString &strTitle, const QStringList &models, bool fGpu, bool fProfiles = false)
{
    if (models.isEmpty())
    {
        QMessageBox::warning(pEdit, strTitle, QObject::tr("Catalogue indisponible. Vous pouvez saisir une valeur manuellement."));
        return false;
    }
    QDialog dialog(pEdit->window());
    dialog.setWindowTitle(strTitle);
    dialog.resize(690, 480);
    QVBoxLayout layout(&dialog);
    QTabBar categories;
    QLabel warning(QObject::tr("Avancé — Un Vendor ID inhabituel peut provoquer un kernel panic. "
                               "Choisissez « D’origine » pour garder uniquement le nom du CPU."));
    warning.setWordWrap(true);
    QStringList standard, advanced;
    if (fProfiles)
    {
        categories.addTab(QObject::tr("Standard"));
        categories.addTab(QObject::tr("Avancé"));
        layout.addWidget(&categories);
        layout.addWidget(&warning);
        for (const QString &model : models)
        {
            bool fAdvanced;
            vendorFor(model, fAdvanced);
            (fAdvanced ? advanced : standard) << model;
        }
        categories.setCurrentIndex(advanced.contains(pEdit->text()) ? 1 : 0);
    }
    QLineEdit search;
    search.setClearButtonEnabled(true);
    search.setPlaceholderText(fGpu ? QObject::tr("Rechercher un GPU…")
                                   : QObject::tr("Rechercher un processeur…"));
    layout.addWidget(&search);
    QLabel count;
    layout.addWidget(&count);
    QStringListModel source(models);
    QSortFilterProxyModel filter;
    filter.setSourceModel(&source);
    filter.setFilterCaseSensitivity(Qt::CaseInsensitive);
    QListView list;
    list.setModel(&filter);
    list.setEditTriggers(QAbstractItemView::NoEditTriggers);
    list.setUniformItemSizes(true);
    layout.addWidget(&list);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout.addWidget(&buttons);
    QPushButton *pOk = buttons.button(QDialogButtonBox::Ok);
    pOk->setText(QObject::tr("Choisir"));
    pOk->setDefault(true);
    auto refresh = [&]()
    {
        filter.setFilterFixedString(search.text().trimmed());
        count.setText(QObject::tr("%1 résultat(s) sur %2").arg(filter.rowCount()).arg(source.rowCount()));
        list.setCurrentIndex(filter.index(0, 0));
        pOk->setEnabled(filter.rowCount() > 0);
    };
    QObject::connect(&search, &QLineEdit::textChanged, &dialog, refresh);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(&list, &QListView::activated, &dialog, &QDialog::accept);
    if (fProfiles)
    {
        auto switchCategory = [&](int iTab)
        {
            warning.setVisible(iTab == 1);
            source.setStringList(iTab == 1 ? advanced : standard);
            refresh();
        };
        QObject::connect(&categories, &QTabBar::currentChanged, &dialog, switchCategory);
        switchCategory(categories.currentIndex());
    }
    refresh();
    search.setFocus();
    if (dialog.exec() == QDialog::Accepted && list.currentIndex().isValid())
    {
        const QString strModel = list.currentIndex().data().toString();
        pEdit->setText(strModel);
        return true;
    }
    return false;
}

static QLineEdit *addModelField(QFormLayout *pForm, const QString &strName, const QString &strHint,
                                const QString &strButton, QPushButton *&pButton)
{
    QLineEdit *pEdit = new QLineEdit;
    pEdit->setClearButtonEnabled(true);
    pEdit->setAccessibleName(strName);
    pEdit->setPlaceholderText(strHint);
    QHBoxLayout *pRow = new QHBoxLayout;
    pRow->addWidget(pEdit);
    pButton = new QPushButton(strButton);
    pRow->addWidget(pButton);
    pForm->addRow(strName, pRow);
    return pEdit;
}

static QComboBox *addChoice(QFormLayout *pForm, const QString &strName, const QStringList &items)
{
    QComboBox *pCombo = new QComboBox;
    pCombo->addItems(items);
    pForm->addRow(strName, pCombo);
    return pCombo;
}

static QSpinBox *addNumber(QFormLayout *pForm, const QString &strName, int iValue, int iMaximum)
{
    QSpinBox *pSpin = new QSpinBox;
    pSpin->setRange(1, qMax(iValue, iMaximum));
    pSpin->setValue(iValue);
    pForm->addRow(strName, pSpin);
    return pSpin;
}

/** Keep the command output visible and the UI responsive while the helper runs. */
class UIHardwareDialog : public QDialog
{
public:
    UIHardwareDialog(QWidget *pParent, CMachine machine, int iTab)
        : QDialog(pParent), m_machine(machine), m_strId(machine.GetId().toString(QUuid::WithoutBraces))
    {
        setWindowTitle(tr("Matériel et émulation — %1").arg(machine.GetName()));
        resize(760, 550);
        QVBoxLayout *pLayout = new QVBoxLayout(this);
        m_pTabs = new QTabWidget;
        pLayout->addWidget(m_pTabs, 1);
        prepareHardware();
        prepareEmulation();

        m_pOutput = new QPlainTextEdit;
        m_pOutput->setReadOnly(true);
        m_pOutput->setMaximumBlockCount(1000);
        m_pOutput->setMaximumHeight(125);
        m_pOutput->hide();
        pLayout->addWidget(m_pOutput);
        m_pInput = new QLineEdit;
        m_pInput->setPlaceholderText(tr("Commande série — Entrée pour envoyer"));
        m_pInput->hide();
        pLayout->addWidget(m_pInput);
        connect(m_pInput, &QLineEdit::returnPressed, this, [this]()
        {
            m_process.write(m_pInput->text().toUtf8() + '\r');
            m_pInput->clear();
        });

        QHBoxLayout *pButtons = new QHBoxLayout;
        pLayout->addLayout(pButtons);
        m_pPreview = new QPushButton(tr("Vérifier la commande"));
        m_pClose = new QPushButton(tr("Fermer"));
        m_pApply = new QPushButton(tr("Enregistrer dans la VM"));
        m_pRun = new QPushButton(tr("Démarrer QEMU"));
        pButtons->addWidget(m_pPreview);
        pButtons->addStretch();
        pButtons->addWidget(m_pClose);
        pButtons->addWidget(m_pApply);
        pButtons->addWidget(m_pRun);
        for (QPushButton *pButton : findChildren<QPushButton *>())
            pButton->setAutoDefault(false);
        connect(m_pClose, &QPushButton::clicked, this, &UIHardwareDialog::reject);
        connect(m_pApply, &QPushButton::clicked, this, &UIHardwareDialog::saveMachine);
        connect(m_pPreview, &QPushButton::clicked, this, [this]() { launch(true); });
        connect(m_pRun, &QPushButton::clicked, this, [this]()
        {
            if (m_process.state() == QProcess::NotRunning)
                launch(false);
            else if (QMessageBox::question(this, tr("Arrêter QEMU"),
                                           tr("Forcer l’arrêt de la session et perdre ses écritures temporaires ?"),
                                           QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
                m_process.terminate();
        });
        connect(m_pTabs, &QTabWidget::currentChanged, this, [this]() { updateButtons(); });
        m_process.setProcessChannelMode(QProcess::MergedChannels);
        connect(&m_process, &QProcess::readyReadStandardOutput, this, [this]()
        {
            m_pOutput->moveCursor(QTextCursor::End);
            m_pOutput->insertPlainText(QString::fromLocal8Bit(m_process.readAllStandardOutput()));
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError enmError)
        {
            if (enmError == QProcess::FailedToStart)
            {
                m_pOutput->appendPlainText(m_process.errorString());
                updateButtons();
            }
        });
        connect(&m_process, &QProcess::finished, this, [this](int iCode, QProcess::ExitStatus enmStatus)
        {
            if (iCode == 0 && enmStatus == QProcess::NormalExit)
            {
                if (m_fSaving)
                {
                    accept();
                    return;
                }
                m_pOutput->appendPlainText(m_fChecking ? tr("Commande vérifiée. Aucun démarrage effectué.") : tr("Session terminée."));
            }
            else if (iCode == 143 && !m_fSaving)
                m_pOutput->appendPlainText(tr("Session arrêtée."));
            else
                m_pOutput->appendPlainText(tr("Fin du processus (code %1).").arg(iCode));
            updateButtons();
        });
        m_pTabs->setCurrentIndex(m_pTabs->isTabEnabled(iTab) ? iTab : 0);
        updateButtons();
    }

    void reject() RT_OVERRIDE
    {
        if (m_process.state() == QProcess::NotRunning)
            QDialog::reject();
    }

private:
    void prepareHardware()
    {
        const bool fX86 = m_machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_x86;
        QFormLayout *pBoot = addPage(m_pTabs, tr("BIOS et EFI"),
            tr("Choisissez une image de confiance compatible avec VirtualBox. Un champ vide rétablit le firmware intégré. "
               "Seule la ROM du mode choisi est chargée."));
        m_pFirmware = addChoice(pBoot, tr("Mode de démarrage"), {});
        if (fX86)
            m_pFirmware->addItem("BIOS", "bios");
        m_pFirmware->addItem(tr("EFI automatique"), "efi");
        if (fX86)
            m_pFirmware->addItem("EFI 32 bits", "efi32");
        m_pFirmware->addItem("EFI 64 bits", "efi64");
        if (fX86)
            m_pFirmware->addItem("EFI 32 + 64 bits", "efidual");
        QString strMode;
        switch (m_machine.GetFirmwareSettings().GetFirmwareType())
        {
            case KFirmwareType_EFI:     strMode = "efi"; break;
            case KFirmwareType_EFI32:   strMode = "efi32"; break;
            case KFirmwareType_EFI64:   strMode = "efi64"; break;
            case KFirmwareType_EFIDUAL: strMode = "efidual"; break;
            default:                    strMode = "bios"; break;
        }
        m_pFirmware->setCurrentIndex(m_pFirmware->findData(strMode));
        if (fX86)
            m_pBios = addField(pBoot, tr("ROM BIOS"), tr("BIOS intégré"), true);
        m_pEfi = addField(pBoot, tr("ROM EFI"), tr("EFI intégré"), true);
        if (m_pBios)
            m_pBios->setText(m_machine.GetExtraData("VBoxInternal2/BiosRom"));
        m_pEfi->setText(m_machine.GetExtraData("VBoxInternal2/EfiRom"));

        QFormLayout *pCpu = addPage(m_pTabs, tr("CPU et GPU"),
            tr("Le Vendor ID suit le profil CPU en mode dynamique. L’architecture, les instructions et les identifiants PCI restent inchangés. "
               "Le nom du GPU est transmis par SMBIOS. Effacez un champ pour restaurer sa valeur d’origine."));
        if (fX86)
        {
            QPushButton *pChooseCpu;
            m_pBrand = addModelField(pCpu, tr("Nom du processeur"), tr("Par défaut · 48 caractères ASCII maximum"),
                                     tr("Profils CPU…"), pChooseCpu);
            connect(pChooseCpu, &QPushButton::clicked, this, [this]()
            {
                if (chooseModel(m_pBrand, tr("Profils CPU"), readModels("cpu-models.txt"), false, true)
                    && m_pVendorMode->currentIndex() == 0)
                {
                    bool fAdvanced;
                    vendorFor(m_pBrand->text(), fAdvanced);
                    if (fAdvanced)
                        m_pVendorMode->setCurrentIndex(1);
                }
            });
            m_pBrand->setMaxLength(48);
            m_pBrand->setText(readBrand(m_machine.GetPlatform().GetX86()));
            m_pVendorMode = addChoice(pCpu, tr("Vendor ID"), {});
            m_pVendorMode->addItem(tr("Automatique (dynamique pour les profils standard)"), "auto");
            m_pVendorMode->addItem(tr("Dynamique"), "dynamic");
            m_pVendorMode->addItem(tr("D’origine (nom uniquement)"), "original");
            const QString mode = m_machine.GetExtraData("VBoxInternal/CPUM/BrandVendorMode");
            m_pVendorMode->setCurrentIndex(qMax(0, m_pVendorMode->findData(mode)));
            QLabel *pVendor = new QLabel;
            pVendor->setWordWrap(true);
            pCpu->addRow(QString(), pVendor);
            auto updateVendor = [this, pVendor]()
            {
                bool fAdvanced;
                const QString vendor = vendorFor(m_pBrand->text(), fAdvanced);
                const int mode = m_pVendorMode->currentIndex();
                if (vendor.isEmpty() || mode == 2 || (mode == 0 && fAdvanced))
                    pVendor->setText(mode == 0 && fAdvanced && !vendor.isEmpty()
                        ? tr("Avancé · Fabricant d’origine conservé. Sélectionnez Dynamique pour utiliser %1.").arg(vendor)
                        : tr("Fabricant d’origine conservé."));
                else
                    pVendor->setText(fAdvanced ? tr("Avancé · %1 · Risque de kernel panic.").arg(vendor)
                                               : tr("Standard · %1").arg(vendor));
            };
            connect(m_pBrand, &QLineEdit::textChanged, this, updateVendor);
            connect(m_pVendorMode, &QComboBox::currentIndexChanged, this, updateVendor);
            updateVendor();
        }
        QPushButton *pChooseGpu;
        m_pGpu = addModelField(pCpu, tr("Nom de la carte graphique"), tr("Nom par défaut"), tr("Profils GPU…"), pChooseGpu);
        m_pGpu->setText(m_machine.GetExtraData("VBoxInternal2/GpuName"));
        const QString strLegacyId = m_machine.GetExtraData("VBoxInternal2/GpuPciId");
        QStringList gpuModels;
        for (const QString &line : readModels("gpu-models.txt"))
        {
            gpuModels << line.mid(10);
            if (strLegacyId.size() == 8 && line.left(9).remove(':') == strLegacyId && m_pGpu->text().isEmpty())
            {
                m_pGpu->setText(line.mid(10));
                m_fLegacyGpu = true;
            }
        }
        gpuModels.removeDuplicates();
        connect(pChooseGpu, &QPushButton::clicked, this, [this, gpuModels]()
        {
            chooseModel(m_pGpu, tr("Profils GPU — nom de la carte graphique"), gpuModels, true);
        });
        const CGraphicsAdapter graphics = m_machine.GetGraphicsAdapter();
        m_pCpus = addNumber(pCpu, tr("Processeurs virtuels"), m_machine.GetCPUCount(), 256);
        m_pRam = addNumber(pCpu, tr("Mémoire vive (Mio)"), m_machine.GetMemorySize(), 2097152);
        m_pVram = addNumber(pCpu, tr("Mémoire vidéo (Mio)"), graphics.GetVRAMSize(), 256);
        m_p3d = new QCheckBox(tr("Accélération 3D"));
        m_p3d->setChecked(graphics.IsFeatureEnabled(KGraphicsFeature_Acceleration3D));
        pCpu->addRow(QString(), m_p3d);
        QPushButton *pLean = new QPushButton(tr("Profil léger · 1 CPU, 512 Mio, 16 Mio vidéo, sans 3D"));
        pCpu->addRow(QString(), pLean);
        connect(pLean, &QPushButton::clicked, this, [this]()
        {
            m_pCpus->setValue(1);
            m_pRam->setValue(512);
            m_pVram->setValue(16);
            m_p3d->setChecked(false);
        });

        QFormLayout *pSerial = addPage(m_pTabs, tr("Console série"),
            tr("La console COM1 utilise un canal serveur local, le port 0x3F8 et l’interruption 4. "
               "Le système invité doit envoyer sa sortie sur COM1."));
        m_pSerialMode = addChoice(pSerial, tr("Mode COM1"), {tr("Conserver la configuration"), tr("Serveur local"), tr("Désactivé")});
        m_pSocket = addField(pSerial, tr("Chemin du canal"), tr("Chemin absolu dans un dossier privé"));
        if (fX86)
        {
            const CSerialPort port = m_machine.GetSerialPort(0);
            if (port.isNotNull() && port.GetEnabled() && port.GetHostMode() == KPortMode_HostPipe && port.GetServer())
            {
                m_pSocket->setText(port.GetPath());
                m_pSerialMode->setCurrentIndex(1);
            }
            else if (port.isNotNull() && !port.GetEnabled())
                m_pSerialMode->setCurrentIndex(2);
        }
        m_pSocket->setEnabled(m_pSerialMode->currentIndex() == 1);
        connect(m_pSerialMode, &QComboBox::currentIndexChanged, this, [this](int iMode) { m_pSocket->setEnabled(iMode == 1); });
        m_pTabs->setTabEnabled(2, fX86);
        /* Snapshot the original COM1 value for the "keep existing configuration" choice. */
        m_strSerial = m_pSerialMode->currentIndex() == 1 ? m_pSocket->text()
                    : m_pSerialMode->currentIndex() == 2 ? "off" : QString();
        m_initial = nativeValues();
    }

    QStringList nativeValues() const
    {
        return {m_pFirmware->currentData().toString(), m_pBios ? m_pBios->text() : QString(), m_pEfi->text(),
                m_pBrand ? m_pBrand->text() : QString(), m_pGpu->text(), QString::number(m_pCpus->value()),
                QString::number(m_pRam->value()), QString::number(m_pVram->value()), m_p3d->isChecked() ? "on" : "off",
                m_pSerialMode->currentIndex() == 1 ? m_pSocket->text() : m_pSerialMode->currentIndex() == 2 ? "off" : m_strSerial,
                m_pVendorMode ? m_pVendorMode->currentData().toString() : QString()};
    }

    void saveMachine()
    {
        const QStringList values = nativeValues();
        if (m_pSerialMode->currentIndex() == 1 && !QDir::isAbsolutePath(m_pSocket->text()))
            return warn(tr("Choisissez un chemin absolu pour la console série."));
        if (values == m_initial && !m_fLegacyGpu)
        {
            accept();
            return;
        }
        const QStringList flags = {"--firmware", "--bios-rom", "--efi-rom", "--x86-cpu-brand", "--gpu-name",
                                   "--cpus", "--memory", "--vram", "--accelerate-3d", "--serial-console", "--x86-vendor-mode"};
        QStringList args = {"modifyvm", m_strId};
        for (int i = 0; i < values.size(); ++i)
        {
            if (values[i] == m_initial[i] && !(i == 4 && m_fLegacyGpu))
                continue;
            const QString str = values[i];
            if ((i == 1 || i == 2) && !str.isEmpty() && !QFileInfo(str).isFile())
                return warn(tr("Fichier de firmware introuvable : %1").arg(str));
            if (i == 3 && !QRegularExpression("^[ -~]{0,48}$").match(str).hasMatch())
                return warn(tr("Utilisez des caractères ASCII imprimables pour la marque du CPU."));
            if (i == 4 && str.toUtf8().size() > 192)
                return warn(tr("Le nom du GPU est limité à 192 octets UTF-8."));
            args << flags[i] << (str.isEmpty() ? QString("default") : str);
        }
        if (values[10] == "dynamic" && (values[3] != m_initial[3] || values[10] != m_initial[10]))
        {
            bool fAdvanced;
            const QString vendor = vendorFor(values[3], fAdvanced);
            if (fAdvanced && !vendor.isEmpty() && QMessageBox::warning(this, tr("Profil CPU avancé"),
                tr("Utiliser le Vendor ID %1 peut empêcher le démarrage (kernel panic). "
                   "Pour revenir en arrière, éteignez la VM et sélectionnez « D’origine ». Continuer ?").arg(vendor),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
        }
        run("VBoxManage", args, true, false);
    }

    void prepareEmulation()
    {
        QFormLayout *pBoard = addPage(m_pTabs, tr("Émulation QEMU"),
            tr("QEMU reprend la mémoire et le nombre de processeurs de la VM. Choisissez le support de démarrage "
               "dans l’onglet Disques et VirtIO. Les réglages de cette session sont temporaires."));
        m_pArch = addChoice(pBoard, tr("Architecture"), {"x86_64", "i386", "aarch64", "arm", "riscv64", "riscv32"});
        m_pArch->setEditable(true);
        if (m_machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_ARM)
            m_pArch->setCurrentText("aarch64");
        m_pAccel = addChoice(pBoard, tr("Accélération"), {});
        m_pAccel->addItem(tr("TCG (émulation logicielle)"), "tcg");
#ifdef Q_OS_LINUX
        m_pAccel->addItem("KVM", "kvm");
#elif defined(Q_OS_MACOS)
        m_pAccel->addItem("Hypervisor.framework (HVF)", "hvf");
#elif defined(Q_OS_WIN)
        m_pAccel->addItem("Windows Hypervisor Platform (WHPX)", "whpx");
#endif
        m_pBoard = addField(pBoard, tr("Carte mère"), tr("Automatique pour PC, ARM et RISC-V"));
        QPushButton *pChoose;
        m_pCpu = addModelField(pBoard, tr("Modèle de processeur"), tr("Automatique"), tr("Modèles QEMU…"), pChoose);
        connect(m_pArch, &QComboBox::currentTextChanged, m_pCpu, &QLineEdit::clear);
        connect(pChoose, &QPushButton::clicked, this, [this]()
        {
            const QString arch = m_pArch->currentText().trimmed();
            if (!QRegularExpression("^[a-z0-9_][a-z0-9_-]*$").match(arch).hasMatch())
                return warn(tr("Architecture invalide."));
            QProcess query;
            query.setProcessChannelMode(QProcess::MergedChannels);
            query.start("qemu-system-" + arch, {"-cpu", "help"});
            if (!query.waitForFinished(3000) || query.exitCode() != 0)
                return warn(tr("Impossible de lire les modèles QEMU pour %1. Vérifiez l’installation de l’émulateur.").arg(arch));
            QStringList models;
            const QRegularExpression pattern("^\\s+(?:x86\\s+)?([a-zA-Z0-9_.-]+)(?:\\s|$)");
            for (const QString &line : QString::fromLocal8Bit(query.readAllStandardOutput()).split('\n'))
            {
                if (line.startsWith("Recognized CPUID") || line.startsWith("Available CPU feature"))
                    break;
                const auto match = pattern.match(line);
                if (match.hasMatch())
                    models << match.captured(1);
            }
            models.removeDuplicates();
            if ((arch == "arm" || arch == "aarch64") && (m_pBoard->text().isEmpty() || m_pBoard->text() == "virt"))
            {
                /* -cpu help mixes 32/64-bit models and CPUs for unrelated boards. */
                const QStringList supported = arch == "arm"
                    ? QStringList{"cortex-a7", "cortex-a15", "max"}
                    : QStringList{"a64fx", "cortex-a35", "cortex-a53", "cortex-a55", "cortex-a57", "cortex-a72",
                                  "cortex-a76", "cortex-a710", "neoverse-n1", "neoverse-n2", "neoverse-v1", "max"};
                models.removeIf([&supported](const QString &model) { return !supported.contains(model); });
            }
            chooseModel(m_pCpu, tr("Modèles QEMU — %1").arg(arch), models, false);
        });
#ifdef Q_OS_LINUX
        m_pAffinity = addChoice(pBoard, tr("Affinité CPU de l’hôte"), {});
        m_pAffinity->addItem(tr("Automatique"), "");
        m_pAffinity->addItem(tr("Cœurs de performance (P-cores)"), "performance");
        m_pAffinity->addItem(tr("Cœurs économes (E-cores)"), "efficiency");
        m_pAffinity->addItem(tr("Cœurs partageant le cache L3"), "shared-l3");
        m_pAffinity->setEditable(true);
        m_pAffinity->setToolTip(tr("Vous pouvez saisir une liste de cœurs, par exemple 0-3,6."));
#endif
        m_pRom = addField(pBoard, tr("Firmware QEMU"), tr("Image BIOS ou EFI de la carte choisie"), true);
        m_pKernel = addField(pBoard, tr("Noyau"), tr("Facultatif"), true);
        m_pAppend = addField(pBoard, tr("Paramètres du noyau"), tr("Facultatif"));
        m_pLean = new QCheckBox(tr("Profil léger (1 CPU et 512 Mio)"));
        m_pSerial = new QCheckBox(tr("Console série interactive"));
        m_pHeadless = new QCheckBox(tr("Sans fenêtre graphique"));
        pBoard->addRow(QString(), m_pLean);
        pBoard->addRow(m_pHeadless, m_pSerial);

        QFormLayout *pMedia = addPage(m_pTabs, tr("Disques et VirtIO"),
            tr("Les écritures sont perdues à l’arrêt. Un disque de la VM est copié en entier dans le dossier "
               "temporaire avant le démarrage. Prévoyez assez d’espace pour sa taille virtuelle."));
        m_pMedium = addChoice(pMedia, tr("Disque de la VM"), {tr("Aucun ou image externe")});
        m_pDisk = addField(pMedia, tr("Image externe"), tr("Facultative, connectée en VirtIO"), true);
        m_pFormat = addChoice(pMedia, tr("Format de l’image"), {tr("Automatique"), "raw", "qcow2", "vdi", "vmdk", "vpc", "vhdx", "qed"});
        m_pIso = addField(pMedia, tr("Image ISO"), tr("Lecteur optique VirtIO SCSI"), true);
        for (const CMediumAttachment &attachment : m_machine.GetMediumAttachments())
        {
            const CMedium medium = attachment.GetMedium();
            if (medium.isNull() || medium.GetHostDrive())
                continue;
            const QString strPath = medium.GetLocation();
            if (attachment.GetType() == KDeviceType_HardDisk)
                m_pMedium->addItem(strPath, medium.GetId().toString(QUuid::WithoutBraces));
            else if (attachment.GetType() == KDeviceType_DVD && m_pIso->text().isEmpty())
                m_pIso->setText(strPath);
        }
        const QString strAttachedIso = m_pIso->text();
        auto updateArch = [this, strAttachedIso](const QString &arch)
        {
            const bool arm = arch == "arm" || arch == "aarch64";
            if (arm)
            {
                m_pAccel->setCurrentIndex(0);
                if (m_machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_x86 && m_pIso->text() == strAttachedIso)
                    m_pIso->clear();
            }
            m_pCpu->setPlaceholderText(arch == "arm" ? "cortex-a15" : arch == "aarch64" ? "max" : tr("Automatique"));
        };
        connect(m_pArch, &QComboBox::currentTextChanged, this, updateArch);
        updateArch(m_pArch->currentText());
        m_pDisplay = addChoice(pMedia, tr("Carte graphique QEMU"), {});
        m_pDisplay->addItem(tr("Par défaut"), "default");
        m_pDisplay->addItem(tr("Aucune"), "none");
        m_pDisplay->addItem("VirtIO GPU", "virtio");
        m_pDisplay->addItem("VirtIO GPU 3D (VirGL)", "virtio-gl");
        m_pNet = new QCheckBox(tr("Réseau VirtIO en mode utilisateur"));
        pMedia->addRow(QString(), m_pNet);
#ifdef Q_OS_LINUX
        m_pVfio = addField(pMedia, tr("Passthrough PCI (VFIO)"), tr("Avec KVM uniquement, ex. 0000:01:00.0"));
        m_pVfio->setEnabled(false);
        connect(m_pAccel, &QComboBox::currentIndexChanged, this, [this]()
        {
            m_pVfio->setEnabled(m_pAccel->currentData().toString() == "kvm");
        });
#endif
    }

    void warn(const QString &strText)
    {
        QMessageBox::warning(this, windowTitle(), strText);
    }

    void launch(bool fCheck)
    {
        const QString arch = m_pArch->currentText().trimmed();
        if ((arch == "arm" || arch == "aarch64") && (m_pBoard->text().isEmpty() || m_pBoard->text() == "virt")
            && m_pKernel->text().isEmpty() && m_pRom->text().isEmpty())
            return warn(tr("Choisissez un noyau ou un firmware ARM compatible pour démarrer un système."));
        if (nativeValues() != m_initial)
            return warn(tr("Enregistrez d’abord les changements des réglages VirtualBox."));
        if (m_pMedium->currentIndex() > 0 && !m_pDisk->text().isEmpty())
            return warn(tr("Choisissez soit un disque de la VM, soit une image externe."));
        QStringList args = {"--vm", m_strId, "--arch", m_pArch->currentText().trimmed(),
                            "--accel", m_pAccel->currentData().toString(), "--gpu", m_pDisplay->currentData().toString()};
        auto add = [&args](const QString &strFlag, const QString &strValue)
        {
            if (!strValue.isEmpty())
                args << strFlag + "=" + strValue;
        };
        add("--machine", m_pBoard->text());
        add("--cpu", m_pCpu->text());
        add("--firmware", m_pRom->text());
        add("--kernel", m_pKernel->text());
        add("--append", m_pAppend->text());
        add("--medium", m_pMedium->currentData().toString());
        add("--disk", m_pDisk->text());
        add("--iso", m_pIso->text());
        if (m_pFormat->currentIndex() > 0)
            add("--format", m_pFormat->currentText());
#ifdef Q_OS_LINUX
        const int iAffinity = m_pAffinity->findText(m_pAffinity->currentText());
        add("--affinity", iAffinity >= 0 ? m_pAffinity->itemData(iAffinity).toString() : m_pAffinity->currentText());
        if (m_pVfio->isEnabled() && !m_pVfio->text().isEmpty())
        {
            if (!fCheck && QMessageBox::warning(this, tr("Accès direct au périphérique PCI"),
                 tr("La session pourra modifier le matériel réel %1. Continuer ?").arg(m_pVfio->text()),
                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            add("--vfio", m_pVfio->text());
        }
#endif
        if (m_pLean->isChecked())
            args << "--lean";
        if (m_pNet->isChecked())
            args << "--virtio-net";
        if (m_pSerial->isChecked())
            args << "--serial";
        if (m_pHeadless->isChecked())
            args << "--headless";
        if (fCheck)
            args << "--dry-run";
        run("VBoxEmulate.py", args, false, fCheck);
    }

    void run(const QString &strProgram, const QStringList &args, bool fSave, bool fCheck)
    {
        if (m_machine.GetState() != KMachineState_PoweredOff)
            return warn(tr("Éteignez la machine virtuelle avant de continuer."));
        m_fSaving = fSave;
        m_fChecking = fCheck;
        m_pOutput->clear();
        m_pOutput->show();
        if (!fCheck && !fSave)
            m_pOutput->appendPlainText(tr("Démarrage de QEMU…") + "\n");
        const QString strBin = QCoreApplication::applicationDirPath();
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("PATH", strBin + QDir::listSeparator() + env.value("PATH"));
        m_process.setProcessEnvironment(env);
        const QString strPath = strBin + "/" + strProgram;
#ifdef Q_OS_WIN
        if (!fSave)
            m_process.start("python", QStringList{strPath} + args);
        else
            m_process.start(strPath + ".exe", args);
#else
        m_process.start(strPath, args);
#endif
        updateButtons();
    }

    void updateButtons()
    {
        const bool fBusy = m_process.state() != QProcess::NotRunning;
        const bool fQemu = m_pTabs->currentIndex() >= 3;
        const bool fRunning = fBusy && !m_fSaving && !m_fChecking;
        m_pOutput->setVisible(fBusy || (fQemu != m_fSaving && !m_pOutput->document()->isEmpty()));
        m_pTabs->setEnabled(!fBusy);
        m_pClose->setEnabled(!fBusy);
        m_pApply->setVisible(!fQemu);
        m_pApply->setEnabled(!fBusy);
        m_pPreview->setVisible(fQemu);
        m_pPreview->setEnabled(!fBusy);
        m_pRun->setVisible(fQemu);
        m_pRun->setEnabled(!fBusy || fRunning);
        m_pRun->setText(fRunning ? tr("Arrêter QEMU") : tr("Démarrer QEMU"));
        m_pInput->setVisible(fRunning && m_pSerial->isChecked());
    }

    CMachine m_machine;
    QString m_strId, m_strSerial;
    QStringList m_initial;
    QProcess m_process;
    bool m_fSaving = false, m_fChecking = false, m_fLegacyGpu = false;
    QTabWidget *m_pTabs;
    QPlainTextEdit *m_pOutput;
    QPushButton *m_pPreview, *m_pClose, *m_pApply, *m_pRun;
    QComboBox *m_pVendorMode = 0;
    QComboBox *m_pFirmware, *m_pSerialMode, *m_pArch, *m_pAccel, *m_pMedium, *m_pFormat, *m_pDisplay;
    QSpinBox *m_pCpus, *m_pRam, *m_pVram;
    QCheckBox *m_p3d, *m_pLean, *m_pSerial, *m_pHeadless, *m_pNet;
    QLineEdit *m_pBios = 0, *m_pBrand = 0;
    QLineEdit *m_pEfi, *m_pGpu, *m_pSocket, *m_pInput, *m_pBoard, *m_pCpu, *m_pRom, *m_pKernel, *m_pAppend, *m_pDisk, *m_pIso;
#ifdef Q_OS_LINUX
    QComboBox *m_pAffinity;
    QLineEdit *m_pVfio;
#endif
};
}

void UIHardwareOptions::showFor(QWidget *pParent, const QUuid &uMachineId, int iTab)
{
    CMachine machine = gpGlobalSession->virtualBox().FindMachine(uMachineId.toString());
    if (machine.isNull() || !machine.GetAccessible() || machine.GetState() != KMachineState_PoweredOff)
    {
        QMessageBox::information(pParent, QObject::tr("Matériel et émulation"),
                                 QObject::tr("Sélectionnez une machine virtuelle locale accessible et éteinte."));
        return;
    }
    UIHardwareDialog dialog(pParent, machine, iTab);
    dialog.exec();
}
