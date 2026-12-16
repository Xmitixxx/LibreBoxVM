/* $Id$ */
/** @file
 * VBox Qt GUI - Per-machine hardware overrides and external emulation.
 * @page pg_gui_hardware_options Hardware settings and QEMU sessions
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "UIHardwareOptions.h"
#include "CMachine.h"
#include "CFirmwareSettings.h"
#include "CMedium.h"
#include "CMediumAttachment.h"
#include "CPlatform.h"
#include "CPlatformX86.h"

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
#include <QTextCursor>
#include <QTabBar>
#include <QToolButton>
#include <QPointer>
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


static QFormLayout *newForm(QWidget *pWidget)
{
    QFormLayout *pForm = new QFormLayout(pWidget);
    pForm->setContentsMargins(0, 0, 0, 0);
    pForm->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    pForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return pForm;
}
}

bool UISystemOverrides::operator==(const UISystemOverrides &other) const
{
    return brand == other.brand && vendorMode == other.vendorMode && bios == other.bios
        && efi == other.efi && firmware == other.firmware && x86 == other.x86;
}

void UISystemOverrides::load(CMachine &machine)
{
    x86 = machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_x86;
    if (x86)
    {
        brand = readBrand(machine.GetPlatform().GetX86());
        vendorMode = machine.GetExtraData("VBoxInternal/CPUM/BrandVendorMode");
        bios = machine.GetExtraData("VBoxInternal2/BiosRom");
    }
    efi = machine.GetExtraData("VBoxInternal2/EfiRom");
    firmware = machine.GetFirmwareSettings().GetFirmwareType();
    if (firmware == KFirmwareType_BIOS)
        firmware = KFirmwareType_EFI; /* Default variant when UEFI is first checked. */
}

bool UISystemOverrides::save(CMachine &machine, const UISystemOverrides &old) const
{
    if (x86 && brand != old.brand)
    {
        CPlatformX86 cpu = machine.GetPlatform().GetX86();
        const QByteArray bytes = brand.toLatin1();
        ULONG regs[12] = {};
        if (bytes.size() > 48 || cpu.isNull())
            return false;
        for (int i = 0; i < bytes.size(); ++i)
            regs[i / 4] |= ULONG(uchar(bytes[i])) << (8 * (i % 4));
        for (unsigned i = 0; i < 3; ++i)
        {
            if (bytes.isEmpty())
                cpu.RemoveCPUIDLeaf(0x80000002U + i, UINT32_MAX);
            else
                cpu.SetCPUIDLeaf(0x80000002U + i, UINT32_MAX, regs[4*i], regs[4*i+1], regs[4*i+2], regs[4*i+3]);
            if (!cpu.isOk())
                return false;
        }
    }
    if (x86 && vendorMode != old.vendorMode)
        machine.SetExtraData("VBoxInternal/CPUM/BrandVendorMode", vendorMode);
    if (machine.isOk() && x86 && bios != old.bios)
        machine.SetExtraData("VBoxInternal2/BiosRom", bios);
    if (machine.isOk() && efi != old.efi)
        machine.SetExtraData("VBoxInternal2/EfiRom", efi);
    return machine.isOk();
}

UIProcessorOptions::UIProcessorOptions(QWidget *pParent, QWidget *pBoard)
    : QWidget(pParent)
{
    QFormLayout *pBoot = newForm(pBoard);
    m_pFirmware = addChoice(pBoot, tr("Version UEFI"), {});
    m_pBios = addField(pBoot, tr("ROM BIOS"), tr("BIOS intégré"), true);
    m_pEfi = addField(pBoot, tr("ROM EFI"), tr("EFI intégré"), true);
    QVBoxLayout *pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);
    m_pIdentity = new QWidget;
    pLayout->addWidget(m_pIdentity);
    QFormLayout *pCpu = newForm(m_pIdentity);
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
    m_pVendorMode = addChoice(pCpu, tr("Vendor ID"), {});
    m_pVendorMode->addItem(tr("Automatique (dynamique pour les profils standard)"), "");
    m_pVendorMode->addItem(tr("Dynamique"), "dynamic");
    m_pVendorMode->addItem(tr("D’origine (nom uniquement)"), "original");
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
    m_pLean = new QPushButton(tr("Profil léger · 1 CPU, 512 Mio, 16 Mio vidéo, sans 3D"));
    pLayout->addWidget(m_pLean, 0, Qt::AlignLeft);
}

void UIProcessorOptions::enableEfi(bool enabled)
{
    m_pFirmware->setEnabled(enabled);
}

void UIProcessorOptions::setValues(const UISystemOverrides &data)
{
    m_fX86 = data.x86;
    m_pIdentity->setVisible(data.x86);
    m_pFirmware->clear();
    m_pFirmware->addItem(tr("Automatique"), KFirmwareType_EFI);
    if (data.x86)
        m_pFirmware->addItem("32 bits", KFirmwareType_EFI32);
    m_pFirmware->addItem("64 bits", KFirmwareType_EFI64);
    if (data.x86)
        m_pFirmware->addItem("32 + 64 bits", KFirmwareType_EFIDUAL);
    m_pFirmware->setCurrentIndex(qMax(0, m_pFirmware->findData(data.firmware)));
    qobject_cast<QFormLayout *>(m_pBios->parentWidget()->layout())->setRowVisible(1, data.x86);
    m_pBios->setText(data.bios);
    m_pEfi->setText(data.efi);
    m_pBrand->setText(data.brand);
    m_pVendorMode->setCurrentIndex(qMax(0, m_pVendorMode->findData(data.vendorMode)));
}

UISystemOverrides UIProcessorOptions::values() const
{
    UISystemOverrides data;
    data.x86 = m_fX86;
    data.brand = m_pBrand->text();
    data.vendorMode = m_pVendorMode->currentData().toString();
    data.bios = m_pBios->text();
    data.efi = m_pEfi->text();
    data.firmware = KFirmwareType(m_pFirmware->currentData().toInt());
    return data;
}

bool UIProcessorOptions::confirmChanges(const UISystemOverrides &old) const
{
    const UISystemOverrides data = values();
    QStringList changes;
    if (data.bios != old.bios)
        changes << data.bios;
    if (data.efi != old.efi)
        changes << data.efi;
    for (const QString &path : changes)
        if (!path.isEmpty() && (!QDir::isAbsolutePath(path) || !QFileInfo(path).isFile()))
        {
            QMessageBox::warning(window(), tr("Firmware"), tr("Choisissez un fichier existant avec un chemin absolu. %1").arg(path));
            return false;
        }
    if (!QRegularExpression("^[ -~]{0,48}\\z").match(data.brand).hasMatch())
    {
        QMessageBox::warning(window(), tr("Processeur"), tr("Utilisez des caractères ASCII imprimables pour le nom du CPU."));
        return false;
    }
    if (data.vendorMode == "dynamic" && (data.brand != old.brand || data.vendorMode != old.vendorMode))
    {
        bool fAdvanced;
        const QString vendor = vendorFor(data.brand, fAdvanced);
        if (fAdvanced && !vendor.isEmpty())
            return QMessageBox::warning(window(), tr("Profil CPU avancé"),
                tr("Utiliser le Vendor ID %1 peut empêcher le démarrage (kernel panic). "
                   "Pour revenir en arrière, éteignez la VM et sélectionnez « D’origine ». Continuer ?").arg(vendor),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    }
    return true;
}

int UIHardwareOptions::alignLabels(QWidget *pEditor, int iWidth)
{
    if (!pEditor)
        return iWidth;
    for (QFormLayout *pForm : pEditor->findChildren<QFormLayout *>())
        for (int i = 0; i < pForm->rowCount(); ++i)
            if (QLayoutItem *pItem = pForm->itemAt(i, QFormLayout::LabelRole))
                if (QWidget *pLabel = pItem->widget())
                {
                    iWidth = qMax(iWidth, pLabel->sizeHint().width());
                    pLabel->setMinimumWidth(iWidth);
                    if (QLabel *pText = qobject_cast<QLabel *>(pLabel))
                        pText->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                }
    return iWidth;
}

QString UIHardwareOptions::gpuName(CMachine &machine, bool &fLegacy)
{
    const QString name = machine.GetExtraData("VBoxInternal2/GpuName");
    const QString id = machine.GetExtraData("VBoxInternal2/GpuPciId");
    if (name.isEmpty() && id.size() == 8)
        for (const QString &line : readModels("gpu-models.txt"))
            if (line.left(9).remove(':') == id)
            {
                fLegacy = true;
                return line.mid(10);
            }
    return name;
}

QLineEdit *UIHardwareOptions::addGpuEditor(QWidget *pParent)
{
    QPushButton *pChoose;
    QLineEdit *pGpu = addModelField(newForm(pParent), QObject::tr("Nom de la carte graphique"), QObject::tr("Nom SMBIOS par défaut"),
                                    QObject::tr("Profils GPU…"), pChoose);
    pGpu->setToolTip(QObject::tr("Le nom SMBIOS ne change ni le contrôleur graphique ni les identifiants PCI."));
    QObject::connect(pChoose, &QPushButton::clicked, pGpu, [pGpu]()
    {
        QStringList models;
        for (const QString &line : readModels("gpu-models.txt"))
            models << line.mid(10);
        models.removeDuplicates();
        chooseModel(pGpu, QObject::tr("Profils GPU — nom de la carte graphique"), models, true);
    });
    return pGpu;
}

namespace
{
/** Only the process console is modal. The four forms belong to the VM settings pages. */
class UIEmulationSession : public QDialog
{
public:
    UIEmulationSession(QWidget *pParent, CMachine machine, QWidget *pBoard, QWidget *pProcessor,
                       QWidget *pScreen, QWidget *pStorage)
        : QDialog(pParent), m_machine(machine), m_strId(machine.GetId().toString(QUuid::WithoutBraces))
    {
        setWindowTitle(tr("Session QEMU — %1").arg(machine.GetName()));
        resize(700, 330);
        QVBoxLayout *pLayout = new QVBoxLayout(this);
        prepareEmulation(section(pBoard, tr("Carte mère et démarrage")), section(pProcessor, tr("Processeur")),
                         section(pScreen, tr("Affichage")), section(pStorage, tr("Disques et VirtIO")));
        pLayout->addWidget(new QLabel(tr("QEMU utilise la mémoire et le nombre de processeurs enregistrés dans la VM.")));
        pLayout->addWidget(m_pNet);
        pLayout->addWidget(m_pSerial);
        m_pOutput = new QPlainTextEdit;
        m_pOutput->setReadOnly(true);
        m_pOutput->setMaximumBlockCount(1000);
        m_pOutput->setMinimumHeight(140);
        m_pOutput->setPlaceholderText(tr("Vérifiez la commande pour prévisualiser les réglages QEMU de Système, Affichage et Stockage."));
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
        m_pRun = new QPushButton(tr("Démarrer QEMU"));
        pButtons->addWidget(m_pPreview);
        pButtons->addStretch();
        pButtons->addWidget(m_pClose);
        pButtons->addWidget(m_pRun);
        for (QPushButton *pButton : findChildren<QPushButton *>())
            pButton->setAutoDefault(false);
        connect(m_pClose, &QPushButton::clicked, this, &UIEmulationSession::reject);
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
                m_pOutput->appendPlainText(m_fChecking ? tr("Commande vérifiée. Aucun démarrage effectué.") : tr("Session terminée."));
            }
            else if (iCode == 143)
                m_pOutput->appendPlainText(tr("Session arrêtée."));
            else
                m_pOutput->appendPlainText(tr("Fin du processus (code %1).").arg(iCode));
            updateButtons();
        });
        updateButtons();
    }

    void reject() RT_OVERRIDE
    {
        if (m_process.state() == QProcess::NotRunning)
            QDialog::reject();
    }

    ~UIEmulationSession()
    {
        for (const QPointer<QWidget> &panel : m_panels)
            delete panel.data();
    }

private:
    QFormLayout *section(QWidget *pHost, const QString &title)
    {
        QWidget *pPanel = new QWidget;
        m_panels << pPanel;
        pHost->layout()->addWidget(pPanel);
        QVBoxLayout *pLayout = new QVBoxLayout(pPanel);
        pLayout->setContentsMargins(0, 0, 0, 0);
        QToolButton *pToggle = new QToolButton;
        pToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        pToggle->setText(tr("QEMU · %1 (session temporaire)").arg(title));
        pToggle->setAutoRaise(true);
        pToggle->setCheckable(true);
        pToggle->setArrowType(Qt::RightArrow);
        pLayout->addWidget(pToggle, 0, Qt::AlignLeft);
        QWidget *pFields = new QWidget;
        pLayout->addWidget(pFields);
        pFields->hide();
        connect(pToggle, &QToolButton::toggled, pFields, [pToggle, pFields](bool open)
        {
            pToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            pFields->setVisible(open);
        });
        return newForm(pFields);
    }

    void prepareEmulation(QFormLayout *pBoard, QFormLayout *pProcessor, QFormLayout *pScreen, QFormLayout *pMedia)
    {
        m_pArch = addChoice(pBoard, tr("Architecture"), {"x86_64", "i386", "aarch64", "arm", "riscv64", "riscv32"});
        m_pArch->setEditable(true);
        if (m_machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_ARM)
            m_pArch->setCurrentText("aarch64");
        m_pAccel = addChoice(pProcessor, tr("Accélération"), {});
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
        m_pCpu = addModelField(pProcessor, tr("Modèle de processeur"), tr("Automatique"), tr("Modèles QEMU…"), pChoose);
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
        m_pAffinity = addChoice(pProcessor, tr("Affinité CPU de l’hôte"), {});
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
        pProcessor->addRow(QString(), m_pLean);
        pScreen->addRow(QString(), m_pHeadless);


        QLabel *pNote = new QLabel(tr("Les écritures sont perdues à l’arrêt. Prévoyez assez d’espace pour la copie complète du disque de la VM."));
        pNote->setWordWrap(true);
        pMedia->addRow(pNote);
        m_pMedium = addChoice(pMedia, tr("Disque de la VM"), {tr("Aucun ou image externe")});
        m_pMedium->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_pMedium->setMinimumContentsLength(18);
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
        m_pDisplay = addChoice(pScreen, tr("Carte graphique QEMU"), {});
        m_pDisplay->addItem(tr("Par défaut"), "default");
        m_pDisplay->addItem(tr("Aucune"), "none");
        m_pDisplay->addItem("VirtIO GPU", "virtio");
        m_pDisplay->addItem("VirtIO GPU 3D (VirGL)", "virtio-gl");
        m_pNet = new QCheckBox(tr("Réseau VirtIO en mode utilisateur"));

#ifdef Q_OS_LINUX
        m_pVfio = addField(pBoard, tr("Passthrough PCI (VFIO)"), tr("Avec KVM uniquement, ex. 0000:01:00.0"));
        m_pVfio->setEnabled(false);
        connect(m_pAccel, &QComboBox::currentIndexChanged, this, [this]()
        {
            m_pVfio->setEnabled(m_pAccel->currentData().toString() == "kvm");
        });
#endif
    }

    void warn(const QString &strText)
    {
        QMessageBox::warning(isVisible() ? this : parentWidget(), windowTitle(), strText);
    }

    void launch(bool fCheck)
    {
        const QString arch = m_pArch->currentText().trimmed();
        if ((arch == "arm" || arch == "aarch64") && (m_pBoard->text().isEmpty() || m_pBoard->text() == "virt")
            && m_pKernel->text().isEmpty() && m_pRom->text().isEmpty())
            return warn(tr("Choisissez un noyau ou un firmware ARM compatible pour démarrer un système."));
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
        run(args, fCheck);
    }

    void run(const QStringList &args, bool fCheck)
    {
        if (m_machine.GetState() != KMachineState_PoweredOff)
            return warn(tr("Éteignez la machine virtuelle avant de continuer."));
        m_fChecking = fCheck;
        m_pOutput->clear();
        m_pOutput->show();
        if (!fCheck)
            m_pOutput->appendPlainText(tr("Démarrage de QEMU…") + "\n");
        const QString strBin = QCoreApplication::applicationDirPath();
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("PATH", strBin + QDir::listSeparator() + env.value("PATH"));
        m_process.setProcessEnvironment(env);
        const QString strPath = strBin + "/VBoxEmulate.py";
#ifdef Q_OS_WIN
        m_process.start("python", QStringList{strPath} + args);
#else
        m_process.start(strPath, args);
#endif
        updateButtons();
    }

    void updateButtons()
    {
        const bool fBusy = m_process.state() != QProcess::NotRunning;
        const bool fRunning = fBusy && !m_fChecking;
        m_pClose->setEnabled(!fBusy);
        m_pNet->setEnabled(!fBusy);
        m_pSerial->setEnabled(!fBusy);
        m_pPreview->setEnabled(!fBusy);
        m_pRun->setEnabled(!fBusy || fRunning);
        m_pRun->setText(fRunning ? tr("Arrêter QEMU") : tr("Démarrer QEMU"));
        m_pInput->setVisible(fRunning && m_pSerial->isChecked());
    }

    QList<QPointer<QWidget>> m_panels;
    CMachine m_machine;
    QString m_strId;
    QProcess m_process;
    bool m_fChecking = false;
    QPlainTextEdit *m_pOutput;
    QPushButton *m_pPreview, *m_pClose, *m_pRun;
    QComboBox *m_pArch, *m_pAccel, *m_pMedium, *m_pFormat, *m_pDisplay;
    QCheckBox *m_pLean, *m_pSerial, *m_pHeadless, *m_pNet;
    QLineEdit *m_pInput, *m_pBoard, *m_pCpu, *m_pRom, *m_pKernel, *m_pAppend, *m_pDisk, *m_pIso;
#ifdef Q_OS_LINUX
    QComboBox *m_pAffinity;
    QLineEdit *m_pVfio;
#endif
};
}

QDialog *UIHardwareOptions::createSession(QWidget *pParent, CMachine machine, QWidget *pBoard, QWidget *pProcessor,
                                         QWidget *pScreen, QWidget *pStorage)
{
    return new UIEmulationSession(pParent, machine, pBoard, pProcessor, pScreen, pStorage);
}
